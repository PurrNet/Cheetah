// The match's status while the game plays: a box at the top of the runner's Inspector, and the main toolbar's
// "S" and "C", as PurrNet's toolbar has for a NetworkManager. Both start, host, join and leave with a press, by what the
// Hosting Mode has.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using UnityEngine.UIElements;

namespace PurrNet.Cheetah.Editor
{
    static class PurrStatusGUI
    {
        // What a press can do now. Which of them there are, and their words, go by the Hosting Mode and by where this
        // machine is: nowhere, in a match, or running one with no player here
        internal enum Press { Start, CreateRoom, JoinRoom, Host, Join, StartServer, StopServer, Leave, LeaveRoom }

        internal static bool Hosting(PurrRunner runner) => runner.status.server == 1 && runner.status.open == 1;
        internal static bool Joined(PurrRunner runner) => runner.state == PurrSessionState.Connected && runner.status.server == 0;
        static bool Offline(PurrRunner runner) => runner.state == PurrSessionState.Offline && runner.status.consensus != 1;

        // This editor's dedicated server runs (PurrLocalServer), whether or not the game is in its match
        static bool Serves(PurrRunner runner) => runner.hosting == PurrHostingMode.DedicatedServer && PurrRunner.LocalServer != null && PurrRunner.LocalServer.running;

        internal static void Presses(PurrRunner runner, List<Press> into)
        {
            into.Clear();
            // Pressed here, a match PurrNet carries would be opened beside its NetworkManager, whose own buttons do it
            if (runner == null || !runner.running || runner.managed) return;
            var mode = runner.hosting;
            if (Serves(runner)) into.Add(Press.StopServer);
            if (Offline(runner))
            {
                if (mode == PurrHostingMode.SinglePlayer) into.Add(Press.Start);
                else if (mode == PurrHostingMode.Consensus) into.AddRange(new[] { Press.CreateRoom, Press.JoinRoom });
                else if (mode == PurrHostingMode.PlayerHosted) into.AddRange(new[] { Press.Host, Press.Join });
                else
                {
                    if (!Serves(runner)) into.Add(Press.StartServer);
                    into.Add(Press.Join);
                }
                return;
            }
            if (runner.unplayed)
            {
                into.Add(Press.StopServer);
                if (runner.status.open == 1) into.Add(Press.Join);
                return;
            }
            // One the game's code started for itself, which others can be let into
            if (runner.state == PurrSessionState.Connected && runner.status.server == 1 && runner.status.open == 0)
            {
                if (mode == PurrHostingMode.PlayerHosted) into.Add(Press.Host);
                if (mode == PurrHostingMode.Consensus) into.Add(Press.CreateRoom);
            }
            into.Add(mode == PurrHostingMode.Consensus && (runner.status.consensus != 0) ? Press.LeaveRoom : Press.Leave);
        }

        internal static string Name(Press press) => press switch
        {
            Press.CreateRoom => "Create Room",
            Press.JoinRoom => "Join Room",
            Press.StartServer => "Start Server",
            Press.StopServer => "Stop Server",
            Press.LeaveRoom => "Leave Room",
            _ => press.ToString(),
        };

        internal static string Says(PurrRunner runner, Press press) => press switch
        {
            Press.Start => "Start the match, as Session.Start() does",
            Press.CreateRoom => "Open a room others can join, as Session.Open() does",
            Press.Host => "Run the match on this machine for others to join, as Session.Open() does",
            Press.StartServer => "Run the dedicated server on this computer",
            Press.StopServer => "Stop the server. The match ends for everyone",
            Press.JoinRoom => runner.HasTestRoom ? "Join your test room. For a teammate's, enter its Join Code" : "Enter a Join Code to join a room",
            Press.Join => runner.unplayed ? "Play in the match this machine runs"
                : runner.HasTestRoom && runner.JoinsTestRoom ? "Join your test room. For a teammate's, enter its Join Code"
                : runner.network != null ? "Join the match at the transport's address"
                : $"Join the match at {runner.ServerAddress}:{runner.port}",
            _ => "Leave the match",
        };

