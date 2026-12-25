using System.IO;
using UnityEditor;
using UnityEditor.Android;
using UnityEditor.Build;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Editor
{
    // An Android player's game, into the Gradle project Unity makes for it: the library purr built for each of the
    // player's CPUs (purr unity --android: the game with purr's host in it, and its pack), with the libraries the
    // game's own C links, among the app's native libraries, where the system finds it by its name; and the
    // permission a match needs to reach other machines. An assembly of its own, compiled only while Android is the
    // build target: Unity's Android editor code is there only with its Android module.
    public sealed class PurrAndroidBuild : IPostGenerateGradleAndroidProject
    {
        public int callbackOrder => 0;

        public void OnPostGenerateGradleAndroidProject(string path)
        {
            if (!PurrPlayerBuild.HasGame) return;
            var built = Path.Combine(PurrPlayerBuild.FolderOf(BuildTarget.Android), "android");
            var placed = 0;
            foreach (var (architecture, abi) in PurrPlayerBuild.AndroidCpus)
            {
                if ((PlayerSettings.Android.targetArchitectures & architecture) == 0) continue;
                var from = Path.Combine(built, abi);
                if (!File.Exists(Path.Combine(from, PurrLibrary.AndroidLibrary)))
                {
                    throw new BuildFailedException($"Purr: {PurrLibrary.AndroidLibrary} for {abi} is missing from {from}. Fix the purr errors in the Console and build again.");
                }
                var into = Path.Combine(path, "src", "main", "jniLibs", abi);
                Directory.CreateDirectory(into);
                foreach (var file in Directory.GetFiles(from, "*.so")) File.Copy(file, Path.Combine(into, Path.GetFileName(file)), true);
                placed++;
            }
            if (placed == 0)
            {
                throw new BuildFailedException("Purr: no supported CPU is selected. Turn ARM64 on in Player Settings > Other Settings > Target Architectures, with the IL2CPP scripting backend.");
            }
            Internet(Path.Combine(path, "src", "main", "AndroidManifest.xml"));
        }

        // A match reaches its server, its room's relay and the other players over the network, which an Android app
        // may only with this permission. Unity adds it where it sees C# that uses the network, and purr's is native.
        static void Internet(string manifest)
        {
            if (!File.Exists(manifest)) return;
            var text = File.ReadAllText(manifest);
            if (text.Contains("android.permission.INTERNET")) return;
            var at = text.IndexOf("<application", System.StringComparison.Ordinal);
            if (at < 0) return;
            File.WriteAllText(manifest, text.Insert(at, "<uses-permission android:name=\"android.permission.INTERNET\" />\n  "));
        }
    }
}
