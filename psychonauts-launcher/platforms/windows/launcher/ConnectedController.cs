using System;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;

namespace PsychonautsLauncher
{
    // Which button prompts suit the connected controller, for the Auto choice
    static class ConnectedController
    {
        [StructLayout(LayoutKind.Sequential)]
        struct RawInputDevice { public IntPtr Handle; public uint Type; }

        const uint TypeHid = 2, DeviceName = 0x20000007;

        [DllImport("user32.dll", SetLastError = true)]
        static extern uint GetRawInputDeviceList([Out] RawInputDevice[] list, ref uint count, uint size);

        [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "GetRawInputDeviceInfoW")]
        static extern uint GetRawInputDeviceInfo(IntPtr device, uint command, StringBuilder data, ref uint size);

        // "original" when there's no controller
        public static string PromptStyle()
        {
            try
            {
                uint count = 0, size = (uint)Marshal.SizeOf(typeof(RawInputDevice));
                if (GetRawInputDeviceList(null, ref count, size) != 0 || count == 0) return "original";
                var devices = new RawInputDevice[count];
                uint got = GetRawInputDeviceList(devices, ref count, size);
                if (got == uint.MaxValue) return "original";
                for (int i = 0; i < got; i++)
                {
                    if (devices[i].Type != TypeHid) continue;
                    uint length = 0;
                    GetRawInputDeviceInfo(devices[i].Handle, DeviceName, null, ref length);
                    if (length == 0 || length > 4096) continue;
                    var name = new StringBuilder((int)length + 1);
                    if (GetRawInputDeviceInfo(devices[i].Handle, DeviceName, name, ref length) == uint.MaxValue) continue;
                    var style = StyleFor(name.ToString());
                    if (style != null) return style;
                }
            }
            catch (Exception) { }
            return "original";
        }

        // Device names look like \\?\HID#VID_054C&PID_0CE6#... over USB and ...VID&0002054c_PID&0ce6... over
        // Bluetooth. Windows puts IG_ in the name of every XInput controller.
        internal static string StyleFor(string device)
        {
            if (Regex.IsMatch(device, "[&_]IG_", RegexOptions.IgnoreCase)) return "xbox";
            var vendor = Regex.Match(device, "VID(?:_|&[0-9A-F]{4})([0-9A-F]{4})", RegexOptions.IgnoreCase);
            if (!vendor.Success) return null;
            switch (vendor.Groups[1].Value.ToUpperInvariant())
            {
                case "054C": return "playstation";
                case "057E": return "switch";
                default: return null;
            }
        }
    }
}
