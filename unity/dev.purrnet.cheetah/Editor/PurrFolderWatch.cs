using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // Tells of the files written, made, deleted and renamed in a folder and those in it, and of those of a whole folder
    // that is moved, renamed or deleted, of which every system says the folder's name alone.
    //
    // On macOS and Linux it is a FileSystemWatcher, which the system tells (FSEvents, inotify): between changes nothing
    // runs. On Windows, Unity's Mono has a thread that looks at every file again and again in its place: with Assets of a
    // thousand files that is a whole core, all the time the editor is open. So Windows is asked here instead, and keeps
    // the changes until Look takes them. In a folder it tells nothing of (some network drives) it is that thread still.
    sealed class PurrFolderWatch : IDisposable
    {
        // The file's path in the folder, its whole path, and whether it's gone from there (deleted, or renamed from it).
        // Both end with '/' for a folder that's gone with what was in it, which nothing says. From any thread
        public delegate void Change(string name, string path, bool gone);

        const uint ListDirectory = 0x1, ShareAll = 0x7, OpenExisting = 3;
        const uint BackupSemantics = 0x02000000, Overlapped = 0x40000000; // The first is what opens a folder
        const uint FileNames = 0x1, FolderNames = 0x2, LastWrite = 0x10;
        const int Removed = 2, Modified = 3, RenamedFrom = 4;
        const int Extended = 2; // FILE_NOTIFY_EXTENDED_INFORMATION, which has the attributes, of what's gone too
        const int Pending = 0x103;
        const int BufferBytes = 64 * 1024; // The most a network drive takes
        const int NoRoom = 28, Made = 0x100; // Linux's ENOSPC and IN_CREATE
        const string LimitKey = "Purr.FolderWatch.Limit";
        static readonly IntPtr invalid = new IntPtr(-1);
        static readonly char[] separators = { '/', '\\' };

        readonly string folder;
        readonly Change changed;
        readonly Action failed; // Changes were lost, or there will be no more of them: watch anew
        readonly List<string> came = new List<string>(); // Folders made, moved here or renamed, whose files Look tells
        FileSystemWatcher watcher, folders;
        IntPtr directory = invalid, buffer, overlapped;
        bool asked, limitAsked;
        int askedAt = Environment.TickCount; // When the folder was last seen to be there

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
            // The thread that looks at every file sees those of a folder that moved, too
            var looks = Application.platform == RuntimePlatform.WindowsEditor && Type.GetType("Mono.Runtime") != null;
            try
            {
                watcher = Watcher(NotifyFilters.FileName | NotifyFilters.LastWrite | (looks ? 0 : NotifyFilters.DirectoryName));
                watcher.Changed += Tell;
                watcher.Created += Tell;
                watcher.Deleted += Tell;
                watcher.Renamed += Tell;
                watcher.EnableRaisingEvents = true;
                if (looks) return;
                // What's gone can't be asked whether it was a folder: this one is told of folders alone
                folders = Watcher(NotifyFilters.DirectoryName);
                folders.Deleted += (_, change) => FolderGone(change.Name);
                folders.Renamed += (_, change) => FolderGone(change.OldName);
                folders.EnableRaisingEvents = true;
            }
            catch
            {
                Dispose();
                throw;
            }
        }

        // Whether Windows tells of the folder, and not a thread that looks at its files
        internal bool Native => directory != invalid;

        FileSystemWatcher Watcher(NotifyFilters filter)
        {
            var made = new FileSystemWatcher(folder) { IncludeSubdirectories = true, NotifyFilter = filter };
            made.Error += (_, error) =>
            {
                // On Linux it's also of each folder that can't be watched, and would be again of a new watch: the others
                // are, and where it's for the system's limit AskLimit says so
                if (Application.platform != RuntimePlatform.LinuxEditor || error.GetException() is InternalBufferOverflowException) failed();
            };
            return made;
        }

        void Tell(object sender, FileSystemEventArgs change)
        {
            if (change is RenamedEventArgs moved) changed(moved.OldName, moved.OldFullPath, true);
            if (change.ChangeType != WatcherChangeTypes.Changed && Directory.Exists(change.FullPath)) FolderCame(change.Name);
            else changed(change.Name, change.FullPath, change.ChangeType == WatcherChangeTypes.Deleted);
        }

        // Hidden folders are no part of a game or a package (purr skips them), and a checkout's .git loses and gets folders
        // at any git command
        static bool Hidden(string name) => string.IsNullOrEmpty(name) || name[0] == '.' || name.Contains("/.") || name.Contains("\\.");

        void FolderGone(string name)
        {
            if (!Hidden(name)) changed(name + "/", Path.Combine(folder, name) + "/", true);
        }

        void FolderCame(string name)
        {
            if (Hidden(name)) return;
            lock (came) came.Add(name);
        }

        /// <summary>Tells of what changed since the last call. On the main thread, each editor update.</summary>
        public void Look()
        {
            Take();
            TellCame();
            if (unchecked(Environment.TickCount - askedAt) < 1000) return;
            askedAt = Environment.TickCount;
            // The folder itself renamed or moved: a watch goes with it, and says nothing
            if (!Directory.Exists(folder)) failed();
            else if (!limitAsked && Application.platform == RuntimePlatform.LinuxEditor) AskLimit();
        }

        void TellCame()
        {
            string[] names;
            lock (came)
            {
                if (came.Count == 0) return;
                names = came.ToArray();
                came.Clear();
            }
            var told = new HashSet<string>();
            foreach (var name in names)
            {
                // One in another that came is told with it
                var within = false;
                for (var at = name.Length; !within && (at = name.LastIndexOfAny(separators, at - 1)) > 0;) within = told.Contains(name.Substring(0, at));
                if (!within && told.Add(name)) TellFiles(name, new DirectoryInfo(Path.Combine(folder, name)));
            }
        }

        // Not what a link leads to, as purr doesn't: links can go round in a circle
        void TellFiles(string name, DirectoryInfo from)
        {
            try
            {
                if ((from.Attributes & FileAttributes.ReparsePoint) != 0) return;
                foreach (var entry in from.EnumerateFileSystemInfos())
                {
                    if (entry.Name[0] == '.') continue;
                    var its = name + "/" + entry.Name;
                    if (entry is DirectoryInfo inner) TellFiles(its, inner);
                    else changed(its, Path.Combine(folder, its), false);
                }
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
            {
                // Gone again already, which is told as well, or not ours to read
            }
        }

        // Linux watches so many folders for all of a user's programs, and Unity's Mono doesn't say when these were more:
        // there is no room for one more then
        void AskLimit()
        {
            limitAsked = true;
            var queue = inotify_init();
            if (queue < 0) return;
            var full = inotify_add_watch(queue, folder, Made) < 0 && Marshal.GetLastWin32Error() == NoRoom;
            close(queue);
            if (!full || SessionState.GetBool(LimitKey, false)) return;
            SessionState.SetBool(LimitKey, true);
            Debug.LogWarning($"Purr: Linux can't watch all the folders in {folder}, as its limit on them is reached (fs.inotify.max_user_watches, {File.ReadAllText("/proc/sys/fs/inotify/max_user_watches").Trim()}). Some changes made outside Unity aren't seen until Unity imports them or you use Build now. Raise it with `sudo sysctl fs.inotify.max_user_watches=1048576` and restart Unity.");
        }

        // What Windows has kept
        void Take()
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
            try
            {
                asked = ReadDirectoryChangesExW(directory, buffer, BufferBytes, true, FileNames | FolderNames | LastWrite, IntPtr.Zero, overlapped, IntPtr.Zero, Extended);
            }
            catch (EntryPointNotFoundException)
            {
                asked = false; // A Windows from before 2017
            }
            return asked;
        }

        // FILE_NOTIFY_EXTENDED_INFORMATION: where the next one is from this one, what happened, the attributes, the
        // name's bytes, the name
        void Read()
        {
            for (var at = buffer;;)
            {
                var next = Marshal.ReadInt32(at);
                var action = Marshal.ReadInt32(at, 4);
                var name = Marshal.PtrToStringUni(at + 84, Marshal.ReadInt32(at, 80) / 2);
                var gone = action == Removed || action == RenamedFrom;
                if (((FileAttributes)Marshal.ReadInt32(at, 56) & FileAttributes.Directory) == 0) changed(name, Path.Combine(folder, name), gone);
                else if (gone) FolderGone(name);
                else if (action != Modified) FolderCame(name);
                if (next == 0) return;
                at += next;
            }
        }

        public void Dispose()
        {
            watcher?.Dispose();
            folders?.Dispose();
            watcher = folders = null;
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

        [DllImport("libc.so.6")]
        static extern int inotify_init();

        [DllImport("libc.so.6", SetLastError = true)]
        static extern int inotify_add_watch(int queue, string path, uint events);

        [DllImport("libc.so.6")]
        static extern int close(int file);

        [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern IntPtr CreateFileW(string name, uint access, uint share, IntPtr security, uint creation, uint flags, IntPtr template);

        [DllImport("kernel32", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        static extern bool ReadDirectoryChangesExW(IntPtr directory, IntPtr buffer, int length, [MarshalAs(UnmanagedType.Bool)] bool subtree,
            uint filter, IntPtr returned, IntPtr overlapped, IntPtr completion, int information);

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
