using System;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using Microsoft.Win32.SafeHandles;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The package's own purr. A released package names, for each system an editor runs on, the archive of the purr
    // that was released with it (Release~/purr.json: its name, size and SHA-256), and fetches it the first time it
    // is needed on a machine, without asking: into a folder of the machine's user, by its version, so two projects
    // on two versions each have theirs and one version is fetched once. Nothing is asked of the user and nothing is
    // signed in to. The project's own choice comes first (PURR_COMMAND, Project Settings), and a package that names no
    // archive (this repository's checkout) fetches nothing: PurrSettings.Find.
    //
    // It is fetched on a thread of its own, which Unity's script reload ends: what was fetched stays in a file and
    // the next load goes on from there. One program of the machine's fetches it at a time, of any engine's (Hold).
    // Play and "Build now" wait for it (Wait), so that a press of Play either
    // plays or says why not. What it counts by and says is the one table every engine's has (PurrFetchWords).
    [InitializeOnLoad]
    public static class PurrToolchain
    {
        /// <summary>
        /// Environment variable with the address purr is downloaded from. It can contain <c>{version}</c> and
        /// <c>{name}</c>.
        /// </summary>
        public const string SourceVariable = "PURR_RELEASES";

        /// <summary>Environment variable with the folder downloaded purr versions are kept in.</summary>
        public const string FolderVariable = "PURR_TOOLCHAINS";

        [Serializable]
        sealed class Release
        {
            public string source;       // Where an archive is, with {version} and {name} in it: the file, or what sends to it
            public Archive[] archives;  // None in a checkout of the repository, which builds its own purr
        }

        [Serializable]
        sealed class Archive
        {
            public string host;    // windows-x64, macos-arm64, macos-x64, linux-x64
            public string name;    // The file's name in the release: a zip with the installation's folders at its root
            public long bytes;
            public string sha256;  // Of the file, in hexadecimal
        }

        // A fetch that can't go on, with what to do about it
        sealed class Failure : Exception
        {
            public readonly bool again; // Asking again may answer otherwise (the network, the server)

            public Failure(string message, bool again = false) : base(message)
            {
                this.again = again;
            }
        }

        enum Phase { Idle, Fetching, Ready, Failed }

        const string TaskName = "PurrNet Cheetah: fetching purr";
        const int Megabyte = 1024 * 1024;

        // What is fetched, read on the main thread and only read by the fetch's
        static string version;   // The package's, which is its purr's
        static string host;      // This editor's system
        static Archive archive;  // The release's archive for it, or null
        static string url;       // Where it is
        static string folder;    // Where the purr is once fetched: <root>/<version>-<the hash's start>
        static string part;      // The archive as far as it is fetched, by whichever program
        static string unpacked;  // The archive being unpacked
        static string locked;    // Whose fetch it is, of every program's on the machine
        static string missing;   // Why no archive is fetched though the release has some

        static readonly object gate = new object();
        static Thread thread;
        static volatile bool stop;
        static volatile HttpWebRequest asking;
        static volatile int phase = (int)Phase.Idle;
        static volatile bool unpacking;
        static long got, total;
        static volatile string failure;
        static volatile bool stoppedWaiting; // Play's wait for it was cancelled by the user
        static Phase shown = Phase.Idle;
        static int task = -1;

        // A test's: how long a request may say nothing, and the first wait before asking again, which the others go by
        internal static int TimeoutMs = PurrFetchWords.SilenceMs;
        internal static int WaitMs = PurrFetchWords.WaitsMs[0];

        static PurrToolchain()
        {
            if (AssetDatabase.IsAssetImportWorkerProcess()) return;
            if (PurrNet.Cheetah.Unity.PurrLibrary.IsVirtualPlayer)
            {
                Read(); // Where the main editor's is, which fetches it
                return;
            }
            foreach (var item in Progress.EnumerateItems())
            {
                if (item.name == TaskName) Progress.Remove(item.id); // One a script reload left
            }
            AssemblyReloadEvents.beforeAssemblyReload += Stop;
            EditorApplication.quitting += Stop;
            EditorApplication.update += Pump;
            Read();
            // The settings are read once the editor has loaded them
            EditorApplication.delayCall += () =>
            {
                if (Wanted) Begin();
            };
        }

        /// <summary>The purr version this package needs, or null in a checkout of the repository.</summary>
        public static string Version => archive != null || missing != null ? version : null;

        /// <summary>Whether the project uses the package's own purr.</summary>
        public static bool Wanted => (archive != null || missing != null) && !PurrSettings.NamesOne;

        /// <summary>Whether purr is downloading now.</summary>
        public static bool Fetching => phase == (int)Phase.Fetching;

        /// <summary>Whether the package's own purr is installed.</summary>
        public static bool Installed => archive != null && File.Exists(Command);

        /// <summary>Whether the package's purr is still on its way. Starts the download if needed.</summary>
        public static bool Coming()
        {
            if (!Wanted || archive == null || Installed || phase == (int)Phase.Failed) return false;
            if (!Fetching) Begin();
            return Fetching;
        }

        static string ExecutableName => Application.platform == RuntimePlatform.WindowsEditor ? "purr.exe" : "purr";

        // A test's: where the purr is once fetched, the archive as far as it is, and the file whose holder fetches it
        internal static string Folder => folder;
        internal static string PartFile => part;
        internal static string LockFile => locked;

        static string Command => Path.Combine(folder, "bin", ExecutableName);

        /// <summary>
        /// The path of the package's purr command. If null, <paramref name="where"/> says why, or is null if the
        /// package has none.
        /// </summary>
        public static string Find(out string where)
        {
            where = null;
            if (archive == null)
            {
                where = missing;
                return null;
            }
            if (File.Exists(Command))
            {
                where = $"the package's own, purr {version}";
                return Command;
            }
            switch ((Phase)phase)
            {
                case Phase.Fetching:
                    where = $"purr {version} is still downloading ({Progressed()})" +
                            (stoppedWaiting ? ". Press Play again to wait for it." : ". The game builds once it's here.");
                    break;
                case Phase.Failed:
                    where = failure;
                    break;
                default:
                    where = $"purr {version} isn't on this machine yet ({folder}). The editor downloads it. Play and Build now wait for it.";
                    break;
            }
            return null;
        }

        /// <summary>
        /// Waits for the package's purr to download, showing a progress bar. Returns false if it fails.
        /// </summary>
        public static bool Wait()
        {
            if (!Wanted) return true;
            return Await();
        }

        // The same, whatever the project's own choice of purr is (a test's)
        internal static bool Await()
        {
            if (archive == null) return false;
            if (Installed)
            {
                Pump();
                return true;
            }
            Begin();
            stoppedWaiting = false;
            var bar = !Application.isBatchMode;
            while (Fetching)
            {
                if (bar && EditorUtility.DisplayCancelableProgressBar("PurrNet Cheetah", $"Downloading purr {version}: {Progressed()}", Fraction()))
                {
                    stoppedWaiting = true;
                    break;
                }
                Thread.Sleep(50);
            }
            if (bar) EditorUtility.ClearProgressBar();
            Pump();
            return Installed;
        }

        // Starts the fetch where none is going on and the purr isn't here: after a failure too
        internal static void Begin()
        {
            if (archive == null || Installed) return;
            lock (gate)
            {
                if (thread != null && thread.IsAlive)
                {
                    if (!stop) return;
                    thread.Join(); // One that was told to end, which it does within a request's time
                }
                stop = false;
                failure = null;
                unpacking = false;
                Interlocked.Exchange(ref got, 0);
                Interlocked.Exchange(ref total, archive.bytes);
                phase = (int)Phase.Fetching;
                thread = new Thread(Run) { IsBackground = true, Name = "PurrNet Cheetah: fetching purr" };
                thread.Start();
            }
            // Nothing is said in the Console: Background Tasks has its line (Pump), and Play's wait its bar
        }

        // Ends the fetch as far as it is: Unity loads the scripts again, or closes. What was fetched stays.
        static void Stop()
        {
            Thread ending;
            lock (gate)
            {
                ending = thread;
                stop = true;
            }
            try
            {
                asking?.Abort();
            }
            catch (Exception)
            {
                // A request that ended as it was asked to
            }
            if (ending != null && ending.IsAlive) ending.Join(5000);
            if (task >= 0 && Progress.Exists(task)) Progress.Remove(task);
            task = -1;
        }

        // On the main thread, between frames: the Background Tasks' line, and what a fetch that ended means
        static void Pump()
        {
            var now = (Phase)phase;
            if (now == Phase.Fetching && !Application.isBatchMode)
            {
                if (task < 0 || !Progress.Exists(task)) task = Progress.Start(TaskName, $"purr {version}");
                Progress.Report(task, Fraction(), Progressed());
            }
            if (now == shown) return;
            shown = now;
            if (now == Phase.Fetching) return;
            if (task >= 0 && Progress.Exists(task)) Progress.Remove(task);
            task = -1;
            // The game can be built now; or it can't, and the build that is owed says why in the Console, as it says
            // any reason the game isn't built (PurrBuild.Start)
            if (now == Phase.Ready || now == Phase.Failed) PurrBuild.Changed(false);
        }

        static float Fraction()
        {
            var of = Interlocked.Read(ref total);
            return of > 0 ? Mathf.Clamp01((float)Interlocked.Read(ref got) / of) : 0;
        }

        static string Progressed()
        {
            if (unpacking) return "unpacking";
            return $"{Megabytes(Interlocked.Read(ref got))} of {Megabytes(Interlocked.Read(ref total))} MB";
        }

        static long Megabytes(long bytes)
        {
            return (bytes + Megabyte / 2) / Megabyte;
        }

        // What the package names, for this editor's system
        static void Read()
        {
            var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(PurrToolchain).Assembly);
            if (package == null)
            {
                Configure(null, null);
                return;
            }
            var file = Path.Combine(package.resolvedPath, "Release~", "purr.json");
            Configure(File.Exists(file) ? File.ReadAllText(file) : null, package.version);
        }

        // `release`: the text of Release~/purr.json. A test names its own, and Read() puts the package's back.
        internal static void Configure(string release, string packageVersion)
        {
            Stop();
            phase = (int)Phase.Idle;
            shown = Phase.Idle;
            failure = null;
            stoppedWaiting = false;
            archive = null;
            missing = null;
            version = packageVersion;
            host = Host();
            Release read = null;
            if (!string.IsNullOrEmpty(release))
            {
                try
                {
                    read = JsonUtility.FromJson<Release>(release);
                }
                catch (ArgumentException)
                {
                    missing = PurrFetchWords.Unread();
                    return;
                }
            }
            if (read == null || read.archives == null || read.archives.Length == 0) return;
            foreach (var one in read.archives)
            {
                if (one.host == host) archive = one;
            }
            // An x64 purr runs on Windows on Arm
            if (archive == null && host == "windows-arm64")
            {
                foreach (var one in read.archives)
                {
                    if (one.host == "windows-x64") archive = one;
                }
            }
            if (archive == null)
            {
                missing = PurrFetchWords.Missing(version, host);
                return;
            }
            var hash = (archive.sha256 ?? "").Trim().ToLowerInvariant();
            if (hash.Length != 64 || archive.bytes <= 0 || string.IsNullOrEmpty(archive.name) || archive.name.IndexOfAny(new[] { '/', '\\' }) >= 0)
            {
                missing = PurrFetchWords.Invalid(host);
                archive = null;
                return;
            }
            archive.sha256 = hash;
            var source = Environment.GetEnvironmentVariable(SourceVariable);
            if (string.IsNullOrEmpty(source)) source = read.source ?? "";
            url = source.Contains("{name}")
                ? source.Replace("{version}", version).Replace("{name}", archive.name)
                : $"{source.TrimEnd('/')}/v{version}/{archive.name}";
            var root = Environment.GetEnvironmentVariable(FolderVariable);
            if (string.IsNullOrEmpty(root))
            {
                var local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
                if (string.IsNullOrEmpty(local)) local = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".local", "share");
                root = Path.Combine(local, "PurrNet", "Cheetah", "purr");
            }
            root = Path.GetFullPath(root);
            folder = Path.Combine(root, $"{version}-{hash.Substring(0, 12)}");
            part = folder + ".part";
            unpacked = folder + ".unpacking";
            locked = folder + ".lock";
            if (File.Exists(Command)) phase = (int)Phase.Ready;
            shown = (Phase)phase;
        }

        // Puts the package's own back after a test's
        internal static void Restore()
        {
            Read();
        }

        static string Host()
        {
            var cpu = RuntimeInformation.ProcessArchitecture == Architecture.Arm64 ? "arm64" : "x64";
            switch (Application.platform)
            {
                case RuntimePlatform.WindowsEditor: return "windows-" + cpu;
                case RuntimePlatform.OSXEditor: return "macos-" + cpu;
                default: return "linux-" + cpu;
            }
        }

        // The fetch, on its own thread: nothing of Unity's is touched here
        static void Run()
        {
            try
            {
                Fetch();
                phase = (int)(stop ? Phase.Idle : Phase.Ready);
            }
            catch (Exception e)
            {
                failure = PurrFetchWords.Failed(version, e is Failure ? e.Message : $"{e.GetType().Name}: {e.Message}", url, folder);
                phase = (int)(stop ? Phase.Idle : Phase.Failed);
            }
        }

        sealed class Stopped : Exception
        {
        }

        static void Fetch()
        {
            try
            {
                Folders(Path.GetDirectoryName(folder));
                using (Hold())
                {
                    if (!File.Exists(Command)) Whole(); // Another program may have fetched it as this one waited
                }
            }
            catch (Stopped)
            {
                // The scripts are loaded again, or the editor closes: the next load goes on
            }
        }

        // The lock, which every engine's fetch of this purr takes and the system frees with its program, once no other
        // program has it. On Windows the file is open, shared with
        // nobody, and gone as it's closed; elsewhere it's under flock(2), and stays
        static FileStream Hold()
        {
            var unix = Path.DirectorySeparatorChar == '/';
            var taken = !unix ? 32 : Application.platform == RuntimePlatform.OSXEditor ? 35 : 11; // ERROR_SHARING_VIOLATION, or EWOULDBLOCK
            for (var refused = 0; ;)
            {
                FileStream file = null;
                try
                {
                    file = new FileStream(locked, FileMode.OpenOrCreate, FileAccess.Write, unix ? FileShare.ReadWrite : FileShare.None, 1,
                        unix ? FileOptions.None : FileOptions.DeleteOnClose);
                    if (!unix || flock(file.SafeFileHandle, Exclusive | WithoutWaiting) == 0) return file;
                    var error = Marshal.GetLastWin32Error();
                    // A file system with no locks refuses otherwise: it goes on without, as the folder's rename decides
                    if (error != taken) return file;
                    file.Dispose();
                    refused = 0;
                }
                // (Unity 7's .NET takes a shared flock(2) of its own as it opens a file, so there the open is refused too)
                catch (IOException e) when (file == null && (e.HResult & 0xFFFF) == taken)
                {
                    refused = 0;
                }
                catch (Exception e) when (file == null && (e is IOException || e is UnauthorizedAccessException))
                {
                    // One that's being deleted is refused for a moment
                    if (++refused >= PurrFetchWords.LockTries) throw new Failure(PurrFetchWords.NoWrite(locked));
                }
                // How far the other program is, is how far this is
                Interlocked.Exchange(ref got, File.Exists(part) ? new FileInfo(part).Length : 0);
                for (var waited = 0; waited < PurrFetchWords.LockWaitMs && !stop; waited += 50) Thread.Sleep(50);
                if (stop) throw new Stopped();
            }
        }

        const int Exclusive = 2, WithoutWaiting = 4; // LOCK_EX and LOCK_NB

        [DllImport("libc", SetLastError = true)]
        static extern int flock(SafeFileHandle file, int operation);

        static void Whole()
        {
            // An archive that isn't the one named is fetched once more from its start: what was kept of an earlier
            // fetch may be of another file
            for (var whole = 0; ; whole++)
            {
                Download();
                var hash = Sha256(part);
                if (hash == archive.sha256) break;
                File.Delete(part);
                if (whole == 1)
                {
                    throw new Failure(PurrFetchWords.WrongHash(url, hash, archive.sha256));
                }
                Interlocked.Exchange(ref got, 0);
            }
            unpacking = true;
            try
            {
                Unpack();
                if (!File.Exists(Path.Combine(unpacked, "bin", ExecutableName))) throw new Failure(PurrFetchWords.NotPurr(url, ExecutableName));
                Place();
            }
            finally
            {
                try
                {
                    if (Directory.Exists(unpacked)) Directory.Delete(unpacked, true);
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
                {
                    // A scanner still holds one of its files: the next fetch starts by deleting it, and what failed is said
                }
            }
            File.Delete(part);
        }

        // A folder, or a file, that can't be written is the disk's, which asking the source again doesn't mend
        static void Folders(string path)
        {
            try
            {
                Directory.CreateDirectory(path);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
            {
                throw new Failure(PurrFetchWords.NoFolder(path));
            }
        }

        static void Kept(string path, Action write)
        {
            try
            {
                write();
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
            {
                throw new Failure(PurrFetchWords.NoWrite(path));
            }
        }

        // The archive into `part`, from where it ends
        static void Download()
        {
            var failed = 0;
            while (true)
            {
                if (stop) throw new Stopped();
                var have = File.Exists(part) ? new FileInfo(part).Length : 0;
                if (have > archive.bytes)
                {
                    File.Delete(part);
                    have = 0;
                }
                Interlocked.Exchange(ref got, have);
                if (have == archive.bytes) return;
                try
                {
                    More(have);
                    failed = 0;
                }
                catch (Failure e) when (e.again)
                {
                    if (stop) throw new Stopped();
                    var now = File.Exists(part) ? new FileInfo(part).Length : 0;
                    if (now > have) failed = 0; // It gained something: the count is of fetches that gain nothing
                    else if (++failed >= PurrFetchWords.Attempts) throw new Failure(PurrFetchWords.Tried(e.Message, PurrFetchWords.Attempts));
                    var waits = PurrFetchWords.WaitsMs;
                    var wait = (int)((long)WaitMs * waits[Math.Min(Math.Max(failed, 1), waits.Length) - 1] / waits[0]);
                    for (var waited = 0; waited < wait && !stop; waited += 50) Thread.Sleep(Math.Min(50, wait - waited));
                }
            }
        }

        // One request for the archive from `have` on, written to `part` as it comes
        static void More(long have)
        {
            HttpWebResponse response;
            try
            {
                response = Ask(have);
            }
            catch (Exception e) when (e is WebException || e is IOException)
            {
                if (stop) throw new Stopped();
                switch ((e as WebException)?.Status)
                {
                    case WebExceptionStatus.Timeout: throw new Failure(PurrFetchWords.Silent(url, TimeoutMs / 1000), true);
                    case WebExceptionStatus.TrustFailure:
                    case WebExceptionStatus.SecureChannelFailure: throw new Failure(PurrFetchWords.NoTls(url), true);
                    default: throw new Failure(PurrFetchWords.Unreachable(url, e.Message), true);
                }
            }
            using (response)
            {
                var code = (int)response.StatusCode;
                if (code == 416)
                {
                    File.Delete(part); // What is kept isn't a start of the file there
                    throw new Failure(PurrFetchWords.NoResume(url, have), true);
                }
                if (code == 404) throw new Failure(PurrFetchWords.Gone(url));
                if (code != 200 && code != 206) throw new Failure(PurrFetchWords.Status(url, code), code == 408 || code == 429 || code >= 500);
                // A server that sends the whole file again, whatever was asked, is taken from the start
                var append = code == 206 && have > 0 && Starts(response.Headers["Content-Range"], have);
                if (code == 206 && !append && have > 0) throw new Failure(PurrFetchWords.WrongPart(url), true);
                if (!append) Interlocked.Exchange(ref got, 0);
                var written = append ? have : 0;
                using (var from = response.GetResponseStream())
                {
                    // Each write reaches the file as it's made (no buffer of the stream's own), so one that fails is seen there
                    FileStream to = null;
                    Kept(part, () => to = new FileStream(part, append ? FileMode.Append : FileMode.Create, FileAccess.Write, FileShare.Read, 1));
                    using (to)
                    {
                        var buffer = new byte[64 * 1024];
                        while (written <= archive.bytes)
                        {
                            if (stop) throw new Stopped();
                            int read;
                            try
                            {
                                read = from.Read(buffer, 0, buffer.Length);
                            }
                            catch (Exception e) when (e is WebException || e is IOException)
                            {
                                if (stop) throw new Stopped();
                                throw new Failure((e as WebException)?.Status == WebExceptionStatus.Timeout
                                    ? PurrFetchWords.Silent(url, TimeoutMs / 1000) : PurrFetchWords.Cut(url, written, archive.bytes), true);
                            }
                            if (read <= 0) break;
                            if (written + read <= archive.bytes) Kept(part, () => to.Write(buffer, 0, read));
                            written += read;
                            Interlocked.Exchange(ref got, Math.Min(written, archive.bytes));
                        }
                    }
                }
                if (written > archive.bytes)
                {
                    File.Delete(part); // Another file's
                    throw new Failure(PurrFetchWords.Longer(url, archive.bytes));
                }
                if (written < archive.bytes) throw new Failure(PurrFetchWords.Cut(url, written, archive.bytes), true);
            }
        }

        // "bytes 1000-1999/2000" starts at 1000
        static bool Starts(string range, long at)
        {
            if (string.IsNullOrEmpty(range)) return false;
            var space = range.IndexOf(' ');
            var dash = range.IndexOf('-');
            return space >= 0 && dash > space && long.TryParse(range.Substring(space + 1, dash - space - 1), out var from) && from == at;
        }

        // Asks for the archive from `have` on, following where it is sent: the source may answer with the file or
        // with where it is for now (a link that ends), so each ask starts at the source again
        static HttpWebResponse Ask(long have)
        {
            if (!Uri.TryCreate(url, UriKind.Absolute, out var at) || at.Scheme != Uri.UriSchemeHttps && at.Scheme != Uri.UriSchemeHttp)
            {
                throw new Failure(PurrFetchWords.Address(url));
            }
            var secure = at.Scheme == Uri.UriSchemeHttps;
            for (var hop = 0; hop <= PurrFetchWords.Redirects; hop++)
            {
                if (at.Scheme != Uri.UriSchemeHttps && (secure || at.Scheme != Uri.UriSchemeHttp))
                {
                    throw new Failure(PurrFetchWords.Insecure(url, at.GetLeftPart(UriPartial.Authority)));
                }
#pragma warning disable SYSLIB0014 // Its Abort ends a download from another thread, and Unity 6000.0's Mono has it
                var request = (HttpWebRequest)WebRequest.Create(at);
#pragma warning restore SYSLIB0014
                request.AllowAutoRedirect = false;
                request.UserAgent = "PurrNet-Cheetah";
                request.Timeout = TimeoutMs;
                request.ReadWriteTimeout = TimeoutMs;
                request.AutomaticDecompression = DecompressionMethods.None;
                if (have > 0) request.AddRange(have);
                asking = request;
                if (stop) throw new Stopped();
                HttpWebResponse response;
                try
                {
                    response = (HttpWebResponse)request.GetResponse();
                }
                catch (WebException e) when (e.Response is HttpWebResponse refused)
                {
                    response = refused; // An answer that says no: its code is read
                }
                var code = (int)response.StatusCode;
                if (code < 300 || code >= 400 || code == 304) return response;
                var to = response.Headers["Location"];
                response.Close();
                if (string.IsNullOrEmpty(to)) throw new Failure(PurrFetchWords.Nowhere(url, code));
                at = new Uri(at, to);
            }
            throw new Failure(PurrFetchWords.Round(url));
        }

        static string Sha256(string file)
        {
            using (var sha = SHA256.Create())
            using (var stream = File.OpenRead(file))
            {
                var text = new StringBuilder(64);
                foreach (var b in sha.ComputeHash(stream)) text.Append(b.ToString("x2"));
                return text.ToString();
            }
        }

        [DllImport("libc", SetLastError = true)]
        static extern int chmod(string path, uint mode);

        // The archive into `unpacked`, a folder nothing else reads
        static void Unpack()
        {
            if (Directory.Exists(unpacked)) Directory.Delete(unpacked, true);
            Folders(unpacked);
            var root = Path.GetFullPath(unpacked) + Path.DirectorySeparatorChar;
            var unix = Path.DirectorySeparatorChar == '/';
            ZipArchive zip;
            try
            {
                zip = ZipFile.OpenRead(part);
            }
            catch (InvalidDataException e)
            {
                throw new Failure(PurrFetchWords.Damaged(url, e.Message));
            }
            using (zip)
            {
                // Every name before anything is written
                foreach (var entry in zip.Entries)
                {
                    if (Path.GetFullPath(Path.Combine(unpacked, entry.FullName)).StartsWith(root, StringComparison.Ordinal)) continue;
                    throw new Failure(PurrFetchWords.Outside(url, entry.FullName));
                }
                foreach (var entry in zip.Entries)
                {
                    if (stop) throw new Stopped();
                    var to = Path.GetFullPath(Path.Combine(unpacked, entry.FullName));
                    if (entry.FullName.EndsWith("/", StringComparison.Ordinal) || entry.FullName.EndsWith("\\", StringComparison.Ordinal))
                    {
                        Folders(to);
                        continue;
                    }
                    Folders(Path.GetDirectoryName(to));
                    try
                    {
                        Kept(to, () => entry.ExtractToFile(to, true));
                    }
                    catch (InvalidDataException e)
                    {
                        throw new Failure(PurrFetchWords.Damaged(url, $"{entry.FullName}: {e.Message}"));
                    }
                    if (!unix) continue;
                    // A program stays one: the mode the archive has for it, and everything in bin whatever it has
                    var mode = (entry.ExternalAttributes >> 16) & 0x1FF;
                    var inBin = entry.FullName.StartsWith("bin/", StringComparison.Ordinal);
                    if ((mode & 0x49) != 0 || inBin) chmod(to, 0x1ED); // 0755
                }
            }
        }

        // The unpacked folder becomes the purr's, in one step: a folder of that name is whole. A virus scanner may hold a
        // file of this one for a moment.
        static void Place()
        {
            for (var tries = 1; ; tries++)
            {
                if (File.Exists(Command)) return;
                try
                {
                    // What is there without its purr is no folder this made whole: one made by hand and left half
                    if (Directory.Exists(folder)) Directory.Delete(folder, true);
                    Directory.Move(unpacked, folder);
                    return;
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
                {
                    if (tries >= PurrFetchWords.Renames) throw new Failure(PurrFetchWords.NoRename(unpacked, folder));
                    Thread.Sleep(PurrFetchWords.RenameWaitMs);
                }
            }
        }
    }
}