        // Whether Join has a match to look for with no code: the test room of the start flags, or the runner's address
        internal static bool NeedsCode(PurrRunner runner, Press press) =>
            press == Press.JoinRoom ? !runner.HasTestRoom
            : press == Press.Join && runner.network != null && !runner.unplayed && string.IsNullOrWhiteSpace((runner.network as IPurrNetworkJoins)?.JoinsAt);

        // Whether a room's code, typed, says which match to join
        internal static bool TakesCode(PurrRunner runner, Press press) =>
            press == Press.JoinRoom || (press == Press.Join && !runner.unplayed && runner.hosting == PurrHostingMode.PlayerHosted);

        internal static void Do(PurrRunner runner, Press press, string code = null)
        {
            switch (press)
            {
            case Press.Start:
                runner.Ask(PurrRequest.Start, "Start", null, 0);
                break;
            case Press.CreateRoom: // On PurrLay: no port of this machine's
                runner.Ask(PurrRequest.Open, "Open", null, 0);
                break;
            case Press.Host:
                runner.Ask(PurrRequest.Open, "Open", null, runner.network != null ? 0u : runner.port);
                break;
            case Press.StartServer:
                runner.StartServer(false);
                break;
            case Press.StopServer:
                if (runner.state != PurrSessionState.Offline) runner.Ask(PurrRequest.Leave, "Leave", null, 0);
                PurrRunner.LocalServer?.Stop();
                break;
            case Press.JoinRoom:
            case Press.Join:
                Join(runner, code);
                break;
            default:
                runner.Ask(PurrRequest.Leave, "Leave", null, 0);
                break;
            }
        }

        static void Join(PurrRunner runner, string code)
        {
            if (runner.unplayed && runner.room.Length > 0) runner.Ask(PurrRequest.Join, "Join", runner.room, 0); // Its own match
            else if (runner.unplayed) runner.Ask(PurrRequest.Connect, "Connect", "127.0.0.1", runner.port);
            else if (!string.IsNullOrWhiteSpace(code)) runner.Ask(PurrRequest.Join, "Join", code.Trim(), 0);
            else if (runner.network is IPurrNetworkJoins joins) runner.Ask(PurrRequest.Join, "Join", joins.JoinsAt, 0);
            else if (runner.OpensTestRoom && runner.hosting == PurrHostingMode.Consensus) Do(runner, Press.CreateRoom); // Whoever comes first makes the room
            else if (runner.JoinsTestRoom) runner.Ask(PurrRequest.Join, "Join", PurrRunner.TestRoom, 0);
            else runner.Ask(PurrRequest.Connect, "Connect", runner.ServerAddress, runner.port);
        }

        // What the match is now, in a few words
        internal static string Describe(PurrRunner runner)
        {
            if (runner == null || !runner.running) return "Not running";
            if (Serves(runner) && Offline(runner)) return PurrRunner.LocalServer.listens ? "Server running, no player here" : "Starting the server...";
            return runner.Words(PurrWords.Session);
        }

        internal static string PlayerName(PurrRunner runner, uint place) => $"Player {place}" + (place == runner.LocalPlayer ? " (this machine)" : "");

        // The Inspector's box. What it shows is decided as the layout is, as the fields below it are
        internal struct Box
        {
            static readonly GUIContent JoinCode = new GUIContent("Join Code", "The code of the room this match is in. Another player joins it by pasting this here in their editor, or with Session.Join(code).");
            static readonly GUIContent Asked = new GUIContent("Join Code", "The code of the room to join, which a teammate copies from their runner. Empty: your own test room, where your editor, its clones and your builds meet.");
            static readonly GUIContent Room = new GUIContent("Room", "What others join this match by, on the transport that carries it.");
            static readonly GUIContent Server = new GUIContent("Server", "The dedicated server this game plays on.");

            string said, why, room, typed, server;
            bool code, asks;
            List<Press> presses;
            Details details;

