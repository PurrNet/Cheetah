// Play in the editor from a scene that isn't Build Settings' first: the match starts with the
// scene the editor has open, from its first tick, and the build's first scene (the Arena) is never loaded or run. The
// match's start opens with the editor's scenes (purr_embed_opening), so UnityEngine.Begin, which a player build's
// match loads the Arena with, finds them opened. Before, the Arena ran for the ticks until the editor's command came,
// a second EventSystem and AudioListener beside the open scene's for a few dozen frames. A match the game starts again
// (the Host and Join sample's Session.Leave(); Session.Start()) starts with them too: before, it began with the Arena.
// A match started again with a scene the last one had keeps that Unity scene:
// its plain objects and their state stay, and its simulated objects show the new match. Both
// ways in: the editor's open scene (the Bells), and a player's first scene, which the new match's start loads (the
// Arena, played as a player build starts, from Build Settings' first scene alone).
// The Bells scene is not in Build Settings, so it is opened by its path, which an editor does and a player doesn't:
// these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using DisconnectReason = PurrNet.Cheetah.DisconnectReason;
using Session = PurrNet.Cheetah.Session;

namespace Identities.Tests
{
    public class OpenScenesTests
    {
        const string Scene = "Assets/Scenes/Bells.unity";
        const string First = "Assets/Scenes/Arena.unity"; // Build Settings' first

        readonly List<string> loaded = new List<string>();
        readonly List<string> unloaded = new List<string>();
        PurrRunner runner;
        Bell bell;

        void Loaded(Scene scene, LoadSceneMode mode) => loaded.Add(scene.path);
        void Unloaded(Scene scene) => unloaded.Add(scene.path);

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            SceneManager.sceneLoaded -= Loaded;
            SceneManager.sceneUnloaded -= Unloaded;
            PurrRunner.LaterRunners = false;
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        // Waits for `done`, by the clock
        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        // The Bells scene opened alone and played: its runner's match, till it shows the Bell and ticks it, with no
        // scene loaded for it and nothing of the Arena's there on any frame
        IEnumerator PlayTheBells()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            bell = Object.FindAnyObjectByType<Bell>();
            Assert.IsNotNull(bell, "the Bells scene has the Bell");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            loaded.Clear(); // NUnit keeps the fixture between its tests
            unloaded.Clear();
            SceneManager.sceneLoaded += Loaded;
            SceneManager.sceneUnloaded += Unloaded;
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            // From the first frame the match shows, its scenes are the Bells alone: the Bell is the match's, shown, and
            // ticked, and no scene was loaded for the match
            var frames = 0;
            while (!(bell.TryGetComponent<PurrEntity>(out var view) && view.showing && bell.ticks > 0))
            {
                Assert.IsEmpty(loaded, $"no scene is loaded as the match starts (frame {frames})");
                Assert.IsNull(Object.FindAnyObjectByType<Launcher>(), $"the Arena's Launcher never runs (frame {frames})");
                if (++frames > 600) Assert.Fail("Waited 600 frames for the match to show the Bell and tick it");
                yield return null;
            }
        }

        [UnityTest]
        public IEnumerator CheckpointRestoresAPersistentBell()
        {
            yield return PlayTheBells();
            // Once it has left the scene, looking up the Bell by its original scene path can't find it.
            Object.DontDestroyOnLoad(bell.gameObject);
            var view = bell.GetComponent<PurrEntity>();
            var id = view.entity.id;
            var savedAt = bell.ticks;
            var bytes = runner.SaveCheckpoint(out var reason);
            Assert.IsNotNull(bytes, reason);
            yield return Until(() => bell.ticks >= savedAt + 60, 30, "the Bell to advance after saving");
            Assert.IsTrue(runner.LoadCheckpoint(bytes, out reason), reason);
            yield return Until(() => bell == null || view.showing && bell.ticks < savedAt + 60, 30, "the saved Bell");
            Assert.IsTrue(bell != null, "the Bell in DontDestroyOnLoad was destroyed during restore");
            Assert.AreEqual(id, view.entity.id);
            var restored = bell.ticks;
            yield return Until(() => bell.ticks > restored, 30, "the restored Bell to tick again");
            Assert.AreSame(bell, Object.FindAnyObjectByType<Bell>());
        }

