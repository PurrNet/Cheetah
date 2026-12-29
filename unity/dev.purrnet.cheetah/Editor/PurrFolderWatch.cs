using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // Tells of the files written, made, deleted and renamed in a folder and those in it. In Unity's Mono a
    // FileSystemWatcher is a thread that looks at every file again and again, for each folder: with Assets of a
    // thousand files that is a whole core, all the time the editor is open. On Windows this asks the system instead,
    // which keeps the changes until Look takes them: between them nothing runs. Elsewhere, and in a folder Windows
    // tells nothing of (some network drives), it is still a FileSystemWatcher, which tells from a thread of its own.
    sealed class PurrFolderWatch : IDisposable
    {
        // The file's path in the folder, its whole path, and whether it's gone from there (deleted, or renamed from it)
        public delegate void Change(string name, string path, bool gone);

        const uint ListDirectory = 0x1, ShareAll = 0x7, OpenExisting = 3;
        const uint BackupSemantics = 0x02000000, Overlapped = 0x40000000; // The first is what opens a folder
        const uint FileNames = 0x1, LastWrite = 0x10;
        const int Removed = 2, RenamedFrom = 4;
        const int Pending = 0x103;
        const int BufferBytes = 64 * 1024; // The most a network drive takes
        static readonly IntPtr invalid = new IntPtr(-1);

        readonly string folder;
        readonly Change changed;
        readonly Action failed; // Changes were lost, or there will be no more of them: watch anew
        FileSystemWatcher watcher;
        IntPtr directory = invalid, buffer, overlapped;
        bool asked;

        public PurrFolderWatch(string folder, Change changed, Action failed)
        {
            this.folder = folder;
            this.changed = changed;
            this.failed = failed;
            if (Application.platform == RuntimePlatform.WindowsEditor)
            {
                directory = CreateFileW(folder, ListDirectory, ShareAll, IntPtr.Zero, OpenExisting, BackupSemantics | Overlapped, IntPtr.Zero);
                if (directory != invalid)
                {
                    buffer = Marshal.AllocHGlobal(BufferBytes);
                    overlapped = Marshal.AllocHGlobal(Marshal.SizeOf<NativeOverlapped>());
                    if (Ask()) return;
                    Dispose();
                }
            }
            try
            {
                watcher = new FileSystemWatcher(folder)
                {
                    IncludeSubdirectories = true,
                    NotifyFilter = NotifyFilters.FileName | NotifyFilters.LastWrite
                };
                watcher.Changed += Tell;
                watcher.Created += Tell;
                watcher.Deleted += Tell;
                watcher.Renamed += Tell;
                watcher.Error += (_, __) => failed();
                watcher.EnableRaisingEvents = true;
            }
            catch
            {
                watcher?.Dispose();
                throw;
            }
        }

        // Whether Windows tells of the folder, and not a thread that looks at its files
        internal bool Native => directory != invalid;

        void Tell(object sender, FileSystemEventArgs change)
        {
            if (change is RenamedEventArgs moved) changed(moved.OldName, moved.OldFullPath, true);
            changed(change.Name, change.FullPath, change.ChangeType == WatcherChangeTypes.Deleted);
        }

        /// <summary>Tells of what changed since the last call. On the main thread, each editor update.</summary>
        public void Look()
        {
            // The status is the first field, which the system writes when it has something: no call is made until then
            while (asked && Marshal.ReadIntPtr(overlapped).ToInt64() != Pending)
            {
                asked = false;
                var good = GetOverlappedResult(directory, overlapped, out var bytes, false);
                if (good && bytes > 0) Read();
                // No bytes: more changed than the buffer holds
                if (!good || bytes == 0 || !Ask())
                {
                    failed();
                    return;
                }
            }
        }

        bool Ask()
        {
            Marshal.StructureToPtr(new NativeOverlapped(), overlapped, false);
            asked = ReadDirectoryChangesW(directory, buffer, BufferBytes, true, FileNames | LastWrite, IntPtr.Zero, overlapped, IntPtr.Zero);
            return asked;
        }

        // FILE_NOTIFY_INFORMATION: where the next one is from this one, what happened, the name's bytes, the name
        void Read()
        {
            for (var at = buffer;;)
            {
                var next = Marshal.ReadInt32(at);
                var action = Marshal.ReadInt32(at, 4);
                var name = Marshal.PtrToStringUni(at + 12, Marshal.ReadInt32(at, 8) / 2);
                changed(name, Path.Combine(folder, name), action == Removed || action == RenamedFrom);
                if (next == 0) return;
                at += next;
            }
        }

        public void Dispose()
        {
            watcher?.Dispose();
            watcher = null;
            if (directory != invalid)
            {
                if (asked)
                {
                    // The system writes to the memory until the request has ended
                    CancelIoEx(directory, overlapped);
                    GetOverlappedResult(directory, overlapped, out _, true);
                    asked = false;
                }
                CloseHandle(directory);
                directory = invalid;
            }
            Marshal.FreeHGlobal(buffer);
            Marshal.FreeHGlobal(overlapped);
            buffer = overlapped = IntPtr.Zero;
        }

        [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern IntPtr CreateFileW(string name, uint access, uint share, IntPtr security, uint creation, uint flags, IntPtr template);

        [DllImport("kernel32", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        static extern bool ReadDirectoryChangesW(IntPtr directory, IntPtr buffer, int length, [MarshalAs(UnmanagedType.Bool)] bool subtree,
            uint filter, IntPtr returned, IntPtr overlapped, IntPtr completion);

        [DllImport("kernel32", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        static extern bool GetOverlappedResult(IntPtr file, IntPtr overlapped, out int bytes, [MarshalAs(UnmanagedType.Bool)] bool wait);

        [DllImport("kernel32", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        static extern bool CancelIoEx(IntPtr file, IntPtr overlapped);

        [DllImport("kernel32", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        static extern bool CloseHandle(IntPtr handle);
    }
}
