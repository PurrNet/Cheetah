using System.Diagnostics;
using System.IO;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using Debug = UnityEngine.Debug;

// Runs in a disposable project. Check the same build barrier the editor uses before Play.
public static class FirstBuild
{
    static readonly Stopwatch clock = new Stopwatch();

    static void BeginMeasurement()
    {
        clock.Restart();
        Debug.Log($"[measured] Build start (UTC ms) {System.DateTimeOffset.UtcNow.ToUnixTimeMilliseconds()}");
    }

    public static void Run()
    {
        if (PurrBuild.LibrarySource(".purr") || PurrBuild.LibrarySource(@"Assets\.purr")
            || PurrBuild.LibrarySource(".purr/rules.purr") || PurrBuild.LibrarySource("Lib/.purr/purr.packages")
            || !PurrBuild.LibrarySource("Game.purr") || !PurrBuild.LibrarySource("Lib/purr.packages")
            || PurrChanges.Matters(new[] { "Assets/.purr", "Assets/.purr/cache.purr" }, true)
            || !PurrChanges.Matters(new[] { "Assets/Game.purr" }, true))
        {
            Debug.LogError("Build cache events and game source changes must be distinguished.");
            EditorApplication.Exit(8);
            return;
        }
        // A missing .done and a native failure should leave enough evidence to diagnose it.
        var log = "Library/first-build-interrupted.log";
        const string warning = "{\"event\":\"message\",\"severity\":\"warning\",\"text\":\"w\",\"shown\":\"purr: warning: w\"}\n";
        var heard = new PurrOutput();
        File.WriteAllText(log, warning);
        var status = unchecked((int)0xC0000005);
        if (PurrBuild.ReadBuildResult(log, status, heard) != status || !File.Exists(log) || heard.messages.Count != 1
            || !heard.Text(false).Contains("0xC0000005") || !heard.Text(false).Contains(log))
        {
            Debug.LogError("Lost the interrupted build's status or log.");
            EditorApplication.Exit(5);
            return;
        }
        // An ordinary compiler refusal has a completion file and follows the normal cleanup path.
        heard = new PurrOutput();
        File.WriteAllText(log + ".done", "1\n");
        if (PurrBuild.ReadBuildResult(log, null, heard) != 1 || File.Exists(log) || File.Exists(log + ".done")
            || heard.Text(true) != "purr: warning: w")
        {
            Debug.LogError("Could not read the completed build's log.");
            EditorApplication.Exit(6);
            return;
        }
        var scene = EditorSceneManager.OpenScene("Assets/Track.unity");
        Debug.Log($"[measured] Unity opened {scene.rootCount} instances");
        if (File.Exists("simulated.txt"))
        {
            clock.Start();
            EditorApplication.update += Check;
        }
        else
        {
            BeginMeasurement();
            EditorApplication.update += Activated;
        }
    }

    static void Check()
    {
        if (EditorApplication.isUpdating || EditorApplication.isCompiling) return;
        if (!PurrBuild.Building && clock.ElapsedMilliseconds < 500) return;
        EditorApplication.update -= Check;
        var editing = PurrBuild.Building || PurrBuild.Builds != 0;
        clock.Restart();
        PurrBuild.ForPlay();
        Debug.Log($"[measured] Unity colliders alone, editing started build {editing}, before Play {clock.Elapsed.TotalMilliseconds:F2} ms, builds {PurrBuild.Builds}");
        if (editing || PurrBuild.Builds != 0 || PurrBuild.HasErrors || File.Exists("Library/Purr/unity.json") || PurrPlayerBuild.HasGame)
        {
            EditorApplication.Exit(2);
            return;
        }
        var first = new UnityEngine.GameObject("First unsaved Cheetah object");
        first.AddComponent<PurrEntity>();
        // A scripted change in batch mode doesn't always dirty the scene as the Inspector does.
        EditorSceneManager.MarkSceneDirty(first.scene);
        var detected = PurrUnsaved.HasSimulation();
        UnityEngine.Object.DestroyImmediate(first);
        // The package always supplies this simulated class. Placing it is what calls for a build.
        var spawner = new UnityEngine.GameObject("First unsaved built-in component");
        spawner.AddComponent(System.Type.GetType("PurrNet.Cheetah.PlayerSpawner, " + PurrCSharp.BuiltInComponents, true));
        var detectedSpawner = PurrUnsaved.HasSimulation();
        UnityEngine.Object.DestroyImmediate(spawner);
        PurrBuild.ForPlay();
        if (!detected || !detectedSpawner || PurrBuild.Builds != 0)
        {
            Debug.LogError($"Unsaved entity detected {detected}, spawner {detectedSpawner}, builds after removal {PurrBuild.Builds}");
            EditorApplication.Exit(4);
            return;
        }
        EditorSceneManager.OpenScene("Assets/Track.unity");
        var rock = AssetDatabase.GUIDToAssetPath(AssetDatabase.FindAssets("Rock t:Prefab")[0]); // In Assets, or a package's
        File.Copy("simulated.txt", rock, true);
        AssetDatabase.ImportAsset(rock, ImportAssetOptions.ForceSynchronousImport);
        BeginMeasurement();
        EditorApplication.update += Activated;
    }

    static void Activated()
    {
        if (!PurrBuild.Building && PurrBuild.Builds == 0) return;
        // Let the editor observe progress on a real cold build before waiting for Play.
        if (PurrBuild.Building)
        {
            bool reported = false;
            foreach (var item in Progress.EnumerateItems())
            {
                if (item.name != "PurrNet Cheetah" || string.IsNullOrEmpty(item.description)
                    || item.description.StartsWith("Building the game")) continue;
                Debug.Log($"[measured] Background build reported {item.description}");
                reported = true;
                break;
            }
            if (!reported) return;
        }
        EditorApplication.update -= Activated;
        PurrBuild.ForPlay();
        Debug.Log($"[measured] First Cheetah component to game built {clock.Elapsed.TotalMilliseconds:F2} ms");
        if (PurrBuild.HasErrors || PurrBuild.Builds != 1 || PurrBuild.Stale() || !PurrPlayerBuild.HasGame)
        {
            Debug.LogError($"Expected a single, current first build. Completed {PurrBuild.Builds}.");
            EditorApplication.Exit(3);
            return;
        }
        var host = Path.Combine(PurrLibrary.BuildFolder, PurrLibrary.LibraryName);
        File.Move(host, host + ".hold");
        bool missing;
        try { missing = PurrBuild.Stale(); }
        finally { File.Move(host + ".hold", host); }
        if (!missing || PurrBuild.Stale())
        {
            Debug.LogError("Removing and restoring the built library should change whether a build is owed.");
            EditorApplication.Exit(7);
            return;
        }
        EditorApplication.Exit(0);
    }
}