        [UnityTest]
        public IEnumerator CheckpointWithoutThePersistentBellReleasesIt()
        {
            yield return SceneManager.LoadSceneAsync(First, LoadSceneMode.Single);
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            var launcher = GameObject.Find("Launcher");
            yield return Until(() => Shown(launcher), 30, "the Arena's Launcher");
            var arena = runner.SaveCheckpoint(out var reason);
            Assert.IsNotNull(arena, reason);
            Object.Destroy(runner.gameObject);
            yield return null;

            yield return PlayTheBells();
            Object.DontDestroyOnLoad(bell.gameObject);
            Assert.IsTrue(runner.LoadCheckpoint(arena, out reason), reason);
            yield return Until(() => Object.FindAnyObjectByType<Launcher>() is Launcher item && Shown(item.gameObject),
                30, "the Arena restored from the checkpoint");
            yield return null; // Unity defers Destroy.
            Assert.IsTrue(bell == null, "the checkpoint has no Bell");
        }

        [UnityTest]
        public IEnumerator PersistentBellEndsWithItsRunner()
        {
            yield return PlayTheBells();
            var old = bell;
            var first = old.GetComponent<PurrEntity>();
            Assert.AreSame(runner, first.runner);
            var binding = $"Bell {old.GetHashCode()} showed {first.entity.id}";
            Object.DontDestroyOnLoad(old.gameObject);
            SceneManager.sceneLoaded -= Loaded;
            SceneManager.sceneUnloaded -= Unloaded;
            Object.Destroy(runner.gameObject);
            yield return null;
            yield return null; // Destroy from the runner's OnDisable is deferred too.
            Assert.IsTrue(old == null, binding + " and survived runner teardown");

            yield return PlayTheBells();
            var next = bell.GetComponent<PurrEntity>();
            Assert.AreNotSame(old, bell);
            Assert.AreSame(runner, next.runner, $"{binding}, new Bell {bell.GetHashCode()} shows {next.entity.id}");
        }

        [UnityTest]
        public IEnumerator TheSimulationCanFinishTheMatch()
        {
            yield return PlayTheBells();
            var reasons = new List<DisconnectReason>();
            void Heard(DisconnectReason reason, string message) => reasons.Add(reason);
            Session.Disconnected += Heard;
            try
            {
                var target = bell.GetComponent<PurrEntity>().entity.id;
                Assert.IsTrue(runner.SendCommand("Identities.Bell_RingOnceMore", target, null));
                yield return Until(() => reasons.Count > 0, 30, "the Bell's final tick");
                yield return null;
                CollectionAssert.AreEqual(new[] { DisconnectReason.Ended }, reasons);
            }
            finally { Session.Disconnected -= Heard; }
        }

        [UnityTest]
        public IEnumerator TheMatchStartsWithTheScenesTheEditorHasOpenAndNeverTheBuildsFirst()
        {
            yield return PlayTheBells();
            // ...and goes on so: the Arena is never loaded, and nothing of it is there
            var ticks = bell.ticks;
            yield return Until(() => bell.ticks >= ticks + 30, 30, "thirty more ticks");
            CollectionAssert.DoesNotContain(loaded, First, "Build Settings' first scene was never loaded");
            Assert.IsNull(Object.FindAnyObjectByType<Launcher>(), "...and nothing of it ran");
            Assert.AreEqual(1, SceneObjects.All<Bell>().Length, "the open scene is the match's once");
        }

