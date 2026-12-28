// The match's ticks a second: one rate for a project, given to the game as it starts and never changed during a match.
// Where a PurrNet NetworkManager is, it is the manager's unless the runner overrides it;
// elsewhere the runner's own.

using System.Collections.Generic;
using System.Globalization;
using UnityEngine;
#if PURR_PURRNET
using PurrNet;
#endif
#if UNITY_EDITOR
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine.SceneManagement;
#endif

namespace PurrNet.Cheetah.Unity
{
    public sealed unsafe partial class PurrRunner
    {
        internal const int DefaultTickRate = 60, MostTickRate = 1000;
        internal const string TickRateField = nameof(ownTickRate), OverrideTickRateField = nameof(overrideTickRate);

        [Tooltip("Ticks per second of the match. Applies when the game starts and can't change during a match. Joining a match runs at that match's rate. Consensus rooms take up to 120.")]
        [Range(1, 120)]
        [SerializeField] int ownTickRate = DefaultTickRate;

        [Tooltip("On: the match runs at this runner's Tick Rate, and PurrNet's RPCs and SyncVars stay at the NetworkManager's. Off: the match runs at the NetworkManager's Tick Rate.")]
        [SerializeField] bool overrideTickRate;

        internal bool overridesTickRate => overrideTickRate;

        int givenTickRate; // What the running game was last given, 0 before one runs

        /// <summary>
        /// Ticks per second of the matches this machine starts: the PurrNet NetworkManager's Tick Rate where there is one,
        /// else this runner's. Setting it overrides the NetworkManager's for the match, and leaves PurrNet's own as it is.
        /// Setting it during a match applies from the next match on, and joining a match runs at that match's rate.
        /// </summary>
        public int tickRate
        {
            get => givenTickRate > 0 ? givenTickRate : FoundTickRate();
            set
            {
                if (value < 1 || value > MostTickRate)
                {
                    Debug.LogError($"Purr: PurrRunner.tickRate takes 1 to {MostTickRate} ticks per second, not {value}.", this);
                    return;
                }
                ownTickRate = value;
                overrideTickRate = true;
                if (embed != System.IntPtr.Zero) GiveTickRate();
            }
        }

#if PURR_PURRNET
        static NetworkManager Manager()
        {
            var manager = NetworkManager.main != null ? NetworkManager.main : FindAnyObjectByType<NetworkManager>();
            return manager != null ? manager : null;
        }
#endif

        int FoundTickRate()
        {
#if PURR_PURRNET
            if (!overridesTickRate && Manager() is { } manager) return Clamped(manager.tickRate);
#endif
            return Clamped(ownTickRate);
        }

        static int Clamped(int rate) => Mathf.Clamp(rate, 1, MostTickRate);

        // To a game that starts (purr/embed.h, --tick-rate), and to one that runs, for its next match
        void TickRateWords(List<string> words)
        {
            givenTickRate = FoundTickRate();
            words.Add("--tick-rate");
            words.Add(givenTickRate.ToString(CultureInfo.InvariantCulture));
        }

        void GiveTickRate()
        {
            givenTickRate = FoundTickRate();
            library.TickRate(embed, (uint)givenTickRate);
        }

#if UNITY_EDITOR
        // The Tick Rate of a scene's NetworkManager, for the inspector: 0 where it has none
        internal static int ManagerTickRate(Scene scene)
        {
#if PURR_PURRNET
            if (!scene.IsValid() || !scene.isLoaded) return 0;
            foreach (var root in scene.GetRootGameObjects())
            {
                var manager = root.GetComponentInChildren<NetworkManager>(true);
                if (manager != null) return Clamped(manager.tickRate);
            }
#endif
            return 0;
        }

        // The NetworkManager of a scene, which starts the scene's matches, with what its start flags do in this editor
        internal static Component ManagerOf(Scene scene, out bool server, out bool client, out bool consensus)
        {
            server = client = consensus = false;
#if PURR_PURRNET
            if (!scene.IsValid() || !scene.isLoaded) return null;
            foreach (var root in scene.GetRootGameObjects())
            {
                var manager = root.GetComponentInChildren<NetworkManager>(true);
                if (manager == null) continue;
                server = manager.shouldAutoStartServer;
                client = manager.shouldAutoStartClient;
                consensus = PurrConsensusRegistration.Consensus(manager.transport);
                return manager;
            }
            if (Application.isPlaying) return NetworkManager.main; // In a scene of its own by now, as the runner is
#endif
            return null;
        }

        // The rate of the matches of the project's build, for its dedicated server: the first runner's of its scenes in
        // Build Settings' order that overrides the NetworkManager's, else the first NetworkManager's, else the first
        // runner's, and `others` whether another scene's matches have another rate. The scenes open now where the build
        // lists none.
        internal static int TickRateOfBuild(out bool others)
        {
            var managers = new List<int>();
            var runners = new List<int>();
            var overriding = new List<int>();
            void Take(Scene scene)
            {
                foreach (var root in scene.GetRootGameObjects())
                {
#if PURR_PURRNET
                    foreach (var manager in root.GetComponentsInChildren<NetworkManager>(true)) managers.Add(Clamped(manager.tickRate));
#endif
                    foreach (var runner in root.GetComponentsInChildren<PurrRunner>(true)) (runner.overridesTickRate ? overriding : runners).Add(Clamped(runner.ownTickRate));
                }
            }
            EachSceneOfBuild(Take);
            // A runner that doesn't override has the NetworkManager's rate. A NetworkManager every runner overrides gives none
            var rates = overriding;
            if (managers.Count == 0) rates.AddRange(runners);
            else if (runners.Count > 0 || overriding.Count == 0) rates.AddRange(managers);
            others = rates.Exists(rate => rate != rates[0]);
            return rates.Count > 0 ? rates[0] : DefaultTickRate;
        }

        static Scene OpenPreview(string path)
        {
#if UNITY_6000_0_OR_NEWER
            return EditorSceneManager.OpenPreviewScene(path);
#else
            // Unity 2022.3 has it, and not for others to call
            return (Scene)typeof(EditorSceneManager).GetMethod("OpenPreviewScene", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic,
                null, new[] { typeof(string) }, null).Invoke(null, new object[] { path });
#endif
        }

        // The scenes of Build Settings in their order, or those open now where it lists none
        static void EachSceneOfBuild(System.Action<Scene> take)
        {
            var listed = false;
            foreach (var one in EditorBuildSettings.scenes)
            {
                if (!one.enabled || !System.IO.File.Exists(one.path)) continue;
                listed = true;
                var open = SceneManager.GetSceneByPath(one.path);
                if (open.IsValid() && open.isLoaded)
                {
                    take(open);
                    continue;
                }
                var preview = OpenPreview(one.path);
                try { take(preview); }
                finally { EditorSceneManager.ClosePreviewScene(preview); }
            }
            for (var i = 0; !listed && i < SceneManager.sceneCount; i++)
            {
                var open = SceneManager.GetSceneAt(i);
                if (open.isLoaded) take(open);
            }
        }
#endif
    }
}
