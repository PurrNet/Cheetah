// The PurrRunner's Inspector: how the game starts (its start flags, as a NetworkManager's), how Session.Open() lets
// others join and under Consensus what a room still needs, and the rest under Advanced. And the menu that adds one.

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
        bool consensus;
        int managerRate, gameTimeout;
        bool transportSays;
        string starts;
#if PURR_PURRNET
        string rateSays;
#endif
        PurrStatusGUI.Box status;
        double drawnAt;

        void OnEnable()
        {
            gameTimeout = GameTimeout(); // Compiled code's, so the same until a reload makes this editor anew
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
        // clones and built players join. One a script adds, and the one made for a scene with none, start alone.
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
            EditorGUILayout.HelpBox("This scene has no runner, so Cheetah made one for this Play. Add one to the scene to host and join automatically.", MessageType.Info);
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

        // The game's `timeout` setting, as the project's code has it compiled. The attribute is the API's, an assembly
        // this one doesn't reference, and only an assembly that does reference it can have the setting
        static int GameTimeout()
        {
            foreach (var assembly in AppDomain.CurrentDomain.GetAssemblies())
            {
                if (assembly.IsDynamic || !assembly.GetReferencedAssemblies().Any(one => one.Name == "PurrNet.Cheetah.Api")) continue;
                foreach (var said in assembly.GetCustomAttributesData())
                {
                    if (said.AttributeType.FullName != "PurrNet.Cheetah.SettingsAttribute") continue;
                    foreach (var named in said.NamedArguments)
                    {
                        if (named.MemberName == "timeout" && named.TypedValue.Value is int seconds) return seconds;
                    }
                }
            }
            return PurrRunner.DefaultTimeout;
        }

        public override void OnInspectorGUI()
        {
            serializedObject.Update();
            var server = serializedObject.FindProperty(nameof(PurrRunner.startServerFlags));
            var client = serializedObject.FindProperty(nameof(PurrRunner.startClientFlags));
            var address = serializedObject.FindProperty(nameof(PurrRunner.address));
            var port = serializedObject.FindProperty(nameof(PurrRunner.port));
            var mode = serializedObject.FindProperty(nameof(PurrRunner.hostingMode));
            var region = serializedObject.FindProperty(nameof(PurrRunner.region));
            var key = serializedObject.FindProperty(nameof(PurrRunner.projectKey));
            var relay = serializedObject.FindProperty(nameof(PurrRunner.relay));
            if (Application.isPlaying && targets.Length == 1 && target == PurrRunner.current) status.Draw((PurrRunner)target);
            var onNetwork = targets.Any(t => PurrHostingGUI.OnNetwork((PurrRunner)t));
            if (!onNetwork && targets.Length == 1 && ((PurrRunner)target).madeFor is string madeFor)
            {
                Made(madeFor);
                return;
            }

            if (onNetwork)
            {
                EditorGUILayout.HelpBox("PurrNet's NetworkManager in this scene carries the match: its start flags and transport say who hosts and who joins. The start flags here aren't used.", MessageType.Info);
            }

            // What shows by a value is decided as the layout is, and kept for the events after it: a field that came
            // or went inside the event that set a flag changed the layout there, and the change was lost.
            if (Event.current.type == EventType.Layout)
            {
                consensus = !onNetwork && !mode.hasMultipleDifferentValues && PurrRunner.HostingOf((PurrHostingMode)mode.intValue) == PurrHostingMode.Consensus;
                managerRate = targets.Select(t => PurrRunner.ManagerTickRate(((PurrRunner)t).gameObject.scene)).FirstOrDefault(rate => rate > 0);
                transportSays = targets.Any(t => PurrHostingGUI.TransportSaysLost((PurrRunner)t));
                starts = onNetwork || Application.isPlaying || targets.Length > 1 ? null : Starts((PurrRunner)target);
            }

            if (starts != null) Starting(starts);

            // How the game starts: as a NetworkManager's start flags
            Header("Auto Start Settings");
            using (new EditorGUI.DisabledScope(onNetwork))
            {
                EditorGUILayout.PropertyField(server, new GUIContent("Start Server Flags", server.tooltip));
                EditorGUILayout.PropertyField(client, new GUIContent("Start Client Flags", client.tooltip));
            }

            Header("Simulation Settings");
            TickRate();
            Timeout();

            // Consensus rooms: the project's region, as a list, and its linked project with what it still needs.
            // Both are the project's own (Project Settings), shown here where a game is set up.
            if (consensus)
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

            // The rest, folded. The address and port the start flags use (this computer, 5000), hosting mode, arguments,
            // relay and a key of the runner's own are set from code.
            EditorGUILayout.Space(Gap);
            var open = EditorGUILayout.Foldout(SessionState.GetBool(AdvancedKey, false), "Advanced Settings", true, bold ??= new GUIStyle(EditorStyles.foldout) { fontStyle = FontStyle.Bold });
            SessionState.SetBool(AdvancedKey, open);
            if (open)
            {
                using (new EditorGUI.IndentLevelScope())
                {
                    DrawPropertiesExcluding(serializedObject, "m_Script", server.name, client.name, address.name, port.name, mode.name, region.name, key.name, relay.name, PurrRunner.TickRateField, PurrRunner.OverrideTickRateField, PurrRunner.TimeoutField, PurrRunner.OverrideTimeoutField, nameof(PurrRunner.arguments));
                }
            }
            serializedObject.ApplyModifiedProperties();
        }

        // What pressing Play does in this editor, as a NetworkManager's Inspector says it
        internal static string Starts(PurrRunner runner) =>
            runner.OpensTestRoom && PurrRunner.HostingOf(runner.hostingMode) == PurrHostingMode.Consensus ? "CONSENSUS" :
            PurrStartContext.Has(runner.startServerFlags) ? "HOST" : PurrStartContext.Has(runner.startClientFlags) ? "CLIENT" : "NONE";

        // The space Unity leaves over a [Header]
        const float Gap = 10;
        static GUIStyle rich, bold;

        // As a field's [Header], which is what parts a NetworkManager's Inspector
        static void Header(string text)
        {
            EditorGUILayout.Space(Gap);
            EditorGUILayout.LabelField(text, EditorStyles.boldLabel);
        }

        static void Starting(string starts)
        {
            EditorGUILayout.Space(4);
            var was = GUI.color;
            GUI.color = starts == "HOST" || starts == "CONSENSUS" ? Color.green : starts == "CLIENT" ? Color.blue : Color.white;
            using (new EditorGUILayout.VerticalScope("box"))
            {
                GUI.color = was;
                EditorGUILayout.LabelField(starts == "NONE" ? "During play mode this instance will start <b>ALONE</b>" : $"During play mode this instance will start as a <b>{starts}</b>",
                    rich ??= new GUIStyle(EditorStyles.label) { richText = true });
            }
        }
    }

    // Shared by the runner's Inspector and Project Settings > PurrNet Cheetah
    static class PurrHostingGUI
    {
        const string Services = "Tools/PurrNet/PurrServices";

        // The runner's Mode, its first choice saying what the project's is now
        internal static void Mode(SerializedProperty mode)
        {
            var names = new[] { new GUIContent($"Project Setting ({Name(PurrProjectSettings.instance.Hosting)})"), new GUIContent("Player Hosted"), new GUIContent("Consensus") };
            var line = EditorGUILayout.GetControlRect();
            var label = EditorGUI.BeginProperty(line, new GUIContent("Hosting Mode", mode.tooltip), mode);
            EditorGUI.showMixedValue = mode.hasMultipleDifferentValues;
            EditorGUI.BeginChangeCheck();
            var picked = EditorGUI.Popup(line, label, mode.intValue, names);
            if (EditorGUI.EndChangeCheck()) mode.intValue = picked;
            EditorGUI.showMixedValue = false;
            EditorGUI.EndProperty();
        }

        internal static string Name(PurrHostingMode mode) => mode == PurrHostingMode.Consensus ? "Consensus" : "Player Hosted";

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

        // Whether PurrNet, and not the runner, carries the matches of the scene `runner` is in
        internal static bool OnNetwork(PurrRunner runner)
        {
            if (runner.GetComponents<MonoBehaviour>().Any(c => c is IPurrNetwork && c.enabled)) return true;
            return PurrConsensusBuild.HasNetwork(runner.gameObject.scene);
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
                        if (PurrAccount.CanList && GUILayout.Button(new GUIContent("Use Existing...", "Link one of your projects on purrnet.dev"), GUILayout.ExpandWidth(false))) Do(PurrAccount.List);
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
            if (!PurrAccount.CanList) return;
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