        [UnityTest]
        public IEnumerator AMatchStartedAgainStartsWithTheEditorsScenesToo()
        {
            yield return PlayTheBells();
            var ticks = bell.ticks;
            yield return Until(() => bell.ticks >= ticks + 30, 30, "thirty ticks of the first match");
            // The scene's plain objects, as the first match leaves them: the HUD has heard its rings, and the Hud's
            // GameObject is renamed, as a game's own C# might change anything of its scene
            var scene = bell.gameObject.scene;
            var hud = Object.FindAnyObjectByType<BellHud>();
            var ringer = Object.FindAnyObjectByType<Ringer>();
            yield return Until(() => hud.heard >= 1, 10, "the HUD to hear the first match's first ring");
            hud.gameObject.name = "Hud (the first match's)";
            // The Host and Join sample's restart, from plain C#: done as the runner's next frame begins
            var before = bell.ticks;
            var heard = hud.heard;
            Session.Leave();
            Session.Start();
            // The new match's Bell, counted from its own start, is the open scene's: the Arena is never loaded on the
            // way, and nothing of it runs on any frame
            var frames = 0;
            Bell now;
            while (!((now = Object.FindAnyObjectByType<Bell>()) != null && now.TryGetComponent<PurrEntity>(out var view)
                     && view.showing && now.ticks > 0 && now.ticks < before))
            {
                CollectionAssert.DoesNotContain(loaded, First, $"Build Settings' first scene isn't loaded as the match starts again (frame {frames})");
                Assert.IsNull(Object.FindAnyObjectByType<Launcher>(), $"the Arena's Launcher never runs (frame {frames})");
                if (++frames > 600) Assert.Fail($"Waited 600 frames for the new match to show the Bell and tick it (state {runner.state})");
                yield return null;
            }
            Assert.AreEqual(PurrSessionState.Connected, runner.state, "this machine is in the new match");
            // The scene was kept: the same Unity scene, never unloaded or loaded again, its plain objects as they were,
            // and its simulated objects the same GameObjects, showing the new match
            CollectionAssert.DoesNotContain(unloaded, Scene, "the open scene wasn't unloaded as the match started again");
            CollectionAssert.DoesNotContain(loaded, Scene, "...nor loaded again");
            Assert.AreEqual(scene.handle, now.gameObject.scene.handle, "the new match's Bell is in the scene the first match had");
            Assert.AreSame(bell, now, "...the same GameObject, the scene's own");
            Assert.IsTrue(hud != null, "the scene's plain HUD is the one it had");
            Assert.AreEqual("Hud (the first match's)", hud.gameObject.name, "...as plain C# left it");
            Assert.GreaterOrEqual(hud.heard, heard, "...its count kept");
            ticks = now.ticks;
            yield return Until(() => now != null && now.ticks >= ticks + 30, 30, "thirty ticks of the new match");
            CollectionAssert.DoesNotContain(loaded, First, "Build Settings' first scene was never loaded");
            Assert.IsNull(Object.FindAnyObjectByType<Launcher>(), "...and nothing of it ran");
            Assert.AreEqual(1, SceneObjects.All<Bell>().Length, "the open scene is the new match's once");
            // The simulated objects are the new match's: its Ringer subscribed as the new match's Spawned, and has heard
            // its rings only; the plain HUD, subscribed as it was enabled, hears them too
            yield return Until(() => now.rung >= 2, 30, "the new match's Bell to ring twice");
            Assert.AreEqual(now.rung, ringer.heard, "the Ringer heard the new match's rings, and only those");
            Assert.AreEqual(now.rung, ringer.last, "...the last of them");
            yield return Until(() => hud.last == now.rung, 10, "the HUD to hear the new match's rings");
            Assert.Greater(hud.heard, heard, "...counted on from the first match's");
        }

