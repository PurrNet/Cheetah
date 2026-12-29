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
        readonly List<string> told = new List<string>(); // "+" there, "-" gone
        string home, watched, outside;
        int failed;

        [SetUp]
        public void Make()
        {
            if (Application.platform != RuntimePlatform.WindowsEditor) Assert.Ignore("only Windows is asked for the changes: elsewhere it is Unity's own FileSystemWatcher");
            home = Path.Combine(Path.GetTempPath(), "purr-watch-" + Guid.NewGuid().ToString("N"));
            watched = Path.Combine(home, "watched") + "/";
            outside = Path.Combine(home, "outside");
            Directory.CreateDirectory(watched + "sub");
            Directory.CreateDirectory(outside);
            File.WriteAllText(watched + "sub/old.purr", "1");
            told.Clear();
            failed = 0;
        }

        [TearDown]
        public void Delete()
        {
            if (home != null) Directory.Delete(home, true);
        }

        PurrFolderWatch Watch()
        {
            var watch = new PurrFolderWatch(watched, (name, path, gone) =>
            {
                Assert.AreEqual(Path.GetFullPath(watched + name), Path.GetFullPath(path));
                told.Add((gone ? "-" : "+") + name.Replace('\\', '/'));
            }, () => failed++);
            Assert.IsTrue(watch.Native, "Windows is asked, with no thread that looks at every file again and again");
            return watch;
        }

        // Does `act`, and waits until each of `wanted` is told
        void Tells(PurrFolderWatch watch, Action act, params string[] wanted)
        {
            told.Clear();
            act();
            var clock = Stopwatch.StartNew();
            while (!Array.TrueForAll(wanted, told.Contains))
            {
                watch.Look();
                if (clock.Elapsed.TotalSeconds > 20) Assert.Fail($"wanted {string.Join(" ", wanted)}, told {string.Join(" ", told)}");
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
            Tells(watch, () => Directory.Move(watched + "sub", watched + "renamed"), "-sub/", "+renamed/old.purr", "+renamed/moved.purr");
            Tells(watch, () => Directory.Move(watched + "renamed", outside + "/kept"), "-renamed/");
            Tells(watch, () => Directory.Move(outside + "/kept", watched + "back"), "+back/old.purr", "+back/moved.purr");
            Tells(watch, () => File.Delete(watched + "back/old.purr"), "-back/old.purr");
            Assert.AreEqual(0, failed);
        }

        [Test]
        public void MoreChangesThanWindowsKeepsAreSaidToBeLost()
        {
            using var watch = Watch();
            for (var i = 0; i < 2000; i++) File.WriteAllText($"{watched}a_file_with_a_name_long_enough_to_fill_the_buffer_{i}.purr", "");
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