            internal void Draw(PurrRunner runner)
            {
                details ??= new Details();
                presses ??= new List<Press>();
                if (Event.current.type == EventType.Layout)
                {
                    details.Look(runner);
                    said = Describe(runner);
                    room = runner.running ? runner.room : "";
                    code = runner.network == null; // PurrNet's own transports have a room name or an address there
                    var offline = runner.running && runner.state == PurrSessionState.Offline && runner.status.consensus != 1;
                    // Why it's in no match, or why the one it hosts has no room
                    why = runner.running && (offline || room.Length == 0 && Hosting(runner)) ? runner.message : "";
                    if (offline && why.Length == 0 && !runner.managed && !Serves(runner)) why = "Nothing has started one. Use a button here, or call Session from your game.";
                    Presses(runner, presses);
                    asks = string.IsNullOrEmpty(room) && presses.Exists(press => TakesCode(runner, press));
                    server = runner.hosting != PurrHostingMode.DedicatedServer || !runner.running ? null
                        : Serves(runner) ? $"This computer, port {runner.port}" : offline ? null : $"{runner.ServerAddress}:{runner.port}";
                }
                using (new EditorGUILayout.VerticalScope(EditorStyles.helpBox))
                {
                    EditorGUILayout.LabelField(said ?? "", EditorStyles.boldLabel);
                    if (!string.IsNullOrEmpty(why)) EditorGUILayout.LabelField(why, EditorStyles.wordWrappedMiniLabel);
                    if (server != null) EditorGUILayout.LabelField(Server, new GUIContent(server));
                    else if (!string.IsNullOrEmpty(room))
                    {
                        using (new EditorGUILayout.HorizontalScope())
                        {
                            EditorGUILayout.PrefixLabel(code ? JoinCode : Room);
                            EditorGUILayout.SelectableLabel(room, GUILayout.Height(EditorGUIUtility.singleLineHeight), GUILayout.MinWidth(0));
                            if (GUILayout.Button("Copy", GUILayout.ExpandWidth(false))) EditorGUIUtility.systemCopyBuffer = room;
                        }
                    }
                    if (presses.Count > 0) Buttons(runner);
                    details.Draw();
                }
            }

            void Buttons(PurrRunner runner)
            {
                if (asks) typed = EditorGUILayout.TextField(Asked, typed ?? "");
                using (new EditorGUILayout.HorizontalScope())
                {
                    foreach (var press in presses)
                    {
                        var with = asks && TakesCode(runner, press) ? typed : null;
                        using (new EditorGUI.DisabledScope(string.IsNullOrWhiteSpace(with) && NeedsCode(runner, press)))
                        {
                            if (!GUILayout.Button(new GUIContent(Name(press), Says(runner, press)))) continue;
                            Do(runner, press, with);
                            GUIUtility.ExitGUI(); // What there is to press changes with it
                        }
                    }
                }
            }
        }

        // The box's two foldouts: who is in the match with what each owns, and its numbers. Read a few times a second,
        // as the layout is, and only what is unfolded
        internal sealed class Details
        {
            const string PlayersKey = "PurrNet.Cheetah.RunnerPlayers", NumbersKey = "PurrNet.Cheetah.RunnerNumbers";
            const double Every = 0.25;
            const int MostObjects = 50; // Listed for one player

            internal sealed class Player
            {
                public uint place;
                public string name;
                public string purrNet; // Its id there, null for a match PurrNet doesn't carry
                public int owned;
                public readonly List<GameObject> objects = new List<GameObject>();
            }

            internal readonly List<Player> players = new List<Player>();
            internal readonly List<(GUIContent label, string value)> numbers = new List<(GUIContent, string)>();
            readonly HashSet<uint> open = new HashSet<uint>();
            readonly List<uint> places = new List<uint>();
            readonly List<(uint place, GameObject shown)> owned = new List<(uint, GameObject)>();
            double lookedAt;
            bool on;

            internal void Look(PurrRunner runner)
            {
                var now = Time.realtimeSinceStartupAsDouble;
                on = runner.running && runner.state == PurrSessionState.Connected;
                if (now - lookedAt < Every) return;
                lookedAt = now;
                if (!on) return;
                runner.PlayersPresent(places);
                if (SessionState.GetBool(PlayersKey, false)) ReadPlayers(runner);
                if (SessionState.GetBool(NumbersKey, false)) ReadNumbers(runner);
            }

            internal void ReadPlayers(PurrRunner runner)
            {
                players.Clear();
                if (!runner.PlayersPresent(places)) return;
                runner.OwnedNow(owned);
                foreach (var place in places)
                {
                    var player = new Player { place = place, name = PlayerName(runner, place), purrNet = runner.PurrNetIdOf(place) };
                    foreach (var one in owned)
                    {
                        if (one.place != place) continue;
                        player.owned++;
                        if (one.shown != null && player.objects.Count < MostObjects) player.objects.Add(one.shown);
                    }
                    players.Add(player);
                }
            }

