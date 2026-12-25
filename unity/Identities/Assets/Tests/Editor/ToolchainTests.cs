// The package's own purr (PurrToolchain): a released package names an archive for this system, which is fetched
// once into a folder of the machine's, unpacked and found; a fetch that is cut short goes on from where it stopped;
// one that can't be made says why and what to do, and Play is refused with those words. The source is the server every
// engine's fetch is held to, on this machine.

using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class ToolchainTests
    {
        const string Version = "9.9.9";
        const string Name = "purr-test.zip";
        const string Asked = "/v" + Version + "/" + Name;

        static string Exe => Application.platform == RuntimePlatform.WindowsEditor ? "purr.exe" : "purr";

        // The server that every engine's fetch is held to (tools/fetch_conformance.mjs), which unity/tests/run.mjs starts, with
        // what a test puts there: what it was asked, in order, each with the range it was asked for
        sealed class Source
        {
            // What a path answers with: a file's bytes, or the path it sends to
            public sealed class Answers<T>
            {
                readonly Action<string, T> put;

                public Answers(Action<string, T> put)
                {
                    this.put = put;
                }

                public T this[string path]
                {
                    set => put(path, value);
                }
            }

            [Serializable]
            sealed class Stats
            {
                [Serializable]
                public sealed class Request
                {
                    public string url, range;
                    public long timestamp;
                }

                public Request[] requests;
            }

            public readonly Answers<byte[]> files;
            public readonly Answers<string> sends;
            public int cutFirstAt; // The first answer with a file put after this is set ends after this many of its bytes

            readonly string goodBytes, goodHash;

            public Source()
            {
                var said = (Environment.GetEnvironmentVariable("PURR_FETCH_FAULTS") ?? "").Split(' ');
                if (said.Length != 3) Assert.Ignore("unity/tests/run.mjs starts the server this asks");
                (Url, goodBytes, goodHash) = (said[0], said[1], said[2]);
                files = new Answers<byte[]>((path, bytes) => Put(path, bytes, cutFirstAt > 0 ? "&cut=" + cutFirstAt : ""));
                sends = new Answers<string>((path, to) => Put(path, new byte[0], "&to=" + Uri.EscapeDataString(to)));
                using (var client = new WebClient()) client.DownloadString(Url + "/__reset");
            }

            public string Url { get; }

            Stats.Request[] Requests
            {
                get
                {
                    using (var client = new WebClient()) return JsonUtility.FromJson<Stats>(client.DownloadString(Url + "/__stats")).requests;
                }
            }

            public string[] Asks => Requests.Select(request => request.range == "" ? request.url : request.url + " " + request.range).ToArray();

            // When each was asked, in milliseconds
            public long[] Times => Requests.Select(request => request.timestamp).ToArray();

            // The server's own archive, by its route for a case
            public void Fetch(string route)
            {
                Environment.SetEnvironmentVariable(PurrToolchain.SourceVariable, Url + "/" + route + "/v{version}/{name}");
                PurrToolchain.Configure("{\"archives\": [{\"host\": \"" + ThisHost + "\", \"name\": \"good.zip\", \"bytes\": " + goodBytes + ", \"sha256\": \"" + goodHash + "\"}]}", Version);
            }

            void Put(string path, byte[] bytes, string how)
            {
                using (var client = new WebClient()) client.UploadData(Url + "/__put?path=" + Uri.EscapeDataString(path) + how, "PUT", bytes);
            }
        }

        Source source;
        string work, kept;
        string sourceBefore, folderBefore, fallbackBefore;

        [SetUp]
        public void SetUp()
        {
            work = Path.Combine(PurrSettings.ProjectFolder, "Temp", "ToolchainTests", Guid.NewGuid().ToString("N").Substring(0, 8));
            kept = Path.Combine(work, "kept");
            Directory.CreateDirectory(work);
            sourceBefore = Environment.GetEnvironmentVariable(PurrToolchain.SourceVariable);
            folderBefore = Environment.GetEnvironmentVariable(PurrToolchain.FolderVariable);
            // Fetch tests unset PURR_COMMAND to exercise the package's own download.
            fallbackBefore = Environment.GetEnvironmentVariable(PurrSettings.FallbackCommandVariable);
            source = new Source();
            Environment.SetEnvironmentVariable(PurrSettings.FallbackCommandVariable, null);
            Environment.SetEnvironmentVariable(PurrToolchain.SourceVariable, source.Url);
            Environment.SetEnvironmentVariable(PurrToolchain.FolderVariable, kept);
            PurrToolchain.TimeoutMs = 3000;
            PurrToolchain.WaitMs = 10;
        }

        [TearDown]
        public void TearDown()
        {
            Environment.SetEnvironmentVariable(PurrToolchain.SourceVariable, sourceBefore);
            Environment.SetEnvironmentVariable(PurrToolchain.FolderVariable, folderBefore);
            Environment.SetEnvironmentVariable(PurrSettings.FallbackCommandVariable, fallbackBefore);
            PurrToolchain.TimeoutMs = PurrFetchWords.SilenceMs;
            PurrToolchain.WaitMs = PurrFetchWords.WaitsMs[0];
            PurrToolchain.Restore(); // The package's own, which ends a fetch of the test's
            try
            {
                Directory.Delete(work, true);
            }
            catch (IOException)
            {
                // Temp is Unity's to empty
            }
        }

        // A zip of the files named, each with its text; `filler` bytes that don't shrink make it long
        static byte[] Zip(int filler, params (string name, string text)[] entries)
        {
            using (var memory = new MemoryStream())
            {
                using (var zip = new ZipArchive(memory, ZipArchiveMode.Create, true))
                {
                    foreach (var (name, text) in entries)
                    {
                        using (var writer = new StreamWriter(zip.CreateEntry(name).Open())) writer.Write(text);
                    }
                    if (filler > 0)
                    {
                        var noise = new byte[filler];
                        new System.Random(7).NextBytes(noise);
                        using (var stream = zip.CreateEntry("lib/noise.bin", System.IO.Compression.CompressionLevel.NoCompression).Open()) stream.Write(noise, 0, noise.Length);
                    }
                }
                return memory.ToArray();
            }
        }

        static byte[] Purr(int filler = 0)
        {
            return Zip(filler, ("bin/" + Exe, "the purr"), ("include/purr/a.h", "#pragma once\n"), ("VERSION", Version + "\n"));
        }

        static string Sha256(byte[] bytes)
        {
            using (var sha = SHA256.Create()) return string.Concat(sha.ComputeHash(bytes).Select(b => b.ToString("x2")));
        }

        // The text of a package's Release~/purr.json that names `archive` for `host` (this system where null)
        static string Release(byte[] archive, string host = null, string sha256 = null)
        {
            host = host ?? ThisHost;
            return "{\"source\": \"http://127.0.0.1:1\", \"archives\": [{\"host\": \"" + host + "\", \"name\": \"" + Name + "\", \"bytes\": " + archive.Length +
                   ", \"sha256\": \"" + (sha256 ?? Sha256(archive)) + "\"}]}";
        }

        static string ThisHost
        {
            get
            {
                var cpu = System.Runtime.InteropServices.RuntimeInformation.ProcessArchitecture == System.Runtime.InteropServices.Architecture.Arm64 ? "arm64" : "x64";
                switch (Application.platform)
                {
                    case RuntimePlatform.WindowsEditor: return "windows-" + cpu;
                    case RuntimePlatform.OSXEditor: return "macos-" + cpu;
                    default: return "linux-" + cpu;
                }
            }
        }

        [Test]
        public void ThePackagesPurrIsFetchedOnceUnpackedAndFound()
        {
            var archive = Purr();
            // The source answers with where the file is for now, as one that hands out links that end does
            source.sends[Asked] = "/files/1";
            source.files["/files/1"] = archive;
            PurrToolchain.Configure(Release(archive), Version);
            Assert.AreEqual(Version, PurrToolchain.Version);
            Assert.IsNull(PurrToolchain.Find(out var where));
            StringAssert.Contains("isn't on this machine yet", where);

            Assert.IsTrue(PurrToolchain.Await(), PurrToolchain.Find(out where) ?? where);
            var purr = PurrToolchain.Find(out where);
            Assert.AreEqual(Path.Combine(PurrToolchain.Folder, "bin", Exe), purr);
            StringAssert.Contains("the package's own, purr " + Version, where);
            Assert.AreEqual("the purr", File.ReadAllText(purr));
            Assert.AreEqual("#pragma once\n", File.ReadAllText(Path.Combine(PurrToolchain.Folder, "include", "purr", "a.h")));
            StringAssert.StartsWith(Path.GetFullPath(kept), PurrToolchain.Folder);
            // Nothing is left beside it: the archive and the folder it was unpacked in are gone
            CollectionAssert.AreEqual(new[] { PurrToolchain.Folder }, Left);
            CollectionAssert.AreEqual(new[] { Asked, "/files/1" }, source.Asks);

            // The project's own choice aside, it is the purr the game is built with: before any on PATH
            var named = Environment.GetEnvironmentVariable(PurrSettings.CommandVariable);
            if (string.IsNullOrEmpty(PurrSettings.instance.command))
            {
                Environment.SetEnvironmentVariable(PurrSettings.CommandVariable, null);
                try
                {
                    Assert.IsTrue(PurrToolchain.Wanted);
                    Assert.AreEqual(purr, PurrSettings.Find(out where));
                    StringAssert.Contains("the package's own", where);
                }
                finally
                {
                    Environment.SetEnvironmentVariable(PurrSettings.CommandVariable, named);
                }
            }
            Assert.IsFalse(PurrToolchain.Wanted, "a run that names its purr builds with that one");

            // Another editor session, or another project on this version: it is here, and nothing is asked
            PurrToolchain.Configure(Release(archive), Version);
            Assert.IsTrue(PurrToolchain.Installed);
            Assert.IsTrue(PurrToolchain.Await());
            Assert.AreEqual(2, source.Asks.Length);
        }

        [Test]
        public void TheSourceMayPutTheVersionAndTheNameWhereItLikes()
        {
            var archive = Purr();
            source.files["/get/" + Name + "?of=" + Version] = archive;
            Environment.SetEnvironmentVariable(PurrToolchain.SourceVariable, source.Url + "/get/{name}?of={version}");
            PurrToolchain.Configure(Release(archive), Version);
            Assert.IsTrue(PurrToolchain.Await(), PurrToolchain.Find(out var where) ?? where);
            CollectionAssert.AreEqual(new[] { "/get/" + Name + "?of=" + Version }, source.Asks);
        }

        [Test]
        public void APurrTheProjectNamesIsHeldToAReleasedPackagesVersion()
        {
            var named = Environment.GetEnvironmentVariable(PurrSettings.CommandVariable);
            Assert.IsFalse(string.IsNullOrEmpty(named), "the test run names its purr in " + PurrSettings.CommandVariable);
            named = Path.GetFullPath(named);
            var archive = Purr();
            // Another release's package: its C# and that purr are of two releases
            PurrToolchain.Configure(Release(archive), Version);
            Assert.IsNull(PurrSettings.Find(out var where));
            StringAssert.StartsWith("The environment variable " + PurrSettings.CommandVariable + " names " + named + " (purr ", where);
            StringAssert.EndsWith(", but the package needs purr " + Version + ". Set a purr " + Version + " there, or clear it to use the package's own.", where);
            var has = where.Substring(where.IndexOf(" (purr ", StringComparison.Ordinal) + 7).Split(')')[0];
            // Its own release's, or a development build of the same numbers
            PurrToolchain.Configure(Release(archive), has.Split('-')[0]);
            Assert.AreEqual(named, PurrSettings.Find(out where));
            StringAssert.Contains(PurrSettings.CommandVariable, where);
            // A checkout's package names no purr, and is built with the checkout's whatever it says it is
            PurrToolchain.Restore();
            Assert.AreEqual(named, PurrSettings.Find(out where));
            // One that isn't there is said, and no other is taken in its place
            try
            {
                Environment.SetEnvironmentVariable(PurrSettings.CommandVariable, named + "-gone");
                Assert.IsNull(PurrSettings.Find(out where));
            }
            finally
            {
                Environment.SetEnvironmentVariable(PurrSettings.CommandVariable, named);
            }
            Assert.AreEqual($"The environment variable {PurrSettings.CommandVariable} names {named}-gone, which isn't there. "
                            + "Set the path of a purr's bin/purr there, or clear it to use the package's own.", where);
            CollectionAssert.IsEmpty(source.Asks);
        }

        [Test]
        public void AFetchThatIsCutShortGoesOnFromWhereItStopped()
        {
            var archive = Purr(300000);
            source.cutFirstAt = 100000;
            source.files[Asked] = archive;
            PurrToolchain.Configure(Release(archive), Version);
            Assert.IsTrue(PurrToolchain.Await(), PurrToolchain.Find(out var where) ?? where);
            CollectionAssert.AreEqual(new[] { Asked, Asked + " bytes=100000-" }, source.Asks);
            Assert.AreEqual("the purr", File.ReadAllText(PurrToolchain.Find(out _)));
            Assert.AreEqual(300000, new FileInfo(Path.Combine(PurrToolchain.Folder, "lib", "noise.bin")).Length);
        }

        [Test]
        public void AFetchThatAScriptReloadEndedGoesOnFromItsFile()
        {
            var archive = Purr(200000);
            source.files[Asked] = archive;
            PurrToolchain.Configure(Release(archive), Version);
            // What the fetch of an editor that loaded its scripts again, or closed, left
            Directory.CreateDirectory(kept);
            File.WriteAllBytes(PurrToolchain.PartFile, archive.Take(150000).ToArray());
            Assert.IsTrue(PurrToolchain.Await(), PurrToolchain.Find(out var where) ?? where);
            CollectionAssert.AreEqual(new[] { Asked + " bytes=150000-" }, source.Asks);
            Assert.AreEqual("the purr", File.ReadAllText(PurrToolchain.Find(out _)));
            FileAssert.DoesNotExist(PurrToolchain.PartFile);
        }

        [Test]
        public void WhileAnotherProgramFetchesItNothingIsAskedAndWhatItHadIsGoneOnFrom()
        {
            var archive = Purr(200000);
            source.files[Asked] = archive;
            PurrToolchain.Configure(Release(archive), Version);
            Directory.CreateDirectory(kept);
            // Another project's editor, or another engine's, that ends halfway
            var (part, half) = (PurrToolchain.PartFile, archive.Take(150000).ToArray());
            using (new Another(PurrToolchain.LockFile))
            {
                PurrToolchain.Begin();
                File.WriteAllBytes(part, half);
                System.Threading.Thread.Sleep(600);
                Assert.IsTrue(PurrToolchain.Fetching);
                CollectionAssert.IsEmpty(source.Asks);
                Assert.AreEqual(half.Length, new FileInfo(part).Length);
            }
            Assert.IsTrue(PurrToolchain.Await(), PurrToolchain.Find(out var where) ?? where);
            CollectionAssert.AreEqual(new[] { Asked + " bytes=150000-" }, source.Asks);
            CollectionAssert.AreEqual(new[] { PurrToolchain.Folder }, Left);
        }

        // Holds the lock as another program does (tools/fetch_conformance.mjs, holdLock)
        sealed class Another : IDisposable
        {
            readonly FileStream file;

            public Another(string path)
            {
                var windows = Application.platform == RuntimePlatform.WindowsEditor;
                file = new FileStream(path, FileMode.OpenOrCreate, FileAccess.Write, windows ? FileShare.None : FileShare.ReadWrite, 1,
                    windows ? FileOptions.DeleteOnClose : FileOptions.None);
                if (!windows) Assert.AreEqual(0, flock(file.SafeFileHandle, 6), "flock"); // LOCK_EX | LOCK_NB
            }

            public void Dispose() => file.Dispose();

            [System.Runtime.InteropServices.DllImport("libc", SetLastError = true)]
            static extern int flock(Microsoft.Win32.SafeHandles.SafeFileHandle file, int operation);
        }

        // What's in the folder for purrs, but for the lock's empty file, which stays except on Windows
        string[] Left => Directory.GetFileSystemEntries(kept).Where(name => Application.platform == RuntimePlatform.WindowsEditor
            || !name.EndsWith(".lock", StringComparison.Ordinal)).ToArray();

        [TestCase("hops8", 9, TestName = "EightRedirectsAreFollowed")]
        [TestCase("whole", 2, TestName = "TheWholeFileWhereAPartWasAskedForIsTakenFromItsStart")]
        [TestCase("wrongpart", 3, TestName = "AnotherPartThanTheOneAskedForIsAskedForAgain")]
        [TestCase("norange", 3, TestName = "ASourceThatCannotGoOnFromAByteIsAskedForTheWhole")]
        [TestCase("silent", 2, TestName = "ASourceThatGoesSilentIsAskedAgainFromThere")]
        public void AFaultySourceIsFetchedFrom(string route, int asks)
        {
            PurrToolchain.TimeoutMs = 500;
            source.Fetch(route);
            Assert.IsTrue(PurrToolchain.Await(), PurrToolchain.Find(out var where) ?? where);
            Assert.AreEqual(asks, source.Asks.Length);
            CollectionAssert.AreEqual(new[] { PurrToolchain.Folder }, Left);
        }

        [TestCase("hops9", 9, "redirects too many times", TestName = "ANinthRedirectIsNotFollowed")]
        [TestCase("longer", 1, "is longer than the expected", TestName = "AFileLongerThanTheOneNamedIsRefusedAndNoneOfItKept")]
        public void AFaultySourceIsRefused(string route, int asks, string said)
        {
            source.Fetch(route);
            Assert.IsFalse(PurrToolchain.Await());
            PurrToolchain.Find(out var where);
            StringAssert.Contains(said, where);
            Assert.AreEqual(asks, source.Asks.Length);
            CollectionAssert.IsEmpty(Left);
        }

        [Test]
        public void ABusySourceIsAskedSixTimesWaitingLonger()
        {
            PurrToolchain.WaitMs = 100; // For the 2 s of a real one: then 4, 8, 8 and 8
            source.Fetch("busy");
            Assert.IsFalse(PurrToolchain.Await());
            PurrToolchain.Find(out var where);
            StringAssert.Contains("answered with HTTP 503 (asked 6 times)", where);
            var asked = source.Times;
            Assert.AreEqual(6, asked.Length);
            var least = new[] { 100, 200, 400, 400, 400 };
            var waits = Enumerable.Range(0, 5).Select(i => asked[i + 1] - asked[i]).ToArray();
            for (var i = 0; i < 5; i++) Assert.GreaterOrEqual(waits[i], least[i] - 5, $"wait {i}");
            Assert.Less(Math.Min(waits[3], waits[4]), 800, "never 8 times the first"); // A busy machine lengthens a wait, and not all of them
        }

        [Test]
        public void ADiskWithNoRoomIsSaidAtOnce()
        {
            if (Application.platform != RuntimePlatform.WindowsEditor) Assert.Ignore("a lock on part of a file stops a write on Windows alone");
            var archive = Purr(300000);
            source.files[Asked] = archive;
            PurrToolchain.Configure(Release(archive), Version);
            Directory.CreateDirectory(kept);
            // Another holds the rest of the file: a write there fails as it does on a full disk
            File.WriteAllBytes(PurrToolchain.PartFile, new byte[0]);
            using (var full = new FileStream(PurrToolchain.PartFile, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
            {
                full.Lock(100000, 1 << 30);
                Assert.IsFalse(PurrToolchain.Await());
            }
            PurrToolchain.Find(out var where);
            StringAssert.Contains("can't write " + PurrToolchain.PartFile + ". Check that the disk has room and that you may write there", where);
            CollectionAssert.AreEqual(new[] { Asked }, source.Asks);
        }

        [Test]
        public void AFileThatCannotBeWrittenWhileUnpackingIsSaidAndNothingIsLeft()
        {
            var archive = Zip(0, ("bin/" + Exe, "the purr"), ("share/" + new string('a', 300), "no file system has a name so long"));
            source.files[Asked] = archive;
            PurrToolchain.Configure(Release(archive), Version);
            Assert.IsFalse(PurrToolchain.Await());
            PurrToolchain.Find(out var where);
            StringAssert.Contains("can't write ", where);
            StringAssert.Contains("Check that the disk has room", where);
            Assert.IsFalse(Directory.GetFileSystemEntries(kept).Any(left => left.EndsWith(".unpacking", StringComparison.Ordinal)));
        }

        [Test]
        public void AnArchiveThatIsNotTheOneNamedIsRefusedAndNothingIsUnpacked()
        {
            var archive = Purr();
            source.files[Asked] = archive;
            var other = Sha256(Encoding.ASCII.GetBytes("another file"));
            PurrToolchain.Configure(Release(archive, null, other), Version);
            Assert.IsFalse(PurrToolchain.Await());
            Assert.IsNull(PurrToolchain.Find(out var where));
            StringAssert.Contains("has the wrong SHA-256", where);
            StringAssert.Contains(Sha256(archive), where);
            StringAssert.Contains(other, where);
            StringAssert.Contains("Project Settings > PurrNet Cheetah", where);
            // It was fetched once more from its start, in case what was kept was of another file; then no more
            CollectionAssert.AreEqual(new[] { Asked, Asked }, source.Asks);
            DirectoryAssert.DoesNotExist(PurrToolchain.Folder);
            FileAssert.DoesNotExist(PurrToolchain.PartFile);
        }

        [Test]
        public void AnArchiveWithAFileOutsideItsFolderIsRefused()
        {
            var archive = Zip(0, ("bin/" + Exe, "the purr"), ("../outside.txt", "not here"));
            source.files[Asked] = archive;
            PurrToolchain.Configure(Release(archive), Version);
            Assert.IsFalse(PurrToolchain.Await());
            PurrToolchain.Find(out var where);
            StringAssert.Contains("has a file that would land outside its folder (../outside.txt)", where);
            FileAssert.DoesNotExist(Path.Combine(kept, "outside.txt"));
            DirectoryAssert.DoesNotExist(PurrToolchain.Folder);
        }

        [Test]
        public void AFileTheSourceHasNotIsSaidAtOnce()
        {
            var archive = Purr();
            PurrToolchain.Configure(Release(archive), Version);
            Assert.IsFalse(PurrToolchain.Await());
            PurrToolchain.Find(out var where);
            StringAssert.Contains(source.Url + Asked + " isn't there (404)", where);
            StringAssert.Contains("unpack it as the folder " + PurrToolchain.Folder, where);
            CollectionAssert.AreEqual(new[] { Asked }, source.Asks);
        }

        [Test]
        public void ASourceThatDoesNotAnswerIsAskedAgainAndThenSaid()
        {
            var archive = Purr();
            var nothing = new TcpListener(IPAddress.Loopback, 0); // A port of its own, where nothing listens any more
            nothing.Start();
            var url = "http://127.0.0.1:" + ((IPEndPoint)nothing.LocalEndpoint).Port;
            nothing.Stop();
            Environment.SetEnvironmentVariable(PurrToolchain.SourceVariable, url);
            PurrToolchain.Configure(Release(archive), Version);
            Assert.IsFalse(PurrToolchain.Await());
            PurrToolchain.Find(out var where);
            StringAssert.Contains("can't reach " + url + Asked, where);
            StringAssert.Contains("(asked 6 times)", where);
            StringAssert.Contains("Press Play or Build now to try again", where);
        }

        [Test]
        public void ASystemThePurrWasNotReleasedForIsToldSoAndNothingIsAsked()
        {
            PurrToolchain.Configure(Release(Purr(), "plan9-x64"), Version);
            Assert.IsNull(PurrToolchain.Find(out var where));
            StringAssert.Contains("has no release for this system (" + ThisHost + ")", where);
            StringAssert.Contains(PurrSettings.CommandVariable, where);
            Assert.IsFalse(PurrToolchain.Await());
            CollectionAssert.IsEmpty(source.Asks);
        }

        [Test]
        public void ACheckoutsPackageNamesNoPurrAndFetchesNothing()
        {
            PurrToolchain.Configure("{\"source\": \"http://127.0.0.1:1\", \"archives\": []}", Version);
            Assert.IsNull(PurrToolchain.Find(out var where));
            Assert.IsNull(where, "the purr is looked for elsewhere");
            Assert.IsNull(PurrToolchain.Version);
            Assert.IsFalse(PurrToolchain.Wanted);
            Assert.IsTrue(PurrToolchain.Wait());
            CollectionAssert.IsEmpty(source.Asks);
            // The repository's own package is one
            PurrToolchain.Restore();
            Assert.IsNull(PurrToolchain.Version);
        }

        [Test]
        public void TheEditorsBuildBeginsTheFetchAndWaitsForItWithNoError()
        {
            if (!string.IsNullOrEmpty(PurrSettings.instance.command)) Assert.Ignore("this machine's settings name a purr, which is used before the package's own");
            var archive = Purr();
            PurrToolchain.Configure(Release(archive), Version); // The source has no such file yet
            Assert.IsFalse(PurrToolchain.Coming(), "a run that names its purr waits for no other");
            CollectionAssert.IsEmpty(source.Asks);
            var named = Environment.GetEnvironmentVariable(PurrSettings.CommandVariable);
            Environment.SetEnvironmentVariable(PurrSettings.CommandVariable, null);
            try
            {
                // One that can't be fetched: the build that asks begins the fetch and waits, and once it has failed
                // waits no more, so the build says why (TheGameIsNotBuiltAndSaysWhyWhereThePurrCantBeFetched)
                Assert.IsFalse(PurrToolchain.Fetching, "the scripts have only just loaded: nothing is fetched yet");
                PurrToolchain.Coming(); // What the editor's build asks between frames (PurrBuild.Update)
                for (var waited = 0; waited < 5000 && (PurrToolchain.Fetching || source.Asks.Length == 0); waited += 10) Thread.Sleep(10);
                CollectionAssert.AreEqual(new[] { Asked }, source.Asks, "asking is what begins the fetch");
                Assert.IsFalse(PurrToolchain.Coming(), "a fetch that failed is the build's to say");
                PurrToolchain.Find(out var failed);
                StringAssert.Contains("isn't there (404)", failed);
                CollectionAssert.AreEqual(new[] { Asked }, source.Asks, "and it isn't begun again by the build");

                // One that can: begun by the same question, and here afterwards
                source.files[Asked] = archive;
                PurrToolchain.Configure(Release(archive), Version);
                Assert.IsNull(PurrToolchain.Find(out var where));
                StringAssert.Contains("The editor downloads it", where);
                Assert.IsTrue(PurrToolchain.Coming() || PurrToolchain.Installed, "it is on its way, or here already");
                Assert.IsTrue(PurrToolchain.Wait());
                Assert.IsFalse(PurrToolchain.Coming(), "it is here: the build goes on");
                FileAssert.Exists(PurrSettings.Find(out _));
            }
            finally
            {
                Environment.SetEnvironmentVariable(PurrSettings.CommandVariable, named);
            }
        }

        [Test]
        public void TheGameIsNotBuiltAndSaysWhyWhereThePurrCantBeFetched()
        {
            if (!string.IsNullOrEmpty(PurrSettings.instance.command)) Assert.Ignore("this machine's settings name a purr, which is used before the package's own");
            var archive = Purr();
            PurrToolchain.Configure(Release(archive), Version); // The source has no such file
            var named = Environment.GetEnvironmentVariable(PurrSettings.CommandVariable);
            Environment.SetEnvironmentVariable(PurrSettings.CommandVariable, null);
            LogAssert.ignoreFailingMessages = true; // The build's error, which is read below
            try
            {
                // What Play does before it starts (PurrBuild.ForPlay) is this wait and this build
                Assert.IsFalse(PurrBuild.Now(), "no purr, no build");
                Assert.IsTrue(PurrBuild.HasErrors, "which refuses Play");
                var said = string.Join("\n", PurrBuild.Messages.Select(m => m.text));
                StringAssert.Contains("purr " + Version + ", which builds the game, couldn't be downloaded", said);
                StringAssert.Contains("isn't there (404)", said);
                CollectionAssert.AreEqual(new[] { Asked }, source.Asks);
                // Asked again, it is fetched again: once the source has it, the same press finds it
                source.files[Asked] = archive;
                Assert.IsTrue(PurrToolchain.Wait());
                FileAssert.Exists(PurrSettings.Find(out _));
            }
            finally
            {
                Environment.SetEnvironmentVariable(PurrSettings.CommandVariable, named);
                PurrToolchain.Restore();
                PurrBuild.Now(); // The game as the run's purr builds it, for the tests after this one
                LogAssert.ignoreFailingMessages = false;
            }
        }
    }
}
