// The PurrRunner's Inspector: what pressing Play does here, who runs the match (Hosting Mode), where it starts by itself
// (its start flags, as a NetworkManager's), what that mode still needs, and the rest under Advanced. And the menu that
// adds one.

using System;
using System.Linq;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Editor
{
    [CustomEditor(typeof(PurrRunner))]
    [CanEditMultipleObjects]
    sealed class PurrRunnerEditor : UnityEditor.Editor
    {
        const string AdvancedKey = "PurrNet.Cheetah.RunnerAdvanced";
        PurrHostingMode hosting; // ProjectDefault where the runners picked differ, or a NetworkManager says
        bool managed;            // One starts the match, `manager` where it's PurrNet's...
        Component manager;
        Component transport;     // ...or this carries it
        int managerRate;
        bool joinsRooms;         // Consensus rooms, whose matches one can join late
        PurrLateJoiners late;
        bool transportSays;
        string note;
        Color noteColor;
#if PURR_PURRNET
        string rateSays;
#endif
        PurrStatusGUI.Box status;
        double drawnAt;

        void OnEnable()
        {
            EditorApplication.update += Watch;
        }

        void OnDisable() => EditorApplication.update -= Watch;

        // The status changes by itself while the game plays: drawn again a few times a second
        void Watch()
        {
            if (!Application.isPlaying || EditorApplication.timeSinceStartup - drawnAt < 0.25) return;
            drawnAt = EditorApplication.timeSinceStartup;
            Repaint();
        }

        // A runner added by hand (this menu, or Add Component) starts as a NetworkManager does: the editor hosts, and
        // clones and built players join. One a script adds, and the one made for a scene with none, start nothing.
        [InitializeOnLoadMethod]
        static void Hook()
        {
            ObjectFactory.componentWasAdded -= Added;
            ObjectFactory.componentWasAdded += Added;
            EditorApplication.playModeStateChanged -= Stopped;
            EditorApplication.playModeStateChanged += Stopped;
        }

        static void Added(Component added)
        {
            if (!(added is PurrRunner runner) || Application.isPlaying) return;
            if (runner.startServerFlags != PurrStartFlags.None || runner.startClientFlags != PurrStartFlags.None) return;
            Defaults(runner);
            EditorUtility.SetDirty(runner);
        }

        // A NetworkManager's start flags
        static void Defaults(PurrRunner runner)
        {
            runner.startServerFlags = PurrRunner.DefaultServerFlags;
            runner.startClientFlags = PurrRunner.DefaultClientFlags;
        }

        [MenuItem("GameObject/PurrNet Cheetah/Runner", false, 10)]
        static void Add(MenuCommand command)
        {
            var existing = FindAnyObjectByType<PurrRunner>(FindObjectsInactive.Include);
            if (existing != null)
            {
                Selection.activeGameObject = existing.gameObject;
                EditorGUIUtility.PingObject(existing);
                return;
            }
            var made = new GameObject("Purr");
            var runner = made.AddComponent<PurrRunner>();
            Defaults(runner);
            GameObjectUtility.SetParentAndAlign(made, command.context as GameObject);
            Undo.RegisterCreatedObjectUndo(made, "Create Cheetah Runner");
            Selection.activeGameObject = made;
        }

        // The scene to add a runner to once Play stops, by its path: what's added while it plays is gone with it
        const string AddToKey = "PurrNet.Cheetah.AddRunnerTo";
        const string NoScene = "\n";
        string wanted;

        static void Stopped(PlayModeStateChange change)
        {
            if (change != PlayModeStateChange.EnteredEditMode) return;
            var path = SessionState.GetString(AddToKey, NoScene);
            SessionState.EraseString(AddToKey);
            if (path != NoScene) AddTo(path);
        }

        internal static void AddTo(string path)
        {
            for (var i = 0; i < SceneManager.sceneCount; i++)
            {
                var scene = SceneManager.GetSceneAt(i);
                if (scene.path != path || !scene.isLoaded) continue;
                var active = SceneManager.GetActiveScene();
                SceneManager.SetActiveScene(scene);
                Add(new MenuCommand(null));
                SceneManager.SetActiveScene(active);
                return;
            }
            Debug.LogWarning($"Cheetah: no runner was added, as the scene that needs one isn't open. Open {path} and choose GameObject > PurrNet Cheetah > Runner.");
        }

        // A runner made for a scene with none: its settings were read as it started and go as Play stops, so there is
        // the way to have one in their place
        void Made(string scene)
        {
            if (Event.current.type == EventType.Layout) wanted = SessionState.GetString(AddToKey, NoScene);
            EditorGUILayout.Space(4);
            EditorGUILayout.HelpBox("This scene has no runner, so Cheetah made one for this Play. It starts no match by itself. Add a runner to the scene to start one when you press Play.", MessageType.Info);
            if (wanted == scene)
            {
                EditorGUILayout.LabelField("A runner is added when you stop playing.");
                if (GUILayout.Button("Cancel")) SessionState.EraseString(AddToKey);
            }
            else if (GUILayout.Button(new GUIContent("Add Runner to Scene", "Adds one when you stop playing, with its start flags set"))) SessionState.SetString(AddToKey, scene);
        }

        // The match's rate: the NetworkManager's, shown greyed, until the runner overrides it. What it is and where it
        // comes from is always in view
        void TickRate()
        {
            var rate = serializedObject.FindProperty(PurrRunner.TickRateField);
            var label = new GUIContent("Tick Rate", rate.tooltip);
            using var playing = new EditorGUI.DisabledScope(Application.isPlaying);
#if PURR_PURRNET
            var over = serializedObject.FindProperty(PurrRunner.OverrideTickRateField);
            var overrides = over.boolValue || over.hasMultipleDifferentValues;
            if (managerRate > 0 && !overrides)
            {
                using (new EditorGUI.DisabledScope(true)) EditorGUILayout.IntField(label, managerRate);
            }
            else EditorGUILayout.PropertyField(rate, label);
            EditorGUILayout.PropertyField(over, new GUIContent("Override NetworkManager", over.tooltip));
            if (Event.current.type == EventType.Layout) rateSays = Says();
            if (rateSays != null) EditorGUILayout.LabelField(rateSays, EditorStyles.wordWrappedMiniLabel);

            string Says()
            {
                if (over.hasMultipleDifferentValues) return null;
                if (managerRate > 0) return over.boolValue ? $"The match runs at {rate.intValue}. PurrNet's RPCs and SyncVars run at the NetworkManager's {managerRate}." : "From the NetworkManager's Tick Rate.";
                return over.boolValue ? null : "This scene has no NetworkManager. If one is running when the match starts, its Tick Rate is used instead.";
            }
#else
            EditorGUILayout.PropertyField(rate, label);
#endif
        }

        // How long a silent player stays: the game's setting, shown greyed, until the runner overrides it. PurrNet's
        // transports have a timeout of their own, which a match on them goes by
        void Timeout()
        {
            var gameTimeout = PurrMatchSettings.Values.timeout;
            var seconds = serializedObject.FindProperty(PurrRunner.TimeoutField);
            var over = serializedObject.FindProperty(PurrRunner.OverrideTimeoutField);
            var label = new GUIContent("Timeout", seconds.tooltip);
            if (over.boolValue || over.hasMultipleDifferentValues) EditorGUILayout.PropertyField(seconds, label);
            else
            {
                using (new EditorGUI.DisabledScope(true)) EditorGUILayout.IntField(label, gameTimeout);
            }
            EditorGUI.BeginChangeCheck();
            EditorGUILayout.PropertyField(over, new GUIContent("Override Timeout", over.tooltip));
            if (EditorGUI.EndChangeCheck() && over.boolValue) seconds.intValue = gameTimeout;
            if (transportSays) EditorGUILayout.LabelField("On PurrNet, the transport's own timeout decides when a silent player is dropped. This one is used in Consensus rooms and with Session.Connect.", EditorStyles.wordWrappedMiniLabel);
        }

        // How this machine joins a Consensus match under way: the game's setting unless the runner has its own. No other
        // Hosting Mode has a match to check
        void LateJoiners()
        {
            var how = serializedObject.FindProperty(PurrRunner.LateJoinersField);
            EditorGUILayout.PropertyField(how, new GUIContent("Late Joiners", how.tooltip));
            if (how.hasMultipleDifferentValues) return;
            var limit = serializedObject.FindProperty(PurrRunner.LateJoinLimitField);
            if (Event.current.type == EventType.Layout) late = (PurrLateJoiners)how.intValue;
            if (late == PurrLateJoiners.Checked)
                using (new EditorGUI.IndentLevelScope()) EditorGUILayout.PropertyField(limit, new GUIContent("Late Join Limit", limit.tooltip));
            else if (late == PurrLateJoiners.ProjectDefault)
            {
                var game = PurrMatchSettings.Values;
                EditorGUILayout.LabelField(game.lateJoiners switch
                {
                    PurrMatchLateJoiners.AlwaysChecked => "The project's: Always Checked.",
                    PurrMatchLateJoiners.NeverChecked => "The project's: Never Checked.",
                    _ => $"The project's: Checked, for up to {game.lateJoinLimit} seconds.",
                }, EditorStyles.wordWrappedMiniLabel);
            }
        }

        public override void OnInspectorGUI()
        {
            serializedObject.Update();
            var address = serializedObject.FindProperty(nameof(PurrRunner.address));
            var port = serializedObject.FindProperty(nameof(PurrRunner.port));
            var mode = serializedObject.FindProperty(nameof(PurrRunner.hostingMode));
            var region = serializedObject.FindProperty(nameof(PurrRunner.region));
            var key = serializedObject.FindProperty(nameof(PurrRunner.projectKey));
            var relay = serializedObject.FindProperty(nameof(PurrRunner.relay));
            var server = serializedObject.FindProperty(nameof(PurrRunner.startServerFlags));
            var client = serializedObject.FindProperty(nameof(PurrRunner.startClientFlags));
            if (Application.isPlaying && targets.Length == 1 && target == PurrRunner.current) status.Draw((PurrRunner)target);

            // What shows by a value is decided as the layout is, and kept for the events after it: a field that came
            // or went inside the event that set a flag changed the layout there, and the change was lost.
            if (Event.current.type == EventType.Layout)
            {
                managed = targets.Any(t => PurrHostingGUI.OnNetwork((PurrRunner)t));
                manager = PurrRunner.ManagerOf(((PurrRunner)target).gameObject.scene, out var serves, out var joins, out var room);
                transport = managed ? null : targets.Select(t => PurrHostingGUI.Transport((PurrRunner)t)).FirstOrDefault(t => t != null);
                hosting = managed || mode.hasMultipleDifferentValues ? PurrHostingMode.ProjectDefault
                    : transport != null ? PurrHostingMode.PlayerHosted : PurrRunner.HostingOf((PurrHostingMode)mode.intValue);
                joinsRooms = managed ? room : hosting == PurrHostingMode.Consensus;
                managerRate = targets.Select(t => PurrRunner.ManagerTickRate(((PurrRunner)t).gameObject.scene)).FirstOrDefault(rate => rate > 0);
                transportSays = targets.Any(t => PurrHostingGUI.TransportSaysLost((PurrRunner)t));
                note = null;
                if (!Application.isPlaying && targets.Length == 1)
                {
                    if (!managed) note = PurrHostingGUI.Starts((PurrRunner)target, hosting, out noteColor);
                    else if (manager != null) note = PurrHostingGUI.Starts(room ? PurrHostingMode.Consensus : PurrHostingMode.PlayerHosted, serves, joins, "your game starts the NetworkManager", out noteColor);
                }
            }
            if (!managed && targets.Length == 1 && ((PurrRunner)target).madeFor is string madeFor)
            {
                Made(madeFor);
                return;
            }

            if (note != null) Note(note, noteColor);
            if (managed) Managed();
            else
            {
                Mode(mode);

                // Where the match starts by itself: as a NetworkManager's start flags
                Header("Auto Start Settings");
                Flags(server, client);
            }
            if (hosting == PurrHostingMode.DedicatedServer) Server(address, port, server, client);

            // Consensus rooms: the project's region, as a list, and its linked project with what it still needs.
            // Both are the project's own (Project Settings), shown here where a game is set up.
            if (hosting == PurrHostingMode.Consensus)
            {
                Header("Relay Settings");
                var project = PurrProjectSettings.instance;
                EditorGUI.BeginChangeCheck();
                var picked = PurrHostingGUI.Region(new GUIContent("Region", "PurrLay's region for new Consensus rooms, for the whole project. Fastest takes the one that answers first."), project.region);
                if (EditorGUI.EndChangeCheck())
                {
                    project.region = picked;
                    project.Save();
                }
                if (!key.hasMultipleDifferentValues) PurrHostingGUI.Needs(key.stringValue);
            }

            Header("Simulation Settings");
            TickRate();
            Timeout();
            if (joinsRooms) LateJoiners();

            // The rest, folded. The address and port a Player Hosted game's start flags use (this computer, 5000), arguments,
            // relay and a key of the runner's own are set from code.
            EditorGUILayout.Space(Gap);
            var open = EditorGUILayout.Foldout(SessionState.GetBool(AdvancedKey, false), "Advanced Settings", true, bold ??= new GUIStyle(EditorStyles.foldout) { fontStyle = FontStyle.Bold });
            SessionState.SetBool(AdvancedKey, open);
            if (open)
            {
                using (new EditorGUI.IndentLevelScope())
                {
                    if (!managed && transport == null)
                        using (new EditorGUI.DisabledScope(Application.isPlaying)) PurrHostingGUI.Override(mode);
                    DrawPropertiesExcluding(serializedObject, "m_Script", server.name, client.name, address.name, port.name, mode.name, region.name, key.name, relay.name, PurrRunner.TickRateField, PurrRunner.OverrideTickRateField, PurrRunner.TimeoutField, PurrRunner.OverrideTimeoutField, PurrRunner.LateJoinersField, PurrRunner.LateJoinLimitField, nameof(PurrRunner.arguments));
                }
            }
            serializedObject.ApplyModifiedProperties();
        }

        // The space Unity leaves over a [Header]
        const float Gap = 10;
        static GUIStyle rich, bold;

        // As a field's [Header], which is what parts a NetworkManager's Inspector
        static void Header(string text)
        {
            EditorGUILayout.Space(Gap);
            EditorGUILayout.LabelField(text, EditorStyles.boldLabel);
        }

        // What pressing Play does in this editor, as a NetworkManager's Inspector says it
        static void Note(string text, Color color)
        {
            EditorGUILayout.Space(4);
            var was = GUI.color;
            GUI.color = color;
            using (new EditorGUILayout.VerticalScope("box"))
            {
                GUI.color = was;
                EditorGUILayout.LabelField(text, rich ??= new GUIStyle(EditorStyles.label) { richText = true, wordWrap = true });
            }
        }

        // A NetworkManager starts the match, and its own Inspector says how
        void Managed()
        {
            EditorGUILayout.HelpBox(manager != null
                ? "The NetworkManager in this scene starts the match. Its start flags and transport say who hosts and who joins."
                : "The network on this GameObject starts the match, and says who hosts and who joins.", MessageType.Info);
            if (manager == null || !GUILayout.Button("Select NetworkManager")) return;
            Selection.activeGameObject = manager.gameObject;
            EditorGUIUtility.PingObject(manager);
        }

        // Who runs the match: the project's setting, or this runner's own where it overrides that
        void Mode(SerializedProperty own)
        {
            EditorGUILayout.Space(4);
            if (transport != null)
            {
                using (new EditorGUI.DisabledScope(true)) PurrHostingGUI.Mode(new GUIContent("Hosting Mode", own.tooltip), PurrHostingMode.PlayerHosted);
                EditorGUILayout.LabelField($"The {ObjectNames.NicifyVariableName(transport.GetType().Name)} on {transport.name} carries the match, so the player who opens it hosts.", EditorStyles.wordWrappedMiniLabel);
                return;
            }
            var project = PurrProjectSettings.instance;
            var overrides = own.hasMultipleDifferentValues || own.intValue != (int)PurrHostingMode.ProjectDefault;
            var label = new GUIContent("Hosting Mode", own.tooltip + (overrides ? "" : " This is the whole project's setting."));
            EditorGUI.showMixedValue = own.hasMultipleDifferentValues;
            PurrHostingMode picked;
            using (new EditorGUI.DisabledScope(Application.isPlaying)) picked = PurrHostingGUI.Mode(label, hosting);
            EditorGUI.showMixedValue = false;
            if (picked != hosting && overrides) own.intValue = (int)picked;
            else if (picked != hosting)
            {
                project.Hosting = picked;
                project.Save();
            }
            if (hosting != PurrHostingMode.ProjectDefault) EditorGUILayout.LabelField(PurrHostingGUI.Says(hosting), EditorStyles.wordWrappedMiniLabel);
            if (overrides) EditorGUILayout.LabelField("Set for this runner alone, under Advanced Settings.", EditorStyles.wordWrappedMiniLabel);
        }

        static readonly string[] places = { "Editor", "Clone", "Client Build", "Server Build" };
        static readonly string[] editors = { "Editor", "Clone" };

        void Flags(SerializedProperty server, SerializedProperty client)
        {
            if (hosting == PurrHostingMode.SinglePlayer || hosting == PurrHostingMode.Consensus)
            {
                // Nobody hosts, so there's one list: where either flag is, the match starts
                var had = server.intValue | client.intValue;
                EditorGUI.showMixedValue = server.hasMultipleDifferentValues || client.hasMultipleDifferentValues;
                EditorGUI.BeginChangeCheck();
                var now = EditorGUILayout.MaskField(new GUIContent("Auto Start", hosting == PurrHostingMode.SinglePlayer
                    ? "Where the match starts by itself as the game does. Anywhere else, it starts once your game calls Session.Start()."
                    : "Where the game opens or joins your test room by itself as it starts. Anywhere else, it waits until your game calls Session."), had, places);
                EditorGUI.showMixedValue = false;
                if (!EditorGUI.EndChangeCheck()) return;
                for (var one = 1; one < 1 << places.Length; one <<= 1)
                {
                    if ((now & one) == (had & one)) continue;
                    // On, as a runner's defaults have it, so that a game that turns to Player Hosted has a host. Off in both
                    var place = (PurrStartFlags)one;
                    var hosts = (now & one) != 0 && (place & PurrRunner.DefaultServerFlags) != 0;
                    var plays = (now & one) != 0 && (place & PurrRunner.DefaultClientFlags) != 0;
                    server.intValue = hosts ? server.intValue | one : server.intValue & ~one;
                    client.intValue = plays ? client.intValue | one : client.intValue & ~one;
                }
                return;
            }
            if (hosting == PurrHostingMode.DedicatedServer)
            {
                // The deployed server is no build of Unity's: only an editor starts one
                const int here = (int)(PurrStartFlags.Editor | PurrStartFlags.Clone);
                var line = EditorGUILayout.GetControlRect();
                var label = EditorGUI.BeginProperty(line, new GUIContent("Start Server Flags", "Where pressing Play also runs the dedicated server, on this computer, so you can test with it. The server you deploy is a program of its own (Build Dedicated Server)."), server);
                EditorGUI.BeginChangeCheck();
                var now = EditorGUI.MaskField(line, label, server.intValue & here, editors);
                if (EditorGUI.EndChangeCheck()) server.intValue = (server.intValue & ~here) | (now & here);
                EditorGUI.EndProperty();
            }
            else EditorGUILayout.PropertyField(server, new GUIContent("Start Server Flags", server.tooltip));
            EditorGUILayout.PropertyField(client, new GUIContent("Start Client Flags", client.tooltip));
        }

        // Where the dedicated server is, and the way to make one
        void Server(SerializedProperty address, SerializedProperty port, SerializedProperty server, SerializedProperty client)
        {
            Header("Server Settings");
            EditorGUILayout.PropertyField(address, new GUIContent("Address", "The server's address. Your game joins it here by the start flags. 127.0.0.1 is this computer. From code, call Session.Connect(address, port)."));
            EditorGUILayout.PropertyField(port, new GUIContent("Port", "The server's port. The server started in the editor listens on it."));
            if (!PurrRunner.IsHere(address.stringValue) && PurrStartContext.Has((PurrStartFlags)server.intValue) && PurrStartContext.Has((PurrStartFlags)client.intValue))
                EditorGUILayout.HelpBox("Pressing Play runs a server on this computer, but the game joins the one at this address. Set Address to 127.0.0.1 to join the one it runs, or turn off Editor in Start Server Flags.", MessageType.Warning);
            if (GUILayout.Button(new GUIContent("Build Dedicated Server...", "The server you deploy: a program that runs without Unity"))) EditorApplication.ExecuteMenuItem(PurrServerBuild.MenuPath);
        }
    }

    // Shared by the runner's Inspector and Project Settings > PurrNet Cheetah
    static class PurrHostingGUI
    {
        const string Services = "Tools/PurrNet/PurrServices";

        static readonly PurrHostingMode[] modes = { PurrHostingMode.SinglePlayer, PurrHostingMode.Consensus, PurrHostingMode.PlayerHosted, PurrHostingMode.DedicatedServer };
        static readonly GUIContent[] modeNames = modes.Select(mode => new GUIContent(Name(mode))).ToArray();

        internal static string Name(PurrHostingMode mode) => mode switch
        {
            PurrHostingMode.SinglePlayer => "Single Player",
            PurrHostingMode.PlayerHosted => "Player Hosted",
            PurrHostingMode.DedicatedServer => "Dedicated Server",
            _ => "Consensus",
        };

        internal static string Says(PurrHostingMode mode) => mode switch
        {
            PurrHostingMode.SinglePlayer => "Only this machine plays. No network.",
            PurrHostingMode.PlayerHosted => "One player's game runs the match for the others.",
            PurrHostingMode.DedicatedServer => "Your server runs the match. Every player joins it.",
            _ => "No host. Players meet in a relay room, and anyone can leave.",
        };

        // Whether the mode's matches can be in a room on PurrLay
        internal static bool UsesRelay(PurrHostingMode mode) => mode == PurrHostingMode.Consensus || mode == PurrHostingMode.PlayerHosted;

        internal static PurrHostingMode Mode(GUIContent label, PurrHostingMode mode)
        {
            var at = EditorGUILayout.Popup(label, Array.IndexOf(modes, mode), modeNames);
            return at < 0 ? mode : modes[at];
        }

        // A runner's own mode in place of the project's
        internal static void Override(SerializedProperty mode)
        {
            var names = new GUIContent[modes.Length + 1];
            names[0] = new GUIContent($"None ({Name(PurrProjectSettings.instance.Hosting)}, the project's)");
            modeNames.CopyTo(names, 1);
            var line = EditorGUILayout.GetControlRect();
            var label = EditorGUI.BeginProperty(line, new GUIContent("Override Hosting Mode", "A Hosting Mode for this runner alone, instead of the project's."), mode);
            EditorGUI.showMixedValue = mode.hasMultipleDifferentValues;
            EditorGUI.BeginChangeCheck();
            var picked = EditorGUI.Popup(line, label, Array.IndexOf(modes, (PurrHostingMode)mode.intValue) + 1, names);
            if (EditorGUI.EndChangeCheck()) mode.intValue = picked == 0 ? (int)PurrHostingMode.ProjectDefault : (int)modes[picked - 1];
            EditorGUI.showMixedValue = false;
            EditorGUI.EndProperty();
        }

        // What pressing Play does in this editor with a runner's start flags
        internal static string Starts(PurrRunner runner, PurrHostingMode mode, out Color color) =>
            Starts(mode, PurrStartContext.Has(runner.startServerFlags), PurrStartContext.Has(runner.startClientFlags), "your game calls Session", out color);

        // ...in the words of a NetworkManager's Inspector, and its colors
        internal static string Starts(PurrHostingMode mode, bool server, bool client, string until, out Color color)
        {
            var one = mode == PurrHostingMode.SinglePlayer || mode == PurrHostingMode.Consensus;
            color = one ? server || client ? Color.green : Color.white : server && client ? Color.green : client ? Color.blue : server ? Color.red : Color.white;
            var does = !server && !client ? $"<b>NOT START</b> until {until}"
                : mode == PurrHostingMode.SinglePlayer ? "start in <b>SINGLE PLAYER</b>"
                : mode == PurrHostingMode.Consensus ? "start in <b>CONSENSUS</b>"
                : !server ? "start as a <b>CLIENT</b>"
                : mode == PurrHostingMode.DedicatedServer ? client ? "start the <b>SERVER</b> and join it" : "start the <b>SERVER</b>"
                : client ? "start as a <b>HOST</b>" : "start as a <b>SERVER</b>";
            return $"During play mode {(PurrStartContext.IsClone ? "this clone" : "this instance")} will {does}";
        }

        // PurrLay's regions, as its balancer lists them (what PurrNet's PurrTransport shows too): read once an editor
        // session, in the background. Until they're there, and where they can't be read, the list has what is set.
        const string RegionsKey = "PurrNet.Cheetah.Regions";
        const string RegionsFrom = "https://purrtransport.purrservers.com/servers";
        static bool regionsAsked;

        static string[] Regions()
        {
            var kept = SessionState.GetString(RegionsKey, "");
            if (kept.Length > 0) return kept.Split('|');
            if (!regionsAsked)
            {
                regionsAsked = true;
                System.Threading.Tasks.Task.Run(async () =>
                {
                    try
                    {
                        using var client = new System.Net.Http.HttpClient { Timeout = TimeSpan.FromSeconds(10) };
                        var text = await client.GetStringAsync(RegionsFrom);
                        var found = System.Text.RegularExpressions.Regex.Matches(text, @"""region""\s*:\s*""([A-Za-z0-9_-]+)""")
                            .Cast<System.Text.RegularExpressions.Match>().Select(m => m.Groups[1].Value).Distinct().OrderBy(r => r, StringComparer.Ordinal).ToArray();
                        if (found.Length == 0) return;
                        EditorApplication.delayCall += () =>
                        {
                            SessionState.SetString(RegionsKey, string.Join("|", found));
                            UnityEditorInternal.InternalEditorUtility.RepaintAllViews();
                        };
                    }
                    catch (Exception)
                    {
                        // No network, or a balancer that doesn't answer: the list stays as it is
                    }
                });
            }
            return Array.Empty<string>();
        }

        // The region as a list: the one that answers first, PurrLay's own, and what is set where it isn't among them
        internal static string Region(GUIContent label, string current)
        {
            current = (current ?? "").Trim();
            var values = new System.Collections.Generic.List<string> { "" };
            values.AddRange(Regions());
            if (!values.Contains(current)) values.Add(current);
            var names = values.Select(v => new GUIContent(v.Length == 0 ? "Fastest (automatic)" : char.ToUpperInvariant(v[0]) + v.Substring(1))).ToArray();
            return values[EditorGUILayout.Popup(label, values.IndexOf(current), names)];
        }

        // Whether another component, and not the runner, starts the matches of the scene `runner` is in: PurrNet's
        // NetworkManager
        internal static bool OnNetwork(PurrRunner runner)
        {
            if (Application.isPlaying && (runner.running || runner.waiting)) return runner.managed;
            if (Transport(runner) != null) return false;
            if (runner.GetComponents<MonoBehaviour>().Any(c => c is IPurrNetworkStart && c.enabled)) return true;
            return PurrConsensusBuild.HasNetwork(runner.gameObject.scene);
        }

        // The transport that carries the runner's matches with no NetworkManager, or a network of the game's own beside
        // it: null for Cheetah's own
        internal static Component Transport(PurrRunner runner)
        {
            if (Application.isPlaying && runner.running) return runner.managed ? null : runner.network as Component;
            var own = runner.GetComponents<MonoBehaviour>().FirstOrDefault(c => c is IPurrNetwork && c.enabled);
            if (own is IPurrNetworkStart) return null;
            return own != null ? own : PurrRunner.FindTransport?.Invoke(runner);
        }

        // Whether the network that carries the runner's matches says itself whom it lost: PurrNet's does
        internal static bool TransportSaysLost(PurrRunner runner) =>
            runner.GetComponents<MonoBehaviour>().Any(c => c is IPurrNetworkSaysLost && c.enabled) || PurrConsensusBuild.HasNetwork(runner.gameObject.scene);

        // The linked project, and what a Consensus room still needs, each with what to do about it. `own` is the runner's
        // key, "" for none. Without `consensus` nothing needs one: rooms are on the shared test relay until it's linked
        internal static void Needs(string own, bool consensus = true)
        {
            var key = PurrProjectKey.Resolve(own);
            if (key == null)
            {
                if (!consensus) EditorGUILayout.LabelField(new GUIContent("Project", "Rooms on PurrLay belong to a PurrNet project. Without one they're on the shared test relay, for testing."), new GUIContent("None (shared test relay)"));
                else EditorGUILayout.HelpBox("No PurrNet project is linked. Without one, rooms work in the editor and in a web build published to a temporary link. Any other build refuses Session.Open() and Session.Join() until you link one. It's free.", MessageType.Warning);
                using (new EditorGUILayout.HorizontalScope())
                {
                    using (new EditorGUI.DisabledScope(PurrAccount.Busy != null))
                    {
                        if (GUILayout.Button(new GUIContent(PurrAccount.Busy ?? PurrAccount.LinkLabel, "Makes a free project on purrnet.dev, named after this game, and links it"))) Do(() => PurrAccount.Link());
                        if (GUILayout.Button(new GUIContent("Use Existing...", "Link one of your projects on purrnet.dev. Signs in first if you aren't"), GUILayout.ExpandWidth(false))) Do(PurrAccount.List);
                    }
                    Cancel();
                }
                if (PurrAccount.Projects != null)
                {
                    var names = PurrAccount.Projects.Select(p => new GUIContent(p.role == "member" ? p.name + " (member)" : p.name)).ToArray();
                    var picked = EditorGUILayout.Popup(new GUIContent("Your projects", "The one this game's rooms belong to"), -1, names);
                    if (picked >= 0) Do(() => PurrAccount.Use(PurrAccount.Projects[picked]));
                }
            }
            else if (!key.StartsWith("pk_pub_", StringComparison.Ordinal))
            {
                EditorGUILayout.HelpBox("The project key isn't a public key, which starts with pk_pub_. Copy the public key from the project's page on purrnet.dev.", MessageType.Error);
            }
            else
            {
                var settings = PurrProjectSettings.instance;
                var linked = key == PurrProjectKey.Clean(settings.projectKey);
                using (new EditorGUILayout.HorizontalScope())
                {
                    EditorGUILayout.PrefixLabel(new GUIContent("Project", "Rooms on PurrLay belong to this PurrNet project. " + key));
                    GUILayout.Label(linked && !string.IsNullOrEmpty(settings.projectName) ? settings.projectName : key.Substring(0, Math.Min(key.Length, 15)) + "…", GUILayout.MinWidth(0));
                    if (linked)
                    {
                        if (GUILayout.Button(new GUIContent("Unlink", "Forget the project here. It stays on purrnet.dev."), GUILayout.ExpandWidth(false))) Do(PurrAccount.Unlink);
                    }
                    else if (HasServices && string.IsNullOrWhiteSpace(own) && GUILayout.Button(new GUIContent("...", "Open PurrServices"), GUILayout.ExpandWidth(false)))
                    {
                        EditorApplication.ExecuteMenuItem(Services);
                    }
                }
                if (consensus && !PurrAccount.SignedIn)
                {
                    EditorGUILayout.HelpBox("Sign in to PurrNet as a member of this project. A Consensus room takes only registered builds, and this editor registers them with your account.", MessageType.Warning);
                    using (new EditorGUILayout.HorizontalScope())
                    {
                        using (new EditorGUI.DisabledScope(PurrAccount.Busy != null))
                            if (GUILayout.Button(PurrAccount.Busy ?? "Sign In")) Do(() => PurrAccount.SignIn());
                        Cancel();
                    }
                }
            }
            if (PurrAccount.Problem != null) EditorGUILayout.HelpBox(PurrAccount.Problem, MessageType.Error);
            var refused = consensus ? PurrRunner.ConsensusRefused : null;
            if (refused != null) EditorGUILayout.HelpBox("The last game played here can't use Consensus. " + refused, MessageType.Warning);
        }

        // What a press does changes what's shown below it, which this event has no layout for
        static void Do(Action pressed)
        {
            pressed();
            GUIUtility.ExitGUI();
        }

        static void Cancel()
        {
            if (PurrAccount.WaitsForBrowser && GUILayout.Button("Cancel", GUILayout.ExpandWidth(false))) Do(PurrAccount.Cancel);
        }

        // This machine's sign-in, in Project Settings alone
        internal static void Account()
        {
            if (!PurrAccount.HasAccount) return;
            using (new EditorGUILayout.HorizontalScope())
            {
                EditorGUILayout.PrefixLabel(new GUIContent("PurrNet account", "Registers this game's builds for Consensus rooms. Kept for you on this machine, outside the project."));
                GUILayout.Label("Signed in", GUILayout.MinWidth(0));
                if (GUILayout.Button(new GUIContent("Sign Out", "Signs PurrNet's own windows out too"), GUILayout.ExpandWidth(false))) Do(PurrAccount.SignOut);
            }
        }

        static bool HasServices => Type.GetType("PurrNet.Services.Editor.PurrServicesSetupWindow, PurrServices.Editor") != null;
    }
}