            internal void ReadNumbers(PurrRunner runner)
            {
                numbers.Clear();
                var status = runner.status;
                var guest = status.server == 0;
                if (guest) Number("Ping", "Round trip to the host, or to the relay in a Consensus room.", $"{runner.ping} ms");
                if (guest || status.open == 1)
                {
                    Number("Upload", "Sent a second.", $"{status.sentRate / 1024f:F1} KB/s");
                    Number("Download", "Received a second.", $"{status.receivedRate / 1024f:F1} KB/s");
                }
                Number("Tick", "The match's latest tick on this machine.", status.predictedTick.ToString());
                if (guest)
                {
                    Number("Ticks Ahead", "Ticks this machine has run past the last confirmed one.", status.aheadTicks.ToString());
                    Number("Input Delay", "Ticks this machine's input waits before it is used.", status.delayTicks.ToString());
                    Number("Resimulated", "Ticks run again a second, after one went otherwise than guessed.", $"{status.againRate} ticks/s");
                    Number("Desyncs", "Times the world was sent again because it came out differently here. It should stay 0.", status.resyncs.ToString());
                }
                Number("Simulated Objects", "GameObjects that show an entity of the match.", runner.Views.Count.ToString());
            }

            void Number(string name, string tooltip, string value) => numbers.Add((new GUIContent(name, tooltip), value));

            internal void Draw()
            {
                if (!on) return;
                using var indent = new EditorGUI.IndentLevelScope();
                if (Foldout(PlayersKey, $"Players ({places.Count})"))
                {
                    using var inside = new EditorGUI.IndentLevelScope();
                    foreach (var player in players) Draw(player);
                }
                if (Foldout(NumbersKey, "Statistics"))
                {
                    using var inside = new EditorGUI.IndentLevelScope();
                    foreach (var (label, value) in numbers) EditorGUILayout.LabelField(label, new GUIContent(value));
                }
            }

            void Draw(Player player)
            {
                var was = open.Contains(player.place);
                var now = EditorGUILayout.Foldout(was, $"{player.name}: {player.owned} owned", true);
                if (was)
                {
                    using var inside = new EditorGUI.IndentLevelScope();
                    if (player.purrNet != null) EditorGUILayout.LabelField("PurrNet ID", player.purrNet);
                    foreach (var one in player.objects)
                    {
                        if (one != null) EditorGUILayout.ObjectField(one, typeof(GameObject), true); // A press finds it in the Hierarchy
                    }
                    if (player.owned > player.objects.Count) EditorGUILayout.LabelField($"and {player.owned - player.objects.Count} more");
                }
                if (now == was) return;
                if (now) open.Add(player.place);
                else open.Remove(player.place);
                GUIUtility.ExitGUI(); // What's shown below changes, which this event has no layout for
            }

            // Unfolding one reads what it shows at the next layout
            bool Foldout(string key, string name)
            {
                var was = SessionState.GetBool(key, false);
                var now = EditorGUILayout.Foldout(was, name, true);
                if (now == was) return was;
                SessionState.SetBool(key, now);
                lookedAt = 0;
                GUIUtility.ExitGUI();
                return was;
            }
        }
    }

    // Unity 7 has the Label, the Button and the Clickable in a module of their own (UIElementsControls): a project without
    // it has no toolbar of Cheetah's.
#if !UNITY_7000_0_OR_NEWER || PURR_UI_CONTROLS
#if !UNITY_6000_3_OR_NEWER
    [InitializeOnLoad]
#endif
    static class PurrToolbar
    {
        const string Path = "Multiplayer/PurrNet Cheetah";

#if UNITY_6000_3_OR_NEWER
        // The toolbar takes an element of one's own by a class that is public from 6000.7 on, and internal under
        // another name before it
        [UnityEditor.Toolbars.MainToolbarElement(Path, defaultDockPosition = UnityEditor.Toolbars.MainToolbarDockPosition.Right)]
        static UnityEditor.Toolbars.MainToolbarElement Create() => Element(Make);