        // A player's game: its first scene, open alone, played; the match left and started again (the Host and Join
        // sample's restart). The new match's start loads its first scene as a player build's does (UnityEngine.Begin),
        // and that is the scene open: it's kept, rather than unloaded and loaded again.
        [UnityTest]
        public IEnumerator APlayersFirstSceneIsKeptAsTheMatchStartsAgain()
        {
            yield return SceneManager.LoadSceneAsync(First, LoadSceneMode.Single);
            var launcher = GameObject.Find("Launcher");
            var scenery = GameObject.Find("Scenery");
            Assert.IsNotNull(launcher, "the Arena has its Launcher");
            Assert.IsNotNull(scenery, "...and its plain Scenery");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            loaded.Clear();
            unloaded.Clear();
            SceneManager.sceneLoaded += Loaded;
            SceneManager.sceneUnloaded += Unloaded;
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(launcher) && runner.status.predictedTick >= 30, 30, "the match to show the Launcher and run thirty ticks");
            var scene = launcher.scene;
            scenery.name = "Scenery (the first match's)";
            var before = runner.status.predictedTick;
            Session.Leave();
            Session.Start();
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.predictedTick > 0
                                     && runner.status.predictedTick < before && launcher != null && Shown(launcher),
                30, "the new match to show the Launcher");
            CollectionAssert.DoesNotContain(unloaded, First, "the Arena wasn't unloaded as the match started again");
            CollectionAssert.DoesNotContain(loaded, First, "...nor loaded again");
            Assert.AreEqual(scene.handle, launcher.scene.handle, "the new match's Launcher is in the scene the first match had");
            Assert.IsTrue(scenery != null, "the scene's plain Scenery is the one it had");
            Assert.AreEqual("Scenery (the first match's)", scenery.name, "...as plain C# left it");
            Assert.AreEqual(1, SceneObjects.All<Launcher>().Length, "the scene is the new match's once");
            Assert.AreEqual(1, SceneManager.sceneCount, "...and the only scene");
            var ticks = runner.status.predictedTick;
            yield return Until(() => runner.status.predictedTick >= ticks + 30, 30, "thirty ticks of the new match");
            Assert.IsTrue(Shown(launcher), "the new match goes on showing the Launcher");
            CollectionAssert.DoesNotContain(loaded, First, "the Arena was never loaded again");
        }

        // No match runs, for as long as one would take to
        IEnumerator StaysOut(string what)
        {
            for (var i = 0; i < 30; i++)
            {
                Assert.AreEqual(PurrSessionState.Offline, runner.state, what);
                yield return null;
            }
        }

        // A menu, a scene with nothing simulated, loads a level with plain SceneManager. That alone starts nothing: once
        // the game asks (`asks`: before it loads the level, or after), the match starts with it, its spawner's scene
        // there from the first tick, and Build Settings' first scene is never loaded
        IEnumerator OpenTheBellsFromAMenu(bool asks = false)
        {
            SceneManager.SetActiveScene(SceneManager.CreateScene("Menu " + Time.frameCount));
            PurrRunner.LaterRunners = true;
            loaded.Clear();
            unloaded.Clear();
            yield return null;
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "a menu alone makes no runner");
            SceneManager.sceneLoaded += Loaded;
            SceneManager.sceneUnloaded += Unloaded;
            if (asks) Session.Start();
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "the level the menu loaded gets a runner");
            bell = Object.FindAnyObjectByType<Bell>();
            if (!asks)
            {
                yield return StaysOut("a level loaded starts no match by itself");
                Assert.IsFalse(Shown(bell.gameObject), "nothing of the level is a match's");
                Session.Start();
            }
            yield return Until(() => Shown(bell.gameObject) && bell.ticks > 0, 30, "the match to show the level");
            CollectionAssert.AreEqual(new[] { Scene }, loaded, "the level was loaded once, and nothing else");
        }

        [UnityTest]
        public IEnumerator TheMatchAskedForStartsWithTheLevelAMenuLoads([Values(false, true)] bool before)
        {
            yield return OpenTheBellsFromAMenu(before);
            Assert.AreEqual(1, SceneObjects.All<PurrRunner>().Length);
            Assert.AreEqual(1, SceneObjects.All<Bell>().Length);
        }

        // Back in the menu, in no match, the next level it loads is the next match's, by the same runner
        [UnityTest]
        public IEnumerator TheNextMatchStartsWithTheNextLevelAMenuLoads()
        {
            yield return OpenTheBellsFromAMenu();
            Session.Leave();
            yield return Until(() => runner.state == PurrSessionState.Offline, 10, "the first match to end");
            var menu = SceneManager.CreateScene("Menu again");
            SceneManager.SetActiveScene(menu);
            yield return SceneManager.UnloadSceneAsync(bell.gameObject.scene);
            for (var i = 0; i < 10; i++) yield return null;
            Assert.AreEqual(PurrSessionState.Offline, runner.state, "no match in the menu");
            yield return SceneManager.LoadSceneAsync(First, LoadSceneMode.Single);
            var launcher = GameObject.Find("Launcher");
            yield return StaysOut("the next level starts no match by itself either");
            Session.Start();
            yield return Until(() => runner.state == PurrSessionState.Connected && Shown(launcher), 30, "the next match to show the next level");
            Assert.AreEqual(1, SceneManager.sceneCount, "the level alone");
            Assert.AreEqual(1, loaded.FindAll(path => path == First).Count, "loaded once");

            // ...and the first level again, asked for in the frame the match is left
            Session.Leave();
            Session.Start();
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            bell = Object.FindAnyObjectByType<Bell>();
            yield return Until(() => runner.state == PurrSessionState.Connected && Shown(bell.gameObject) && bell.ticks > 0, 30, "the third match");
            Assert.AreEqual(1, SceneManager.sceneCount);
            Assert.AreEqual(2, loaded.FindAll(path => path == Scene).Count, "the Bells once for each of its matches");
        }

        // Leaves the match for a menu, as a game's menu scene: one plain object in it, and one kept across scenes
        IEnumerator BackToAMenu()
        {
            var level = bell.gameObject.scene;
            Session.Leave();
            yield return Until(() => runner.state == PurrSessionState.Offline, 10, "the match to end");
            SceneManager.SetActiveScene(SceneManager.CreateScene("Menu " + Time.frameCount));
            menu = new GameObject("Title");
            music = new GameObject("Music");
            Object.DontDestroyOnLoad(music);
            yield return SceneManager.UnloadSceneAsync(level);
            for (var i = 0; i < 10; i++) yield return null;
            Assert.AreEqual(PurrSessionState.Offline, runner.state, "no match in the menu");
            loaded.Clear();
        }

        GameObject menu, music;

        // The saved Bell, alone in the scene it was saved in, which is the active one
        IEnumerator TheBellsAlone(int savedAt)
        {
            yield return Until(() => (bell = Object.FindAnyObjectByType<Bell>()) != null && Shown(bell.gameObject) && bell.ticks > savedAt, 30, "the saved match to show its level");
            yield return Until(() => SceneManager.sceneCount == 1, 30, "the level alone");
            Assert.AreEqual(Scene, SceneManager.GetActiveScene().path, "...the active scene");
            CollectionAssert.AreEqual(new[] { Scene }, loaded, "...loaded once");
            var ticks = bell.ticks;
            yield return Until(() => bell.ticks >= ticks + 30, 30, "the match to go on");
            Assert.AreEqual(1, SceneObjects.All<Bell>(inactive: true).Length);
        }

        // A menu's Continue button: the saved match's level takes the menu's place, as it does for one who joins
        // (Session.JoinAsync(code, scene: "Race")). Bytes that are no match leave the menu as it was
        [UnityTest]
        public IEnumerator ASavedMatchLoadedInAMenuTakesTheMenusPlace([Values(false, true)] bool loadsTheLevelToo)
        {
            yield return OpenTheBellsFromAMenu();
            yield return Until(() => bell.ticks >= 60, 30, "a match to save");
            var savedAt = bell.ticks;
            var bytes = runner.SaveCheckpoint(out var reason);
            Assert.IsNotNull(bytes, reason);
            yield return BackToAMenu();

            Assert.IsFalse(runner.LoadCheckpoint(new byte[] { 1 }, out reason));
            for (var i = 0; i < 10; i++) yield return null;
            Assert.IsTrue(menu != null && SceneManager.sceneCount == 1, "a match that didn't load leaves the menu");

            Assert.IsTrue(runner.LoadCheckpoint(bytes, out reason), reason);
            Assert.IsTrue(menu != null, "the menu is there until the level is");
            // The level loaded by hand on the next line is the match's, as after a Session.Join
            if (loadsTheLevelToo) EditorSceneManager.LoadSceneInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            yield return TheBellsAlone(savedAt);
            Assert.IsTrue(menu == null, "the menu's objects went with it");
            Assert.IsTrue(music != null, "what is kept across scenes stays");
            Object.Destroy(music);
        }

        // The level open, in no match, isn't the saved one's: it goes, as one goes that a joined match hasn't
        [UnityTest]
        public IEnumerator ASavedMatchTakesThePlaceOfAnotherLevel()
        {
            yield return OpenTheBellsFromAMenu();
            yield return Until(() => bell.ticks >= 60, 30, "a match to save");
            var savedAt = bell.ticks;
            var bytes = runner.SaveCheckpoint(out var reason);
            Assert.IsNotNull(bytes, reason);
            Session.Leave();
            yield return SceneManager.LoadSceneAsync(First, LoadSceneMode.Single);
            for (var i = 0; i < 10; i++) yield return null;
            Assert.AreEqual(PurrSessionState.Offline, runner.state, "a level loaded starts no match");
            loaded.Clear();
            Assert.IsTrue(runner.LoadCheckpoint(bytes, out reason), reason);
            yield return TheBellsAlone(savedAt);
        }

        // A plain scene of this machine's beside the match (a HUD's) is no menu: a save loaded in the match leaves it
        [UnityTest]
        public IEnumerator ASceneBesideTheMatchStaysAsASaveIsLoaded()
        {
            yield return OpenTheBellsFromAMenu();
            yield return Until(() => bell.ticks >= 60, 30, "a match to save");
            var savedAt = bell.ticks;
            var bytes = runner.SaveCheckpoint(out var reason);
            Assert.IsNotNull(bytes, reason);
            var hud = SceneManager.CreateScene("Hud " + Time.frameCount);
            menu = new GameObject("Health");
            SceneManager.MoveGameObjectToScene(menu, hud);
            yield return Until(() => bell.ticks >= savedAt + 60, 30, "the match to go on after the save");
            loaded.Clear();
            Assert.IsTrue(runner.LoadCheckpoint(bytes, out reason), reason);
            yield return Until(() => Shown(bell.gameObject) && bell.ticks < savedAt + 60, 30, "the saved match");
            for (var i = 0; i < 10; i++) yield return null;
            Assert.IsTrue(menu != null && hud.isLoaded, "the scene beside the match stays");
            CollectionAssert.IsEmpty(loaded, "the match's own is kept");
        }

        // In a match, one loaded by hand is this machine's alone as before, and said
        [UnityTest]
        public IEnumerator ALevelLoadedByHandInAMatchStartsNoOther()
        {
            yield return OpenTheBellsFromAMenu();
            var match = runner.status.match;
            LogAssert.Expect(LogType.Warning, new System.Text.RegularExpressions.Regex("Arena.unity was loaded by hand"));
            yield return SceneManager.LoadSceneAsync(First, LoadSceneMode.Additive);
            var ticks = bell.ticks;
            yield return Until(() => bell.ticks >= ticks + 30, 30, "the match to go on");
            Assert.AreEqual(match, runner.status.match, "the same match");
            Assert.IsFalse(Shown(GameObject.Find("Launcher")), "the copy shows nothing of it");
        }

        static bool Shown(GameObject item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;
    }
}
#endif
