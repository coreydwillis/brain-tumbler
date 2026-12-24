using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.RegularExpressions;
using System.Diagnostics;

namespace BrainTumbler
{
    // Counts the players in public multiplayer games, for the front page. core/online.py does the same
    // on Linux and says how. Everything here waits for the network, so call it off the UI thread.
    static class OnlinePlayers
    {
        const string DefaultServer = "2.31.227.157:27779";
        const string ServerUrl = "https://raw.githubusercontent.com/coreydwillis/brain-tumbler/main/deploy/psynet.txt";
        const string Request = "PSYRELAY1|LIST3|psychonauts";
        const int Attempts = 3;
        const int AttemptMs = 1200;

        static volatile string foundServer;

        // The first host:port in the text, or null. Lines that start with # are comments.
        internal static string ParseServer(string text)
        {
            foreach (var line in (text ?? "").Split('\n').Select(l => l.Trim()))
            {
                var m = Regex.Match(line, @"\A[A-Za-z0-9.-]{1,253}:([0-9]{1,5})\z");
                if (m.Success && int.Parse(m.Groups[1].Value) >= 1 && int.Parse(m.Groups[1].Value) <= 65535) return line;
            }
            return null;
        }

        // The server multiplayer uses by default. BRAIN_TUMBLER_DIRECTORY replaces it, as it does in the game.
        internal static string FindServer()
        {
            var chosen = ParseServer(Environment.GetEnvironmentVariable("BRAIN_TUMBLER_DIRECTORY"));
            if (chosen != null) return chosen;
            if (foundServer == null)
            {
                try
                {
                    ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072; // TLS 1.2
                    var request = WebRequest.CreateHttp(ServerUrl);
                    request.Timeout = request.ReadWriteTimeout = 5000;
                    using (var response = request.GetResponse())
                    using (var reader = new StreamReader(response.GetResponseStream()))
                    {
                        var buffer = new char[512];
                        foundServer = ParseServer(new string(buffer, 0, reader.ReadBlock(buffer, 0, buffer.Length)));
                    }
                }
                catch (WebException) { }
                catch (IOException) { }
            }
            return foundServer ?? DefaultServer;
        }

        // Players in all public rooms, or null when the server didn't give a complete list
        internal static int? Count(string server)
        {
            for (int i = 0; i < Attempts; i++)
            {
                try
                {
                    var total = Ask(server);
                    if (total != null) return total;
                }
                catch (SocketException) { }
            }
            return null;
        }

        static int? Ask(string server)
        {
            var colon = server.LastIndexOf(':');
            var rooms = new Dictionary<string, int>();
            int? expected = null;
            bool answered = false;
            using (var udp = new UdpClient(AddressFamily.InterNetwork))
            {
                udp.Connect(server.Substring(0, colon), int.Parse(server.Substring(colon + 1)));
                Send(udp, Request);
                var clock = Stopwatch.StartNew();
                while (true)
                {
                    int left = AttemptMs - (int)clock.ElapsedMilliseconds;
                    if (left <= 0) return null;
                    udp.Client.ReceiveTimeout = left;
                    var from = new IPEndPoint(IPAddress.Any, 0);
                    var parts = Encoding.UTF8.GetString(udp.Receive(ref from)).Split('|');
                    if (parts[0] != "PSYRELAY1" || parts.Length < 3) continue;
                    if (parts[1] == "LIST_CHALLENGE" && !answered && Regex.IsMatch(parts[2], @"\A[0-9]{1,20}-[0-9]{1,20}\z"))
                    {
                        Send(udp, Request + "|" + parts[2]);
                        answered = true;
                    }
                    else if (parts[1] == "LOBBY" && parts.Length >= 13 && Regex.IsMatch(parts[5], @"\A[0-9]{1,3}\z"))
                        rooms[parts[2]] = int.Parse(parts[5]);
                    else if (parts[1] == "LIST_END" && Regex.IsMatch(parts[2], @"\A[0-9]{1,4}\z"))
                        expected = int.Parse(parts[2]);
                    // The end marker can arrive before some of the rooms
                    if (expected != null && rooms.Count >= expected) return rooms.Values.Sum();
                }
            }
        }

        static void Send(UdpClient udp, string text)
        {
            var bytes = Encoding.ASCII.GetBytes(text);
            udp.Send(bytes, bytes.Length);
        }

        // How long to wait before asking again: less while nobody is online, so the first player shows up soon
        internal static int RefreshSeconds(int? players) { return players == 0 ? 10 : 30; }

        internal static string Label(int players)
        {
            if (players == 0) return "No players online";
            return players == 1 ? "1 player online" : players + " players online";
        }
    }
}