        // Beside Unity's own Play controls
        [UnityEditor.Toolbars.MainToolbarElement(PurrPlayButton.Path, defaultDockPosition = UnityEditor.Toolbars.MainToolbarDockPosition.Middle, defaultDockIndex = 1)]
        static UnityEditor.Toolbars.MainToolbarElement CreatePlay() => Element(() => new PurrPlayButton());

        // Unity keeps an element a package brings hidden until its user finds it in the toolbar's menu. Each of these is
        // shown once in a project; hidden after that, it stays hidden.
        [InitializeOnLoadMethod]
        static void ShowOnce()
        {
            var settings = PurrSettings.instance;
            if (Application.isBatchMode || PurrSettings.OnlyReads || settings.playButtonShown && settings.statusShown) return;
            EditorApplication.update += Look;

            void Look()
            {
                foreach (var window in Resources.FindObjectsOfTypeAll<EditorWindow>())
                {
                    if (window.GetType().Name != "MainToolbarWindow") continue;
                    var shown = Display(window, PurrPlayButton.Path, ref settings.playButtonShown);
                    shown |= Display(window, Path, ref settings.statusShown);
                    if (shown) settings.Save();
                }
                if (settings.playButtonShown && settings.statusShown) EditorApplication.update -= Look;
            }

            static bool Display(EditorWindow window, string path, ref bool shown)
            {
                if (shown || !window.TryGetOverlay(path, out var overlay)) return false;
                return overlay.displayed = shown = true;
            }
        }

        static UnityEditor.Toolbars.MainToolbarElement Element(Func<VisualElement> make)
        {
            var assembly = typeof(UnityEditor.Toolbars.MainToolbarButton).Assembly;
            var type = assembly.GetType("UnityEditor.Toolbars.MainToolbarCustomElement") ?? assembly.GetType("UnityEditor.Toolbars.MainToolbarCustom");
            if (type == null) return null;
            const System.Reflection.BindingFlags any = System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic;
            return (UnityEditor.Toolbars.MainToolbarElement)Activator.CreateInstance(type, any, null, new object[] { make }, null);
        }
#else
        static ScriptableObject toolbar;

        // The toolbar is an object of the editor's, made again as the layout changes
        static PurrToolbar()
        {
            EditorApplication.update += () =>
            {
                if (toolbar != null) return;
                var type = typeof(UnityEditor.Editor).Assembly.GetType("UnityEditor.Toolbar");
                var found = type == null ? null : Resources.FindObjectsOfTypeAll(type);
                if (found == null || found.Length == 0) return;
                toolbar = (ScriptableObject)found[0];
                var root = type.GetField("m_Root", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Instance)?.GetValue(toolbar) as VisualElement;
                root?.Q("ToolbarZoneRightAlign")?.Add(Make());
                root?.Q("ToolbarZonePlayMode")?.Add(new PurrPlayButton());
            };
        }
#endif

        internal static VisualElement Make()
        {
            var row = new VisualElement { style = { flexDirection = FlexDirection.Row, alignItems = Align.Center, flexShrink = 0, marginLeft = 4, marginRight = 4 } };
            var icon = new Image { image = AssetDatabase.LoadAssetAtPath<Texture2D>("Packages/dev.purrnet.cheetah/Editor/Icons/PurrRunner.png"), style = { width = 16, height = 16, marginRight = 3 } };
            var label = new Label { style = { marginRight = 3 } };
            icon.RegisterCallback<ClickEvent>(_ => Select());
            label.RegisterCallback<ClickEvent>(_ => Select());
            var host = Button("S", true);
            var join = Button("C", false);
            row.Add(icon);
            row.Add(label);
            var update = new PurrUpdateButton();
            var news = new Label { style = { marginRight = 3 } };
            row.Add(update);
            row.Add(news);
            row.Add(host);
            row.Add(join);
            Look();
            row.schedule.Execute(Look).Every(250);
            return row;

            void Look()
            {
                Show(row, label, host, join);
                Show(update, news);
            }
        }

        static readonly List<PurrStatusGUI.Press> presses = new List<PurrStatusGUI.Press>();

