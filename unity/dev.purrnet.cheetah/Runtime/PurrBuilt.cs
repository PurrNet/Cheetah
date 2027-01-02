// Match the switch PurrPlayerBuild includes the panel asset by (IsDevelopment).
#pragma warning disable UAC0009
#if UNITY_EDITOR || DEVELOPMENT_BUILD || (UNITY_7000_0_OR_NEWER && DEBUG)
#define PURR_HAS_DEV_CONSOLE
#endif
#pragma warning restore UAC0009

using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // What a player's build knows of the project, which a player can't ask anything for: the Unity prefab each of the
    // game's prefabs is shown through (a player loads no asset by its GUID), the ScriptableObject asset each of the
    // game's data rows was baked from (which plain C# is handed for a row), and which GameObject shows each entity
    // of the project's prefabs and scenes (unity.json, which a web or a phone's player has no file of). Purr's build
    // processor puts one on a hidden object of the first scene of a player build (PurrPlayerBuild); nobody authors
    // one, and the editor's Play reads the project itself.
    //
    // It says what it holds as it wakes, before the runner's own OnEnable, and what it said stays for the player's
    // life: the match may unload the scene it came in, and a runner may be made at any time (one made for a scene
    // of simulated classes, one a game's own code makes).
    [DefaultExecutionOrder(-10001)]
    [AddComponentMenu("")]
    public sealed class PurrBuilt : MonoBehaviour
    {
        public List<PurrPrefabLink> prefabs = new List<PurrPrefabLink>();
        public List<PurrAssetLink> assets = new List<PurrAssetLink>();
        // A copy, asleep under this object, of each scene's object the match can have without its scene (PurrCarried.Key)
        public List<PurrPrefabLink> carried = new List<PurrPrefabLink>();
        // What each machine plays of the PurrAnimators' clips itself, by their controllers
        public List<PurrLookClips> looks = new List<PurrLookClips>();
        [HideInInspector] public string map = "";
        [HideInInspector] public string projectKey = "";
        [HideInInspector] public PurrHostingMode hostingMode;
        [HideInInspector] public string region = "";
        [HideInInspector] public string testRoom = ""; // The building computer's, used by a development build (PurrRunner.TestRoom)
        [SerializeField, HideInInspector] internal string authenticator = ""; // The class Project Settings names to check who joins (PurrAuthentication.Project)
        [SerializeField, HideInInspector] internal bool telemetry; // Whether it sends any, and what it says of the project (PurrTelemetry)
        [SerializeField, HideInInspector] internal string version = "", telemetryProject = "";
        [SerializeField, HideInInspector] internal Object consolePanel, consoleStyle;
        [SerializeField, HideInInspector] internal KeyCode consoleKey; // What opens the console, which a development build has

#if UNITY_EDITOR
        internal static UnityEngine.UIElements.PanelSettings ConsolePanel =>
            UnityEditor.AssetDatabase.LoadAssetAtPath<UnityEngine.UIElements.PanelSettings>(
                "Packages/dev.purrnet.cheetah/Runtime/CheetahConsole.asset");
        internal static UnityEngine.UIElements.StyleSheet ConsoleStyle =>
            UnityEditor.AssetDatabase.LoadAssetAtPath<UnityEngine.UIElements.StyleSheet>(
                "Packages/dev.purrnet.cheetah/Runtime/CheetahConsole.uss");
#elif PURR_HAS_DEV_CONSOLE
        internal static UnityEngine.UIElements.PanelSettings ConsolePanel;
        internal static UnityEngine.UIElements.StyleSheet ConsoleStyle;
#endif

        // What the running player's build said: null in the editor, and in a player built without the package's
        // build processor
        internal static List<PurrPrefabLink> Prefabs;
        internal static List<PurrAssetLink> Assets;
        internal static List<PurrLookClips> Looks;
        static PurrBuilt carrier; // The one whose copies are used, which stays as its scene goes
        internal static string Map;
        internal static string ProjectKey;
        internal static PurrHostingMode HostingMode;
        internal static string Region;
        internal static string TestRoom;
        internal static string Authenticator;
        internal static bool Telemetry;
        internal static string Version, TelemetryProject;
        internal static KeyCode ConsoleKey;
        static Dictionary<(string, long), Object> assetByKey; // Assets by GUID and ID, made as the first is asked for
        internal static System.Func<PurrUnityMap.Looks, PurrLookClips> MakeLooks; // The editor's, which makes them of the project

        void Awake()
        {
            Prefabs = prefabs;
            Assets = assets;
            Looks = looks;
            if (carried.Count > 0)
            {
                if (carrier != null) Destroy(carrier.gameObject); // The first scene is loaded again: its copies are these now
                carrier = this;
                DontDestroyOnLoad(gameObject);
            }
            assetByKey = null;
            Map = map;
            ProjectKey = projectKey;
            HostingMode = hostingMode;
            Region = region;
            TestRoom = testRoom;
            Authenticator = authenticator;
            Telemetry = telemetry;
            Version = version;
            TelemetryProject = telemetryProject;
            ConsoleKey = consoleKey;
#if PURR_HAS_DEV_CONSOLE && !UNITY_EDITOR
            ConsolePanel = consolePanel as UnityEngine.UIElements.PanelSettings;
            ConsoleStyle = consoleStyle as UnityEngine.UIElements.StyleSheet;
#endif
        }

        // The asset of `guid` and `file` (its ID in its file) a data row was baked from: among those the player's
        // build linked, or in the editor, the project's own. Null for one neither has.
        internal static Object AssetOf(string guid, long file)
        {
            if (Assets != null && assetByKey == null)
            {
                assetByKey = new Dictionary<(string, long), Object>();
                foreach (var link in Assets)
                {
                    if (link != null && link.guid != null) assetByKey[(link.guid, link.file)] = link.asset;
                }
            }
            if (assetByKey != null && assetByKey.TryGetValue((guid, file), out var linked)) return linked;
#if UNITY_EDITOR
            var path = UnityEditor.AssetDatabase.GUIDToAssetPath(guid);
            if (string.IsNullOrEmpty(path)) return null;
            foreach (var one in UnityEditor.AssetDatabase.LoadAllAssetsAtPath(path))
            {
                if (one != null && UnityEditor.AssetDatabase.TryGetGUIDAndLocalFileIdentifier(one, out _, out long id) && id == file) return one;
            }
#endif
            return null;
        }

        // The copy of a scene's object the player's build brought, by PurrCarried.Key, or null
        internal static GameObject CarriedOf(string key)
        {
            if (carrier == null) return null;
            foreach (var link in carrier.carried)
            {
                if (link.guid == key) return link.prefab;
            }
            return null;
        }

        // What each machine plays of the clips of the controller `looks` itself, or null
        internal static PurrLookClips LooksOf(PurrUnityMap.Looks looks)
        {
            if (MakeLooks != null) return MakeLooks(looks);
            if (Looks == null) return null;
            foreach (var one in Looks)
            {
                if (one.hash == looks.hash) return one;
            }
            return null;
        }

        // The prefab of `guid` among those the player's build linked, or null
        internal static GameObject PrefabOf(string guid)
        {
            if (Prefabs == null) return null;
            for (var i = 0; i < Prefabs.Count; i++)
            {
                if (Prefabs[i] != null && Prefabs[i].guid == guid) return Prefabs[i].prefab;
            }
            return null;
        }
    }

    // A ScriptableObject asset a player's build has for the data row baked from it (PurrBuilt)
    [System.Serializable]
    public sealed class PurrAssetLink
    {
        public string guid;
        public long file;
        public Object asset;
    }

    // What of a controller's clips each machine plays itself (PurrLooks): copies of them with that alone
    [System.Serializable]
    public sealed class PurrLookClips
    {
        public int hash; // The controller's, as the match has it (Animated.shownHash)
        public int sets; // How many parts a clip's copies are in, where the match tells each on its own: 0 where it tells its layers
        public bool[] additive = System.Array.Empty<bool>(); // Each layer it tells
        public bool always; // They change what shows without the object's renderers: a light, a script's field
        public string[] switches = System.Array.Empty<string>(); // The objects they turn on and off, or a renderer of
        public PurrLookClip[] clips = System.Array.Empty<PurrLookClip>();

        internal bool Whole() => System.Array.TrueForAll(clips, c => c.copy != null);
    }

    [System.Serializable]
    public struct PurrLookClip
    {
        public int hash; // The clip's (ShownClip.hash)
        public int set;
        public Object copy; // An AnimationClip, which a project may have no module for
    }
}
