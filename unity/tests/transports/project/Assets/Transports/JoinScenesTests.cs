// A match joined is shown in the scenes already open, as one started again is: the plain objects of a scene both
// matches have stay as they are, what refers to them does too, and its simulated GameObjects show the match joined.
// Two editors, as TwoEditorsTests.cs has them (`--only scenes`): the host's match is in the Arena, then has the Bells
// beside it, then the Bells alone, then the Loft, which the one that joined loads again.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using Identities;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace MatchTransportTests
{
    public abstract class ScenesFixture : MatchFixture
    {
        protected const string Bells = "Assets/Scenes/Bells.unity"; // In no build's list, which an editor needs none of
        protected const string Loft = "Assets/Scenes/Loft.unity";

        protected static Bell ShownBell()
        {
            foreach (var one in SceneObjects.All<Bell>())
            {
                if (Shown(one.gameObject)) return one;
            }
            return null;
        }

        protected static List<string> Open()
        {
            var open = new List<string>();
            for (var i = 0; i < SceneManager.sceneCount; i++)
            {
                var scene = SceneManager.GetSceneAt(i);
                if (scene.isLoaded) open.Add(scene.path);
            }
            open.Sort(StringComparer.Ordinal);
            return open;
        }
    }

    [Category("JoinScenesHost")]
    public class JoinScenesHostTests : ScenesFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator HostsThem()
        {
            var role = Role.Read("host");
            yield return Play(() => Loopback(role.port), null, 300);
            Assert.IsTrue(runner.Request(PurrRequest.Open));
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");
            role.Write($"room {runner.room}");

            var bells = Array.FindIndex(runner.map.assets, one => one.scene && one.path == Bells);
            Assert.GreaterOrEqual(bells, 0, "the build has the Bells");
            yield return Until(() => role.Peer("kept") != null, Role.Patience, "the other editor to join with its Arena");
            Assert.IsTrue(runner.SendCommand("UnityEngine.OpenScene", default(PurrEntityId), new object[] { bells, false }));
            yield return Until(() => ShownBell() != null, 30, "the Bells beside the Arena");
            role.Write("beside");

            yield return Until(() => role.Peer("away") != null, Role.Patience, "the other editor to leave");
            Assert.IsTrue(runner.SendCommand("UnityEngine.OpenScene", default(PurrEntityId), new object[] { bells, true }));
            yield return Until(() => ShownBell() != null && Open().Count == 1 && Open()[0] == Bells, 30, "the Bells alone");
            role.Write("moved");
            yield return Until(() => role.Peer("joined") != null, Role.Patience, "the other editor to join there");
            var loft = Array.FindIndex(runner.map.assets, one => one.scene && one.path == Loft);
            Assert.GreaterOrEqual(loft, 0, "the build has the Loft");
            Assert.IsTrue(runner.SendCommand("UnityEngine.OpenScene", default(PurrEntityId), new object[] { loft, true }));
            yield return Until(() => role.Peer("done") != null, Role.Patience, "the other editor to load it again");
        }
    }

    [Category("JoinScenesClient")]
    public class JoinScenesClientTests : ScenesFixture
    {
        readonly List<string> loaded = new List<string>();
        readonly List<string> unloaded = new List<string>();

        void Loaded(Scene scene, LoadSceneMode mode) => loaded.Add(scene.path);
        void Unloaded(Scene scene) => unloaded.Add(scene.path);

        [UnityTearDown]
        public IEnumerator Unhear()
        {
            SceneManager.sceneLoaded -= Loaded;
            SceneManager.sceneUnloaded -= Unloaded;
            yield return null;
        }

        // Joins the host's match from wherever this machine is, the same match too
        IEnumerator Join(string room, string what)
        {
            var was = runner.status.match;
            Assert.IsTrue(runner.Request(PurrRequest.Join, room), "as the game's Session.Join(room)");
            yield return Until(() => runner.status.match != was && runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, what);
        }

        static AtticKeeper Keeper()
        {
            foreach (var one in SceneObjects.All<AtticKeeper>())
            {
                if (Shown(one.gameObject)) return one;
            }
            return null;
        }

        void KeptOpen(string when)
        {
            CollectionAssert.IsEmpty(unloaded, $"no scene is unloaded {when}");
            CollectionAssert.IsEmpty(loaded, $"...nor loaded {when}");
        }

        [UnityTest, Timeout(900000)]
        public IEnumerator JoinsWithTheScenesItHasOpen()
        {
            var role = Role.Read("client");
            LogAssert.ignoreFailingMessages = true; // A join nobody answers, which is an error in the Console
            yield return Play(() => Loopback(FreePort()), null, 300);
            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to open its match and say the room");

            // What a game's own C# has in the scene, and has done to it: an object of its own, one that refers to it, and
            // the simulated Launcher under another name
            var arena = launcher.scene;
            var mine = new GameObject("Mine");
            SceneManager.MoveGameObjectToScene(mine, arena);
            var scenery = GameObject.Find("Scenery");
            scenery.name = "Scenery (this machine's)";
            launcher.name = "Launcher (this machine's)";
            loaded.Clear();
            unloaded.Clear();
            SceneManager.sceneLoaded += Loaded;
            SceneManager.sceneUnloaded += Unloaded;

            // A join nobody answers leaves the scene as it was, with nothing of a match in it
            var nobody = FreePort();
            using (Hold(nobody))
            {
                Assert.IsTrue(runner.Request(PurrRequest.Join, $"127.0.0.1:{nobody}"));
                yield return Until(() => runner.state == PurrSessionState.Connecting, 15, "the join to begin");
                yield return Until(() => runner.state == PurrSessionState.Offline, 45, "to hear that nobody answered");
            }
            for (var i = 0; i < 5; i++) yield return null;
            KeptOpen("as a join fails");
            Assert.IsFalse(Shown(launcher), "nothing of the match it left is shown");

            // From there, the host's match: the same scene, with the same objects
            yield return Join(room, $"to be in the match at {room}");
            yield return Until(() => ShownLauncher() != null, 30, "the match to show its Launcher");
            for (var i = 0; i < 10; i++) yield return null;
            Assert.AreSame(launcher, ShownLauncher().gameObject, "the match joined is shown through the scene's own Launcher, whatever a script named it");
            Assert.AreEqual(arena, launcher.scene, "...where it was");
            KeptOpen("as this machine joins");
            Assert.IsTrue(mine != null && mine.scene == arena, "what plain C# made in the scene is there still");
            Assert.IsTrue(scenery != null && scenery.name == "Scenery (this machine's)", "...and the scene's plain objects, as it left them");
            Assert.AreEqual(1, Launchers(), "one Launcher");
            role.Write("kept");

            // Two scenes, joined again from inside the match: both stay through the connecting, the one beside too
            yield return Until(() => role.Peer("beside") != null, 60, "the host to open the Bells");
            yield return Until(() => ShownBell() != null, 30, "the Bells beside the Arena");
            CollectionAssert.AreEqual(new[] { Bells }, loaded, "the match loaded the Bells once");
            loaded.Clear();
            var bell = ShownBell();
            var hud = Object.FindAnyObjectByType<BellHud>();
            Assert.AreSame(bell, hud.bell, "the plain HUD refers to the scene's Bell");
            yield return Join(room, "to be in the match again");
            yield return Until(() => ShownLauncher() != null && ShownBell() != null, 30, "the match to show both scenes");
            for (var i = 0; i < 10; i++) yield return null;
            KeptOpen("as this machine joins again");
            Assert.AreSame(launcher, ShownLauncher().gameObject);
            Assert.AreSame(bell, ShownBell());

            // A simulated object that plain C# keeps across scenes itself: the match joined next is shown through it
            Object.DontDestroyOnLoad(bell.gameObject);
            yield return Join(room, "to be in the match a third time");
            yield return Until(() => ShownBell() != null, 30, "the match to show the Bell");
            for (var i = 0; i < 10; i++) yield return null;
            KeptOpen("as this machine joins with the Bell in DontDestroyOnLoad");
            Assert.IsTrue(bell != null, "the Bell is there still");
            Assert.AreSame(bell, ShownBell());
            Assert.AreEqual("DontDestroyOnLoad", bell.gameObject.scene.name, "...where plain C# put it");
            Assert.AreSame(bell, hud.bell, "...and what refers to it does still");
            Assert.AreEqual(1, SceneObjects.All<Bell>(inactive: true).Length, "one Bell");

            // One that plain C# destroyed can't be made again, so its scene, and it alone, is loaded again
            LogAssert.Expect(LogType.Warning, new Regex("destroyed \"Bell\" of Assets/Scenes/Bells\\.unity.*the next match loads the scene again"));
            Object.Destroy(bell.gameObject);
            yield return Until(() => Said("something outside the match destroyed"), 15, "the Console to say so");
            yield return Join(room, "to be in the match a fourth time");
            yield return Until(() => ShownBell() != null, 30, "the match to show a Bell again");
            yield return Until(() => unloaded.Count > 0, 30, "the scene with no Bell to go");
            CollectionAssert.AreEqual(new[] { Bells }, loaded, "the scene that lost its Bell was loaded again");
            CollectionAssert.AreEqual(new[] { Bells }, unloaded, "...in the old one's place");
            Assert.AreSame(launcher, ShownLauncher().gameObject, "the other scene is the one it was");
            Assert.IsTrue(mine != null);

            // The host goes to another level, and this machine plays alone in its own: joining goes there
            Assert.IsTrue(runner.Request(PurrRequest.Leave));
            yield return Until(() => runner.state == PurrSessionState.Offline, 15, "to be offline");
            role.Write("away");
            Assert.IsTrue(runner.Request(PurrRequest.Start));
            yield return Until(() => runner.state == PurrSessionState.Connected && ShownLauncher() != null, 60, "a match of its own");
            yield return Until(() => role.Peer("moved") != null, 60, "the host to be in the Bells alone");
            yield return Join(room, "to be in the match a fifth time");
            yield return Until(() => ShownBell() != null, 30, "the match to show the Bell");
            yield return Until(() => Open().Count == 1, 30, "the scene the match hasn't to go");
            CollectionAssert.AreEqual(new[] { Bells }, Open());
            Assert.IsNull(ShownLauncher());

            // LoadScene on the line after the join: the scene it loads is the match's, not a copy beside it
            Assert.IsTrue(runner.Request(PurrRequest.Leave));
            yield return Until(() => runner.state == PurrSessionState.Offline, 15, "to be offline again");
            Assert.IsTrue(runner.Request(PurrRequest.Start));
            yield return Until(() => runner.state == PurrSessionState.Connected && ShownLauncher() != null, 60, "another match of its own");
            loaded.Clear();
            var before = runner.status.match;
            Assert.IsTrue(runner.Request(PurrRequest.Join, room));
            yield return Until(() => runner.state == PurrSessionState.Connecting, 15, "the join to begin");
            EditorSceneManager.LoadSceneInPlayMode(Bells, new LoadSceneParameters(LoadSceneMode.Single));
            yield return Until(() => runner.status.match != before && runner.state == PurrSessionState.Connected && ShownBell() != null, 60, "to be in the match a sixth time");
            for (var i = 0; i < 10; i++) yield return null;
            CollectionAssert.AreEqual(new[] { Bells }, loaded, "the Bells once");
            CollectionAssert.AreEqual(new[] { Bells }, Open());

            // The host goes to the Loft with this machine in the match, which then asks for the Loft again and has it
            // before the server says so: the old one is whole until the server has the tick that loads the next, and its
            // objects are gone before the next one's wake (Assets/Game/Sign.cs)
            role.Write("joined");
            yield return Until(() => Keeper() != null && Open().Count == 1, 60, "the Loft alone");
            CollectionAssert.AreEqual(new[] { Loft }, Open());
            loaded.Clear();
            Sign.Heard.Clear();
            var was = Keeper();
            Assert.AreEqual(0, runner.status.server, "another machine's match");
            was.Go("Loft");
            yield return Until(() => Keeper() != null && Keeper() != was && Open().Count == 1, 30, "the Loft again");
            for (var i = 0; i < 30; i++) yield return null;
            CollectionAssert.AreEqual(new[] { "destroyed", "awake", "start" }, Sign.Heard);
            CollectionAssert.AreEqual(new[] { Loft }, loaded, "the Loft was loaded again, once");
            Assert.AreEqual(1, SceneObjects.All<Sign>(inactive: true).Length);
            Assert.AreEqual(Loft, SceneManager.GetActiveScene().path);
            Assert.AreEqual(SceneManager.GetActiveScene(), Sign.Instance.lamp.scene, "what it made as it woke is in its level");
            role.Write("done");
        }
    }
}
#endif
