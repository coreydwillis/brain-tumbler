using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.Win32.SafeHandles;

// Windows DLLs come from System32, never from the directory this binary runs from (e.g. Downloads).
[assembly: DefaultDllImportSearchPaths(DllImportSearchPath.System32)]

namespace BrainTumblerMultiplayer
{
    static class WindowsFiles
    {
        public static string Explorer { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows), "explorer.exe"); } }

        public static string System(string name) { return Path.Combine(Environment.SystemDirectory, name); }

        public static void OpenFolder(string folder)
        {
            using (Process.Start(new ProcessStartInfo(Explorer, "\"" + folder + "\"") { UseShellExecute = false })) { }
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
        static extern bool DeleteFile(string path);

        /// <summary>Drop the Mark-of-the-Web zone identifier so Windows loads DLLs and EXEs without warnings.</summary>
        public static void Unblock(string path)
        {
            try { DeleteFile(path + ":Zone.Identifier"); } catch (Exception) { }
        }
    }

    /// <summary>
    /// Holds every folder on a path open, from the drive root down, so none of them can be renamed,
    /// deleted or swapped for a junction while files are written below it. Links are opened without
    /// being followed and are refused.
    /// </summary>
    sealed class FolderLock : IDisposable
    {
        const uint ListDirectory = 0x1, ReadAttributes = 0x80;
        const uint ShareReadWrite = 0x3; // no FILE_SHARE_DELETE, which is what blocks a swap
        const uint OpenExisting = 3;
        const uint BackupSemantics = 0x02000000, OpenReparsePoint = 0x00200000;
        const int FileAttributeTagInfo = 9;
        const int FileNotFound = 2, PathNotFound = 3, AccessDenied = 5;
        const uint NameSurrogate = 0x20000000; // tag bit set on symlinks and junctions, not on cloud files

        [StructLayout(LayoutKind.Sequential)]
        struct AttributeTag { public uint Attributes; public uint Tag; }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern SafeFileHandle CreateFile(string name, uint access, uint share, IntPtr security, uint disposition, uint flags, IntPtr template);

        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool GetFileInformationByHandleEx(SafeFileHandle file, int infoClass, out AttributeTag info, uint size);

        readonly List<KeyValuePair<string, SafeFileHandle>> held = new List<KeyValuePair<string, SafeFileHandle>>();

        /// <summary>Create any missing folders and lock the whole path.</summary>
        public FolderLock(string folder)
        {
            try
            {
                foreach (var part in Chain(folder))
                {
                    var handle = Open(part);
                    if (handle == null)
                    {
                        // The parent is already held, so this creates the folder where we expect
                        Directory.CreateDirectory(part);
                        handle = Open(part);
                        if (handle == null) throw new DirectoryNotFoundException("Could not create " + part);
                    }
                    held.Add(new KeyValuePair<string, SafeFileHandle>(part, handle));
                    RejectLink(part, handle);
                }
            }
            catch
            {
                Dispose();
                throw;
            }
        }

        /// <summary>Check the folders again. Call once a file exists below them: a folder that is not empty cannot become a junction.</summary>
        public void Verify()
        {
            foreach (var item in held) RejectLink(item.Key, item.Value);
        }

        public void Dispose()
        {
            for (int i = held.Count - 1; i >= 0; i--) held[i].Value.Dispose();
            held.Clear();
        }

        /// <summary>Refuse a path if it, or any existing folder above it, is a link.</summary>
        public static void RejectLinks(string path)
        {
            foreach (var part in Chain(path))
            {
                using (var handle = Open(part))
                {
                    if (handle == null) return;
                    RejectLink(part, handle);
                }
            }
        }

        static IEnumerable<string> Chain(string path)
        {
            var parts = new Stack<string>();
            for (var p = Path.GetFullPath(path).TrimEnd('\\'); !string.IsNullOrEmpty(p); p = Path.GetDirectoryName(p))
                parts.Push(p.EndsWith(":", StringComparison.Ordinal) ? p + "\\" : p);
            return parts;
        }

        static SafeFileHandle Open(string path)
        {
            // Some parent folders can be passed through but not listed, so fall back to attributes only
            foreach (var access in new[] { ListDirectory | ReadAttributes, ReadAttributes })
            {
                var handle = CreateFile(path, access, ShareReadWrite, IntPtr.Zero, OpenExisting, BackupSemantics | OpenReparsePoint, IntPtr.Zero);
                if (!handle.IsInvalid) return handle;
                int error = Marshal.GetLastWin32Error();
                handle.Dispose();
                if (error == FileNotFound || error == PathNotFound) return null;
                if (error != AccessDenied || access == ReadAttributes) throw new IOException("Could not check " + path, new Win32Exception(error));
            }
            return null;
        }

        static void RejectLink(string path, SafeFileHandle handle)
        {
            AttributeTag info;
            if (!GetFileInformationByHandleEx(handle, FileAttributeTagInfo, out info, (uint)Marshal.SizeOf(typeof(AttributeTag))))
                throw new IOException("Could not check " + path, new Win32Exception(Marshal.GetLastWin32Error()));
            if ((info.Attributes & (uint)FileAttributes.ReparsePoint) != 0 && (info.Tag & NameSurrogate) != 0)
                throw new InvalidDataException("The install path goes through a symbolic link or junction: " + path);
        }
    }

    static class FileUtil
    {
        public static void WriteAtomic(string path, byte[] data)
        {
            var full = Path.GetFullPath(path);
            using (var folders = new FolderLock(Path.GetDirectoryName(full)))
            {
                var tmp = full + "." + Guid.NewGuid().ToString("N") + ".tmp";
                var stream = new FileStream(tmp, FileMode.CreateNew, FileAccess.Write);
                try
                {
                    using (stream)
                    {
                        folders.Verify();
                        stream.Write(data, 0, data.Length);
                    }
                    FolderLock.RejectLinks(full);
                    if (File.Exists(full))
                    {
                        File.SetAttributes(full, FileAttributes.Normal);
                        File.Replace(tmp, full, null);
                    }
                    else
                    {
                        File.Move(tmp, full);
                    }
                }
                finally
                {
                    File.Delete(tmp);
                }
            }
        }
    }

    static class Trees
    {
        public static void Delete(string folder)
        {
            if (!Directory.Exists(folder))
                return;
            if (!IsLink(folder))
            {
                foreach (var f in Directory.GetFiles(folder))
                {
                    File.SetAttributes(f, FileAttributes.Normal);
                    File.Delete(f);
                }
                foreach (var d in Directory.GetDirectories(folder))
                    Delete(d);
            }
            for (int attempt = 0; ; attempt++)
            {
                try { Directory.Delete(folder); return; }
                catch (IOException)
                {
                    if (attempt >= 10) throw;
                    Thread.Sleep(100);
                }
            }
        }

        public static bool IsLink(string path)
        {
            return (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0;
        }
    }

    static class Shortcut
    {
        public static void Create(string lnk, string target, string workDir, string icon, string description, string arguments = "")
        {
            Directory.CreateDirectory(Path.GetDirectoryName(lnk));
            var shellType = Type.GetTypeFromProgID("WScript.Shell");
            dynamic shell = Activator.CreateInstance(shellType);
            try
            {
                dynamic sc = shell.CreateShortcut(lnk);
                sc.TargetPath = target;
                sc.Arguments = arguments;
                sc.WorkingDirectory = workDir;
                sc.IconLocation = icon + ",0";
                sc.Description = description;
                sc.Save();
                Marshal.FinalReleaseComObject(sc);
            }
            finally
            {
                Marshal.FinalReleaseComObject(shell);
            }
        }

        public static string Target(string lnk)
        {
            dynamic shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
            try
            {
                dynamic sc = shell.CreateShortcut(lnk);
                string target = sc.TargetPath;
                Marshal.FinalReleaseComObject(sc);
                return target;
            }
            finally
            {
                Marshal.FinalReleaseComObject(shell);
            }
        }
    }
}
