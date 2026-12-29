// What the editor is told of files that change outside Unity (PurrFolderWatch), and which of them a build is for.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Threading;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEngine;

namespace Identities.EditorTests
{
    public class FolderWatchTests
    {
        readonly List<string> told = new List<string>(); // "+" there, "-" gone. Threads tell on macOS and Linux
        static bool Windows => Application.platform == RuntimePlatform.WindowsEditor;
        string home, watched, outside;
        int failed;

        [SetUp]
        public void Make()
        {
            home = Path.Combine(Path.GetTempPath(), "purr-watch-" + Guid.NewGuid().ToString("N"));
            watched = Path.Combine(home, "watched") + "/";
            outside = Path.Combine(home, "outside");
            Directory.CreateDirectory(watched + "sub/deep");
            Directory.CreateDirectory(outside);
            File.WriteAllText(watched + "sub/old.purr", "1");
            File.WriteAllText(watched + "sub/deep/low.purr", "1");
            told.Clear();
            failed = 0;
        }

        [TearDown]
        public void Delete() => Directory.Delete(home, true);

        PurrFolderWatch Watch()
        {
            var watch = new PurrFolderWatch(watched, (name, path, gone) =>
            {
                var where = path.Replace('\\', '/') == (watched + name).Replace('\\', '/') ? "" : " at " + path;
                lock (told) told.Add((gone ? "-" : "+") + name.Replace('\\', '/') + where);
            }, () => Interlocked.Increment(ref failed));
            Assert.AreEqual(Windows, watch.Native, "Windows is asked: Unity's Mono would look at every file again and again there");
            return watch;
        }

        // Does `act`, and waits until each of `wanted` is told
        void Tells(PurrFolderWatch watch, Action act, params string[] wanted)
        {
            lock (told) told.Clear();
            act();
            var clock = Stopwatch.StartNew();
            while (true)
            {
                watch.Look();
                lock (told)
                {
                    if (Array.TrueForAll(wanted, told.Contains)) return;
                    if (clock.Elapsed.TotalSeconds > 20) Assert.Fail($"wanted {string.Join(" ", wanted)}, told {string.Join(" ", told)}");
                }
                Thread.Sleep(5);
            }
        }

        [Test]
        public void FilesAndWholeFoldersThatChangeAreTold()
        {
            using var watch = Watch();
            Tells(watch, () => File.WriteAllText(watched + "new.purr", "1"), "+new.purr");
            Tells(watch, () => File.WriteAllText(watched + "sub/old.purr", "22"), "+sub/old.purr");
            Tells(watch, () => File.Move(watched + "new.purr", watched + "sub/moved.purr"), "-new.purr", "+sub/moved.purr");
            Tells(watch, () => Directory.Move(watched + "sub", watched + "renamed"), "-sub/", "+renamed/old.purr", "+renamed/moved.purr", "+renamed/deep/low.purr");
            Tells(watch, () => Directory.Move(watched + "renamed", outside + "/kept"), "-renamed/");
            Tells(watch, () => Directory.Move(outside + "/kept", watched + "back"), "+back/old.purr", "+back/deep/low.purr");
            Tells(watch, () => File.WriteAllText(watched + "back/deep/low.purr", "22"), "+back/deep/low.purr");
            Tells(watch, () => File.Delete(watched + "back/old.purr"), "-back/old.purr");
            Assert.AreEqual(0, failed);
        }

        [Test]
        public void AFileWrittenAsItsFolderIsMadeIsTold()
        {
            using var watch = Watch();
            for (var i = 0; i < 20; i++)
            {
                var name = $"made{i}/in/file.purr";
                Tells(watch, () =>
                {
                    Directory.CreateDirectory(watched + $"made{i}/in");
                    File.WriteAllText(watched + name, "1");
                }, "+" + name);
            }
        }

        [Test]
        public void LinksAreNotFollowedAndHiddenFoldersNotTold()
        {
            // Each has a link to the other: followed, they go round
            var folders = new[] { "a", "b" };
            var links = new List<string>();
            foreach (var one in folders) Directory.CreateDirectory($"{outside}/pack/{one}");
            foreach (var one in folders)
            {
                File.WriteAllText($"{outside}/pack/{one}/file.purr", "1");
                foreach (var other in folders)
                {
                    if (one == other) continue;
                    Link($"{outside}/pack/{one}/to_{other}", $"{outside}/pack/{other}");
                    links.Add($"{watched}pack/{one}/to_{other}");
                }
            }
            Directory.CreateDirectory(outside + "/pack/.git/refs");
            File.WriteAllText(outside + "/pack/.git/refs/head", "1");
            using var watch = Watch();
            Tells(watch, () => Directory.Move(outside + "/pack", watched + "pack"), "+pack/a/file.purr", "+pack/b/file.purr");
            Tells(watch, () =>
            {
                Directory.Delete(watched + "pack/.git", true);
                File.WriteAllText(watched + "last.purr", "1");
            }, "+last.purr");
            lock (told) Assert.IsFalse(told.Exists(one => one.Contains("/to_") || one.Contains(".git") && one.EndsWith("/")), string.Join(" ", told));
            foreach (var link in links)
                if (Windows) Directory.Delete(link);
                else File.Delete(link);
        }

        static void Link(string at, string to)
        {
            var start = Windows ? new ProcessStartInfo("cmd", $"/c mklink /J \"{at.Replace('/', '\\')}\" \"{to.Replace('/', '\\')}\"") : new ProcessStartInfo("ln", $"-s \"{to}\" \"{at}\"");
            start.UseShellExecute = false;
            start.CreateNoWindow = start.RedirectStandardOutput = true;
            using var process = Process.Start(start);
            process.WaitForExit();
            Assert.AreEqual(0, process.ExitCode, at);
        }

        [Test]
        public void TheFolderItselfRenamedIsSaidToBeLost()
        {
            using var watch = Watch();
            Directory.Move(watched, home + "/other");
            Lost(watch);
        }

        [Test]
        public void MoreChangesThanWindowsKeepsAreSaidToBeLost()
        {
            if (!Windows) Assert.Ignore("only Windows keeps the changes until they're asked for");
            using var watch = Watch();
            for (var i = 0; i < 2000; i++) File.WriteAllText($"{watched}a_file_with_a_name_long_enough_to_fill_the_buffer_{i}.purr", "");
            Lost(watch);
        }

        void Lost(PurrFolderWatch watch)
        {
            var clock = Stopwatch.StartNew();
            while (failed == 0 && clock.Elapsed.TotalSeconds < 20)
            {
                watch.Look();
                Thread.Sleep(5);
            }
            Assert.AreEqual(1, failed);
        }

        [Test]
        public void AFolderThatIsGoneIsAPackagesWhereItMayHaveHadItsFiles()
        {
            var package = new PurrRead { file = "D:/Packs/Inventory", kinds = ".purr .c" };
            Assert.IsTrue(package.In("D:/Packs/Inventory/src/"));
            Assert.IsTrue(package.In("D:/packs/"));
            Assert.IsFalse(package.In("D:/Packs/InventoryOld/"));
            var list = new PurrRead { file = "D:/Game/purr.packages" };
            Assert.IsTrue(list.In("D:/Game/"));
            Assert.IsFalse(list.In("D:/Game/docs/"));
        }
    }
}