        // What "S" (this machine's own match or server) or "C" (another's) does now, of what the runner's Inspector has
        // buttons for. A match this machine hosts is left by "S"
        static PurrStatusGUI.Press? Does(PurrRunner runner, bool own)
        {
            PurrStatusGUI.Presses(runner, presses);
            foreach (var press in presses)
            {
                var leaves = press == PurrStatusGUI.Press.Leave || press == PurrStatusGUI.Press.LeaveRoom;
                var its = leaves ? !PurrStatusGUI.Joined(runner) : press != PurrStatusGUI.Press.Join && press != PurrStatusGUI.Press.JoinRoom;
                if (its == own) return press;
            }
            return null;
        }

        static Button Button(string text, bool own)
        {
            return new Button(() =>
            {
                var runner = PurrRunner.current;
                if (runner != null && Does(runner, own) is { } press) PurrStatusGUI.Do(runner, press);
            })
            {
                text = text,
                style = { width = 20, marginLeft = 1, marginRight = 1, paddingLeft = 0, paddingRight = 0 },
            };
        }

        static void Select()
        {
            var runner = PurrRunner.current != null ? PurrRunner.current : UnityEngine.Object.FindAnyObjectByType<PurrRunner>(FindObjectsInactive.Include);
            if (runner == null) return;
            Selection.activeGameObject = runner.gameObject;
            EditorGUIUtility.PingObject(runner);
        }

        // Only while a newer release is out, and never in Play: a button where it can be installed from here, and words
        // where the package was put in the project by hand
        static void Show(PurrUpdateButton update, Label news)
        {
            var shown = PurrUpdate.Newer != null && !EditorApplication.isPlayingOrWillChangePlaymode;
            update.style.display = shown && PurrUpdate.Installs ? DisplayStyle.Flex : DisplayStyle.None;
            news.style.display = shown && !PurrUpdate.Installs ? DisplayStyle.Flex : DisplayStyle.None;
            if (!shown) return;
            news.text = $"({PurrUpdate.Newer} is out)";
            news.tooltip = $"You have {PurrUpdate.Current}, added by hand. Replace its folder with the new version, or install Cheetah from its git URL to update from here.";
            update.Look();
        }

        static void Show(VisualElement row, Label label, Button host, Button join)
        {
            var runner = Application.isPlaying ? PurrRunner.current : null;
            var on = runner != null && runner.running;
            // A match on PurrNet has its NetworkManager's buttons, in PurrNet's own toolbar
            var shown = !(on && runner.managed);
            host.style.display = join.style.display = shown ? DisplayStyle.Flex : DisplayStyle.None;
            var version = PurrToolchain.Version;
            label.text = on ? Short(runner) : "Cheetah" + (version == null ? "" : " " + version);
            row.tooltip = on ? PurrStatusGUI.Describe(runner) : "PurrNet Cheetah. Click to select the scene's runner.";
            Look(host, true, "Start or host a match while playing");
            Look(join, false, "Join a match while playing");

            void Look(Button button, bool own, string stopped)
            {
                var press = on ? Does(runner, own) : null;
                var needs = press.HasValue && PurrStatusGUI.NeedsCode(runner, press.Value);
                button.SetEnabled(press.HasValue && !needs);
                button.tooltip = !on ? stopped : !press.HasValue ? PurrStatusGUI.Describe(runner)
                    : needs ? "Enter a Join Code on the runner to join a room" : PurrStatusGUI.Says(runner, press.Value);
                var busy = on && (runner.state == PurrSessionState.Connecting || runner.status.consensus == 1);
                var leaves = press == PurrStatusGUI.Press.Leave || press == PurrStatusGUI.Press.LeaveRoom || press == PurrStatusGUI.Press.StopServer;
                Tint(button, leaves ? busy ? Color.yellow : Color.green : (Color?)null);
            }
        }

        static string Short(PurrRunner runner)
        {
            var status = runner.status;
            if (runner.state == PurrSessionState.Connecting) return "Connecting…";
            if (runner.state == PurrSessionState.Offline) return "No match";
            if (status.server == 0) return $"{status.pingMs} ms";
            return runner.unplayed ? "Server" : status.open == 1 ? "Hosting" : "Alone";
        }

        static void Tint(Button button, Color? color)
        {
            button.style.color = color.HasValue ? new StyleColor(color.Value) : new StyleColor(StyleKeyword.Null);
            button.style.unityFontStyleAndWeight = color.HasValue ? FontStyle.Bold : FontStyle.Normal;
        }
    }
#endif
}
