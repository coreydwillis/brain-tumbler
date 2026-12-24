using System;
using System.IO;
using System.IO.Pipes;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

namespace BrainTumblerMultiplayer
{
    // Discord "Join" and "Invite to Join", like sm64coopdx. The game tells Discord which room it is
    // in; when a friend presses Join, Discord starts this launcher through the discord-<app id> link
    // registered below and hands over the room's invite on its local pipe. The invite goes through
    // the normal invite parser, so a Discord join can do nothing a pasted braintumbler:// link couldn't.
    // No Discord SDK is shipped; this is Discord's documented local RPC pipe.
    static class DiscordJoin
    {
        // The Discord application that shows as "Playing Brain Tumbler". Public, not a secret. Empty keeps
        // Discord joins off. Keep in step with src/net/discord_presence.h and the other launchers.
        public const string AppId = "1584431679290875946";

        const int OpHandshake = 0, OpFrame = 1, OpClose = 2, OpPing = 3, OpPong = 4;
        const int MaxFrameBytes = 64 * 1024;

        public static bool IsValidAppId(string id)
        {
            if (id == null || id.Length < 17 || id.Length > 20) return false;
            foreach (char c in id) if (c < '0' || c > '9') return false;
            return true;
        }

        public static bool IsDiscordLaunchArg(string arg)
        {
            var a = (arg ?? "").Trim();
            return string.Equals(a, "--discord-join", StringComparison.OrdinalIgnoreCase) ||
                   (a.StartsWith("discord-", StringComparison.OrdinalIgnoreCase) && a.Contains("://"));
        }

        // Pulls a JSON string value by key; enough for Discord's small, flat event frames.
        public static string JsonString(string json, string key)
        {
            if (json == null) return null;
            int i = json.IndexOf("\"" + key + "\"", StringComparison.Ordinal);
            if (i < 0) return null;
            i += key.Length + 2;
            while (i < json.Length && (json[i] == ' ' || json[i] == ':')) i++;
            if (i >= json.Length || json[i] != '"') return null;
            var sb = new StringBuilder();
            for (i++; i < json.Length; i++)
            {
                char c = json[i];
                if (c == '"') return sb.ToString();
                if (c != '\\') { sb.Append(c); continue; }
                if (++i >= json.Length) return null;
                char e = json[i];
                if (e == 'u')
                {
                    if (i + 4 >= json.Length) return null;
                    int cp;
                    if (!int.TryParse(json.Substring(i + 1, 4), System.Globalization.NumberStyles.HexNumber, null, out cp)) return null;
                    sb.Append((char)cp);
                    i += 4;
                }
                else if (e == 'n') sb.Append('\n');
                else if (e == 't') sb.Append('\t');
                else if (e == 'r') sb.Append('\r');
                else if (e == 'b') sb.Append('\b');
                else if (e == 'f') sb.Append('\f');
                else sb.Append(e);
            }
            return null;
        }

        // The invite from an ACTIVITY_JOIN event, only if it is a valid PsyNet invite.
        public static string InviteFromEvent(string json)
        {
            if (JsonString(json, "cmd") != "DISPATCH" || JsonString(json, "evt") != "ACTIVITY_JOIN") return null;
            var secret = JsonString(json, "secret");
            if (secret == null || MultiplayerCore.ParseOnlineInvite(secret) == null) return null;
            return secret.Trim();
        }

        public static void RegisterLaunchHandler()
        {
            if (!IsValidAppId(AppId)) return;
            try
            {
                var exe = Application.ExecutablePath;
                using (var k = Registry.CurrentUser.CreateSubKey(@"Software\Classes\discord-" + AppId))
                {
                    k.SetValue("", "URL:Run game " + AppId + " protocol");
                    k.SetValue("URL Protocol", "");
                    using (var icon = k.CreateSubKey("DefaultIcon")) icon.SetValue("", "\"" + exe + "\",0");
                    using (var cmd = k.CreateSubKey(@"shell\open\command"))
                        cmd.SetValue("", "\"" + exe + "\" --discord-join \"%1\"");
                }
            }
            catch (Exception) { }
        }

        static byte[] Frame(int op, string json)
        {
            var body = Encoding.UTF8.GetBytes(json);
            var buf = new byte[8 + body.Length];
            BitConverter.GetBytes(op).CopyTo(buf, 0);
            BitConverter.GetBytes(body.Length).CopyTo(buf, 4);
            body.CopyTo(buf, 8);
            return buf;
        }

        static bool ReadExact(Stream s, byte[] buf, int count)
        {
            int off = 0;
            while (off < count)
            {
                int n = s.Read(buf, off, count - off);
                if (n <= 0) return false;
                off += n;
            }
            return true;
        }

        public sealed class Listener
        {
            readonly Action<string> onInvite;
            volatile bool stopped;
            NamedPipeClientStream pipe;

            public Listener(Action<string> onInvite) { this.onInvite = onInvite; }

            public void Start()
            {
                var t = new Thread(Run) { IsBackground = true, Name = "discord-join" };
                t.Start();
            }

            public void Stop()
            {
                stopped = true;
                try { if (pipe != null) pipe.Dispose(); } catch (Exception) { }
            }

            void Run()
            {
                while (!stopped)
                {
                    try { Session(); } catch (Exception) { }
                    try { if (pipe != null) pipe.Dispose(); } catch (Exception) { }
                    pipe = null;
                    for (int i = 0; i < 35 && !stopped; i++) Thread.Sleep(1000);
                }
            }

            void Session()
            {
                for (int i = 0; i < 10 && pipe == null; i++)
                {
                    var p = new NamedPipeClientStream(".", "discord-ipc-" + i, PipeDirection.InOut);
                    try { p.Connect(200); pipe = p; }
                    catch (Exception) { p.Dispose(); }
                }
                if (pipe == null) return;
                var hs = Frame(OpHandshake, "{\"v\":1,\"client_id\":\"" + AppId + "\"}");
                pipe.Write(hs, 0, hs.Length);
                bool subscribed = false;
                var header = new byte[8];
                while (!stopped)
                {
                    if (!ReadExact(pipe, header, 8)) return;
                    int op = BitConverter.ToInt32(header, 0);
                    int len = BitConverter.ToInt32(header, 4);
                    if (len < 0 || len > MaxFrameBytes || op < 0 || op > OpPong) return;
                    var body = new byte[len];
                    if (len > 0 && !ReadExact(pipe, body, len)) return;
                    var json = Encoding.UTF8.GetString(body);
                    if (op == OpPing)
                    {
                        var pong = Frame(OpPong, json);
                        pipe.Write(pong, 0, pong.Length);
                    }
                    else if (op == OpClose) return;
                    else if (op == OpFrame)
                    {
                        if (!subscribed && json.Contains("\"READY\""))
                        {
                            var sub = Frame(OpFrame, "{\"cmd\":\"SUBSCRIBE\",\"evt\":\"ACTIVITY_JOIN\",\"nonce\":\"1\"}");
                            pipe.Write(sub, 0, sub.Length);
                            subscribed = true;
                            continue;
                        }
                        var invite = InviteFromEvent(json);
                        if (invite != null) onInvite(invite);
                    }
                }
            }
        }

        public static Listener Start(Action<string> onInvite)
        {
            if (!IsValidAppId(AppId)) return null;
            var l = new Listener(onInvite);
            l.Start();
            return l;
        }
    }
}
