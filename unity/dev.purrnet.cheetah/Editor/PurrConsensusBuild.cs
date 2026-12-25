using System.IO;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Editor
{
    // How the matches of a player build meet: the scenes whose transport is hosted, and the projects of its own runners
    internal static class PurrConsensusBuild
    {
        // Unity may reuse a scene without calling OnProcessScene. Store
        // positive matches beside the platform's build, outside staging.
        // The dependency hash also changes when a nested prefab changes.
        static string Stamp(string folder, string scene) =>
            Path.Combine(folder, "hosted", Hash128.Compute(scene.Replace('\\', '/')).ToString());

        internal static void RecordScene(string folder, string scene, bool hosted)
        {
            if (string.IsNullOrEmpty(scene)) return;
            var file = Stamp(folder, scene);
            if (hosted)
            {
                var hash = AssetDatabase.GetAssetDependencyHash(scene);
                if (hash.isValid)
                {
                    Directory.CreateDirectory(Path.GetDirectoryName(file));
                    File.WriteAllText(file, hash.ToString());
                    return;
                }
            }
            if (File.Exists(file)) File.Delete(file);
        }

        internal static bool ReusedScene(string folder, string[] scenes)
        {
            if (scenes == null || !Directory.Exists(Path.Combine(folder, "hosted"))) return false;
            foreach (var scene in scenes)
            {
                var file = Stamp(folder, scene);
                if (!File.Exists(file)) continue;
                var hash = AssetDatabase.GetAssetDependencyHash(scene);
                if (hash.isValid && File.ReadAllText(file) == hash.ToString()) return true;
            }
            return false;
        }

        // Whether PurrNet, and not a runner, carries the matches of a scene
        internal static bool HasNetwork(Scene scene)
        {
#if PURR_PURRNET
            return PurrConsensusRegistration.Networked(scene);
#else
            return false;
#endif
        }

        // What each scene of a player build has that says how its matches meet, kept beside the platform's build as
        // RecordScene's are, since Unity may reuse a scene: "network", or a line for each PurrRunner, its mode and key
        internal static void RecordRunners(string folder, Scene scene)
        {
            if (string.IsNullOrEmpty(scene.path)) return;
            var hash = AssetDatabase.GetAssetDependencyHash(scene.path);
            var lines = new List<string> { hash.isValid ? hash.ToString() : "" };
            if (HasNetwork(scene)) lines.Add("network");
            foreach (var root in scene.GetRootGameObjects())
            {
                foreach (var runner in root.GetComponentsInChildren<PurrRunner>(true))
                {
                    var own = runner.GetComponents<MonoBehaviour>().Any(c => c is IPurrNetwork);
                    lines.Add(own ? "network" : $"{(int)runner.hostingMode} {PurrProjectKey.Clean(runner.projectKey)}");
                }
            }
            var file = Stamp(folder, scene.path) + ".runners";
            Directory.CreateDirectory(Path.GetDirectoryName(file));
            File.WriteAllLines(file, lines);
        }

        // The projects whose Consensus rooms this build's own runners may open; none where PurrNet carries its matches,
        // or where nothing is linked, which Session.Open() says in the editor's Play as in the player
        internal static HashSet<string> RunnerProjects(string folder, string[] scenes) => RunnerProjects(folder, scenes, out _);

        // ...and `unlinked`: whether a runner of the build opens Consensus rooms with no project to open them in
        internal static HashSet<string> RunnerProjects(string folder, string[] scenes, out bool unlinked)
        {
            var projects = new HashSet<string>();
            var without = false;
            var settings = PurrProjectSettings.instance;
            var runners = 0;
            void Add(int mode, string key)
            {
                runners++;
                var hosting = mode == (int)PurrHostingMode.ProjectDefault ? settings.Hosting : (PurrHostingMode)mode;
                key = PurrProjectKey.Clean(key) ?? PurrProjectKey.ResolveForBuild(settings.projectKey);
                if (hosting == PurrHostingMode.Consensus && key != null) projects.Add(key);
                if (hosting == PurrHostingMode.Consensus && key == null) without = true;
            }
            unlinked = false;
            foreach (var scene in scenes ?? EditorBuildSettings.scenes.Where(s => s.enabled).Select(s => s.path).ToArray())
            {
                var file = Stamp(folder, scene) + ".runners";
                if (!File.Exists(file)) continue;
                var lines = File.ReadAllLines(file);
                if (lines.Length < 2 || lines[0] != AssetDatabase.GetAssetDependencyHash(scene).ToString()) continue;
                foreach (var line in lines.Skip(1))
                {
                    if (line == "network") return new HashSet<string>();
                    var at = line.IndexOf(' ');
                    if (at > 0 && int.TryParse(line.Substring(0, at), out var mode)) Add(mode, line.Substring(at + 1));
                }
            }
            if (runners == 0) Add((int)PurrHostingMode.ProjectDefault, null); // One is made as it starts
            unlinked = without;
            return projects;
        }
    }
}
