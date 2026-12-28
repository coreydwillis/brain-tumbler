using System;
using System.Collections.Generic;
using System.Diagnostics.Eventing.Reader;
using System.Globalization;
using System.Linq;

namespace BrainTumbler
{
    static class WindowsErrors
    {
        // The last times that Windows closed a program because of an error. Psychonauts often catches those itself,
        // and then only brain-tumbler.log has them.
        public static string Read(string program)
        {
            var lines = new List<string>();
            try
            {
                var query = new EventLogQuery("Application", PathType.LogName,
                    "*[System[Provider[@Name='Application Error'] and (EventID=1000)] and EventData[Data='" + program + "']]")
                    { ReverseDirection = true };
                using (var reader = new EventLogReader(query))
                {
                    for (var e = reader.ReadEvent(); e != null && lines.Count < 5; e = reader.ReadEvent())
                    {
                        using (e)
                        {
                            // The program, its version and time, the file, its version and time, the code, the offset
                            var data = e.Properties.Select(p => Convert.ToString(p.Value, CultureInfo.InvariantCulture)).ToList();
                            if (data.Count < 8) continue;
                            var when = e.TimeCreated.HasValue ? e.TimeCreated.Value.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture) : "";
                            lines.Add(when + " file=" + data[3] + " version=" + data[4] + " code=" + data[6] + " offset=" + data[7]);
                        }
                    }
                }
            }
            catch (EventLogException) { return "Couldn't be read"; }
            catch (UnauthorizedAccessException) { return "Couldn't be read"; }
            return lines.Count > 0 ? string.Join("\n", lines) : "None";
        }
    }
}
