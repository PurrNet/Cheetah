using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Unity
{
    // What becomes of this machine's session, for plain C# (purr_embed_session_next): Session's events, who is in the
    // match, how a call that is awaited went, and a menu that gives way to the level its match plays.
    public sealed unsafe partial class PurrRunner
    {
        // Session's events: the C# side sets them. The game's own handlers heard theirs in the frame
        internal static Action<PurrDisconnect, string> Disconnected;
        internal static Action Connected;
        internal static Action<string> RoomChanged;
        internal static Action<PlayerID> PlayerJoined, PlayerLeft;
        internal static Action<bool> HostChanged;

        // Session.players, and each one's number in the match
        internal static readonly List<PlayerID> SessionPlayers = new List<PlayerID>();
        readonly List<uint> playerPlaces = new List<uint>();

        // How an awaited call of Session's went: the message is why not, and the room what others join the match by
        internal delegate void SessionDone(bool ok, PurrDisconnect reason, string message, string room);

        readonly List<(uint request, SessionDone done)> awaited = new List<(uint, SessionDone)>();

        // Play is ending: nobody who awaits is told, as their code would go on in the editor
        internal static bool PlayEnds;

        PurrEmbedSessionEvent told; // The one in hand, kept while it waits for its players' ids
        bool toldKept;
        int toldWaited;

        // Tells each thing that became of the session since the last frame. A handler may end the runner
        void HearSession()
        {
            while (embed != IntPtr.Zero)
            {
                if (!toldKept)
                {
                    fixed (PurrEmbedSessionEvent* t = &told) toldKept = library.SessionNext(embed, t) != 0;
                    if (!toldKept)
                    {
                        // One left for another has no Disconnected: nobody is in it from there on
                        if (SessionPlayers.Count > 0 && library.PlayerAt(embed, 0) == 0) NoPlayers();
                        return;
                    }
                    toldWaited = 0;
                }
                if (!PlayersNamed() && toldWaited++ < 60) return;
                toldKept = false;
                var number = told.number;
                string text, room;
                fixed (PurrEmbedSessionEvent* t = &told)
                {
                    text = Marshal.PtrToStringUTF8((IntPtr)t->text) ?? "";
                    room = Marshal.PtrToStringUTF8((IntPtr)t->room) ?? "";
                }
                switch ((PurrEmbedSessionKind)told.kind)
                {
                case PurrEmbedSessionKind.Connected:
                    NoPlayers();
                    for (uint i = 0, place; (place = library.PlayerAt(embed, i)) != 0; i++)
                    {
                        playerPlaces.Add(place);
                        SessionPlayers.Add(PlayerOf(place));
                    }
                    CountMatch();
                    Connected?.Invoke();
                    break;
                case PurrEmbedSessionKind.Disconnected:
                    if (told.ok == 0) // Else an open was refused, and the match goes on with who is in it
                    {
                        NoPlayers();
                        matchCounted = false;
                    }
                    Disconnected?.Invoke((PurrDisconnect)number, text);
                    break;
                case PurrEmbedSessionKind.Room:
                    CountMatch();
                    RoomChanged?.Invoke(text);
                    break;
                case PurrEmbedSessionKind.Joined:
                    var came = PlayerOf(number);
                    playerPlaces.Add(number);
                    SessionPlayers.Add(came);
                    CountMatch();
                    PlayerJoined?.Invoke(came);
                    break;
                case PurrEmbedSessionKind.Left:
                    var at = playerPlaces.IndexOf(number);
                    if (at < 0) break;
                    var went = SessionPlayers[at]; // Its number is no player's in the match any more
                    playerPlaces.RemoveAt(at);
                    SessionPlayers.RemoveAt(at);
                    PlayerLeft?.Invoke(went);
                    break;
                case PurrEmbedSessionKind.Host:
                    HostChanged?.Invoke(number != 0);
                    break;
                case PurrEmbedSessionKind.Asked:
                    Over(told.request, told.ok != 0, (PurrDisconnect)number, text, room);
                    break;
                }
            }
        }

        bool matchCounted; // The match this machine is in was (PurrTelemetry)

        // Once a match, from when it has a room or others in it
        void CountMatch()
        {
            if (matchCounted) return;
            var transport = PurrTelemetry.TransportOf(networkNow, statusNow.consensus, statusNow.server != 0, SessionPlayers.Count, room);
            if (transport == null) return;
            matchCounted = true;
            PurrTelemetry.SendConnection(transport, SessionPlayers.Count);
        }

        void NoPlayers()
        {
            playerPlaces.Clear();
            SessionPlayers.Clear();
        }

        // Whether the players of the one in hand have the ids PurrNet gave them, which the match's world brings
        bool PlayersNamed()
        {
            if (!(networkNow is IPurrNetworkPlayers)) return true;
            if (schema == null || schema.TypeIndex("PurrEmbedPlayers") < 0) return true;
            if ((PurrEmbedSessionKind)told.kind == PurrEmbedSessionKind.Joined) return PlayerNumber(told.number, out _);
            if ((PurrEmbedSessionKind)told.kind != PurrEmbedSessionKind.Connected) return true;
            for (uint i = 0, place; (place = library.PlayerAt(embed, i)) != 0; i++)
            {
                if (!PlayerNumber(place, out _)) return false;
            }
            return true;
        }

        // The call that was given `request` is over
        void Over(uint request, bool ok, PurrDisconnect reason, string message, string room)
        {
            SessionDone done = null;
            for (var i = 0; i < awaited.Count; i++)
            {
                if (awaited[i].request != request) continue;
                done = awaited[i].done;
                awaited.RemoveAt(i); // First: what comes next may end this runner, which tells the others
                break;
            }
            if (request == menuAsk) MenuAsked(ok, reason);
            done?.Invoke(ok, reason, message, room);
        }

        const string Replaced = "Another call took its place.";

        // This runner's game is over: whoever still awaits a call of it is told. `its`: it was the one running
        void AwaitedEnd(bool its)
        {
            var open = new List<SessionDone>();
            foreach (var (_, done) in awaited) open.Add(done);
            foreach (var one in sessionAsked)
            {
                if (one.done != null) open.Add(one.done);
            }
            awaited.Clear();
            sessionAsked.Clear();
            toldKept = false;
            menuWaits = false;
            menuAsk = 0;
            menuScenes.Clear();
            if (its) NoPlayers();
            if (PlayEnds) return;
            foreach (var done in open) Ends(() => done(false, PurrDisconnect.Left, "This machine's game ended first.", ""));
        }

        // ---- A menu that gives way to the level (Session.JoinAsync(code, scene: "Race")) ----
        // The match is joined first, with the menu as it was, and none of the match's scenes is loaded till it's known how
        // that went. Then the level takes the menu's place, or the menu stays.

        readonly List<Scene> menuScenes = new List<Scene>(); // Loaded as it was asked: they go once the match's is there
        string menuLevel; // The scene asked for, by its path
        bool menuWaits;   // How the call went isn't known yet
        uint menuAsk;     // ...the call, by its request's number: 0 for none
        bool fromMenu;    // This runner was made for the call, where no level is: it goes with one that fails

        bool madeInMenu;  // ...and stays that, for what a level's own runner says (SaysLevelsRunner)
        static readonly HashSet<string> levelsRunnersSaid = new HashSet<string>();

        // The level this one's match loaded has a runner of its own with settings, which came too late to be this match's
        void SaysLevelsRunner(PurrRunner levels)
        {
            if (!madeInMenu || JsonUtility.ToJson(levels) == JsonUtility.ToJson(this)) return;
            var scene = levels.gameObject.scene.name;
            if (levelsRunnersSaid.Add(scene))
                Debug.LogWarning($"Purr: the PurrRunner in {scene} has settings this match didn't use, since the match was joined or opened from the menu, before {scene} loaded. Put that PurrRunner in the menu's scene instead.", levels);
        }

        // The runner of a call that says the level, in a menu: its game begins with that call
        static void MakeInMenu(Asked asked)
        {
            var made = new GameObject("Purr");
            made.SetActive(false); // What it begins with is said before it does
            var runner = made.AddComponent<PurrRunner>();
            runner.fromMenu = runner.madeInMenu = true;
            runner.startScenes = new List<string> { asked.scene };
            askedEarly.Add(asked);
            made.SetActive(true);
            if (runner.running) return;
            var waits = askedEarly.Count > 0; // Else it's been told (OnEnable)
            askedEarly.Clear();
            Destroy(made);
            if (waits) asked.done?.Invoke(false, PurrDisconnect.Failed, "The game didn't start. See the errors above in the Console.", "");
        }

        // Does what plain C# asked of the session, and keeps who awaits it
        void Take(Asked one)
        {
            var inMenu = one.scene != null;
            uint request = 0;
            var refused = "";
            if (inMenu)
            {
                MenuGives(one.scene);
                menuWaits = true;
                startScenes = new List<string> { one.scene }; // For a match this machine starts, here or by a pass
                if (one.kind == PurrRequest.Open)
                {
                    if (map != null && !HasSceneObjects(map, AssetOfScene(one.scene)))
                        refused = $"{System.IO.Path.GetFileNameWithoutExtension(one.scene)} has no simulated objects, so no match can start in it.";
                    else Requested(PurrRequest.Start, null, 0); // A match of its own, which the open below is of
                }
            }
            if (refused.Length == 0)
            {
                request = Requested(one.kind, one.text, one.number);
                if (request == 0) refused = Refused();
            }
            if (inMenu) menuAsk = request;
            if (request != 0)
            {
                if (one.done != null) awaited.Add((request, one.done));
                return;
            }
            if (inMenu) MenuAsked(false, PurrDisconnect.Failed);
            one.done?.Invoke(false, PurrDisconnect.Failed, refused, "");
        }

        // The scenes open now give way to the match's as its first is there (SettleMenu): to `level`, where one was named
        void MenuGives(string level)
        {
            menuScenes.Clear();
            for (var i = 0; i < SceneManager.sceneCount; i++)
            {
                var scene = SceneManager.GetSceneAt(i);
                if (scene.isLoaded) menuScenes.Add(scene);
            }
            menuLevel = level;
        }

        // A saved match was loaded. In a menu, its level takes the menu's place as one joined from there does
        void SavedLoaded()
        {
            restoringCheckpoint = true;
            if (!InMenu()) return;
            MenuGives(null); // (The saved match says which level)
            MenuAsked(true, default); // One asked for there meanwhile is over
        }

        // Whether no scene open is a match's: shown by the one running, or with simulated objects to be the next's
        bool InMenu()
        {
            if (map == null) return false;
            for (var i = 0; i < SceneManager.sceneCount; i++)
            {
                var scene = SceneManager.GetSceneAt(i);
                if (scene.isLoaded && (sceneOf.ContainsValue(scene) || HasSceneObjects(map, AssetOfScene(scene.path)))) return false;
            }
            return true;
        }

        void MenuAsked(bool ok, PurrDisconnect reason)
        {
            menuAsk = 0;
            menuWaits = false;
            if (ok)
            {
                fromMenu = false;
                return; // The level is loaded from here on (FollowScenes), and the menu goes then (SettleMenu)
            }
            menuScenes.Clear();
            PurrEmbedStatus now;
            library.Status(embed, &now);
            var offline = (PurrSessionState)now.state == PurrSessionState.Offline && now.startHeld == 0;
            if (reason == PurrDisconnect.Left && !offline) return; // Another call's match goes on
            if (fromMenu)
            {
                enabled = false; // Its game ends here, and the menu may ask again at once
                Destroy(gameObject);
            }
            else if (!offline) Requested(PurrRequest.Leave, null, 0); // One this machine started, whose room never came
        }

        // Once a scene of the match is loaded, the menu's go, and what the match put in them meanwhile is moved
        void SettleMenu()
        {
            if (menuWaits || restoringCheckpoint || scenesMatch < 0) return;
            var none = menuLevel == null; // A saved match with no scene: nothing takes the menu's place
            foreach (var root in sceneRoots.Keys) none &= root.local;
            if (none) menuScenes.Clear();
            Scene level = default;
            foreach (var pair in sceneOf)
            {
                if (pair.Key.local || !pair.Value.IsValid() || !pair.Value.isLoaded) continue;
                if (!level.IsValid() || pair.Value.path == menuLevel) level = pair.Value;
            }
            if (!level.IsValid()) return;
            SceneManager.SetActiveScene(level); // As LoadScene has it: its lighting, and where what wakes next is put
            foreach (var menu in menuScenes)
            {
                if (!menu.IsValid() || !menu.isLoaded || sceneOf.ContainsValue(menu) || sceneUnloads.Contains(menu)) continue;
                MoveShown(shown, menu, level);
                MoveShown(shownLocal, menu, level);
                Unload(menu);
            }
            menuScenes.Clear();
        }

        // The scene `named` as SceneManager.LoadScene takes one, by its path: null for none of the build's
        internal static string ScenePath(string named)
        {
            for (var i = 0; i < SceneManager.sceneCountInBuildSettings; i++)
            {
                var path = SceneUtility.GetScenePathByBuildIndex(i);
                var bare = path.EndsWith(".unity", StringComparison.OrdinalIgnoreCase) ? path.Substring(0, path.Length - 6) : path;
                if (string.Equals(System.IO.Path.GetFileName(bare), named, StringComparison.OrdinalIgnoreCase)
                    || string.Equals(path, named, StringComparison.OrdinalIgnoreCase)
                    || string.Equals(bare, named, StringComparison.OrdinalIgnoreCase)
                    || string.Equals(bare, "Assets/" + named, StringComparison.OrdinalIgnoreCase)) return path;
            }
            return null;
        }
    }
}
