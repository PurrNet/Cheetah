// The runner's scenes a predicted tick unloaded (HeldScenes): a
// client's guess that a scene goes (a restart, a load alone) keeps the scene's copy until the server has that tick. A
// rollback that brings its root back before then gives the same copy back, loaded, with its objects where they were,
// and loads no other; a tick the server confirms unloads it. With scenes of the test's own, made as the match makes
// them, so a server that doesn't unload what this machine guessed is the test's to say.

using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

namespace Identities.Tests
{
    public class HeldScenesTests
    {
        [TestCase(true)]
        [TestCase(false)]
        public void PlainMenuStaysOutsideTheEditorOpening(bool menuOpenBeforeRunner)
        {
            var map = new PurrUnityMap
            {
                assets = new[]
                {
                    new PurrUnityMap.Asset { scene = true, path = "Lobby", nodes = new[] { "", "Room" } },
                    new PurrUnityMap.Asset { scene = true, path = "Menu", nodes = new[] { "" } },
                    new PurrUnityMap.Asset { scene = true, path = "Track", nodes = new[] { "", "Grid" } }
                }
            };
            var open = new List<string> { "Lobby" };
            if (menuOpenBeforeRunner) open.Add("Menu");
            var opening = new List<int>();
            Assert.IsFalse(PurrRunner.OpeningScenes(map, open, "Lobby", opening));
            Assert.IsEmpty(opening, "the default lobby needs no opening commands");
            open.Add("Track");
            Assert.IsTrue(PurrRunner.OpeningScenes(map, open, "Lobby", opening));
            CollectionAssert.AreEqual(new[] { 0, 2 }, opening);
        }

        Scene made;

        [UnityTest]
        public IEnumerator LateJoinFindsTheKeptManagerBeforeRetiringItsScene()
        {
            made = SceneManager.CreateScene("LateJoinLobby");
            var manager = new GameObject("Team");
            SceneManager.MoveGameObjectToScene(manager, made);
            var asset = new PurrUnityMap.Asset { scene = true, path = made.path, nodes = new[] { "", "Team" } };
            var map = new PurrUnityMap { assets = new[] { asset } };
            var started = new HashSet<Scene>();
            var claimed = new HashSet<Scene>();
            var left = new List<(Scene scene, bool local)>();
            var going = new List<Scene>();

            foreach (var solo in new[] { false, true })
            {
                if (solo) left.Add((made, false)); // The first solo packet claimed it and the join released it.
                else started.Add(made);            // Connect in Start, before the first solo packet.
                PurrRunner.LeavingOnJoin(map, started, claimed, left, going);
                Assert.AreEqual(1, left.Count, "retire the lobby after the joined packet binds its objects");
                var source = PurrRunner.JoinedSource(asset.path, left, going);
                Assert.AreSame(manager.transform, PurrUnityMap.FindInScene(source, "Team"), $"after solo = {solo}");
                Assert.IsFalse(PurrRunner.JoinedSource("Assets/Other.unity", left, going).IsValid());
                CollectionAssert.AreEqual(new[] { made }, going, "KeepStaying moves the bound manager out before unload");
                left.Clear();
                started.Clear();
                going.Clear();
            }

            started.Add(made);
            claimed.Add(made);
            PurrRunner.LeavingOnJoin(map, started, claimed, left, going);
            Assert.IsEmpty(left, "a root in the joined match has claimed this scene");
            claimed.Clear();
            asset.nodes = new[] { "" };
            PurrRunner.LeavingOnJoin(map, started, claimed, left, going);
            Assert.IsEmpty(left, "an unclaimed plain menu stays open");
            Assert.IsEmpty(going);
            yield return null;
        }

        [UnityTearDown]
        public IEnumerator UnloadWhatsLeft()
        {
            if (made.IsValid() && made.isLoaded) yield return SceneManager.UnloadSceneAsync(made);
        }

        [UnityTest]
        public IEnumerator ASceneAPredictedTickUnloadedComesBackAsTheServerUndoesIt()
        {
            made = SceneManager.CreateScene("HeldArena");
            var crate = new GameObject("Crate");
            SceneManager.MoveGameObjectToScene(crate, made);
            crate.transform.position = new Vector3(1, 2, 3);
            var loadsBefore = SceneManager.sceneCount;

            var held = new HeldScenes<int>();
            const int root = 7;
            // Tick 12, predicted: the root went (a restart this machine guessed); the server has tick 10
            held.Hold(root, made, 12);
            bool rootBack = false;
            Scene restored = default, gone = default;
            void Settle(uint verified) =>
                held.Settle(false, verified, r => r == root && rootBack, (r, scene) => restored = scene, scene => gone = scene);
            Settle(10);
            Assert.IsTrue(held.Contains(made), "a replacement root cannot claim this copy while the old root may return");
            Assert.AreEqual(1, held.Count, "the scene waits for the server's tick 12");
            Assert.IsTrue(made.isLoaded, "the copy stays loaded while it waits");
            yield return null;

            // The server's tick 11 didn't go so: the rollback has the root again, before the server has tick 12
            rootBack = true;
            Settle(11);
            Assert.IsFalse(held.Contains(made));
            Assert.AreEqual(0, held.Count);
            Assert.AreEqual(made, restored, "the same copy is the root's again");
            Assert.IsFalse(gone.IsValid(), "nothing was unloaded");
            yield return null;
            Assert.IsTrue(made.isLoaded && crate != null && crate.scene == made, "the copy and its objects are where they were");
            Assert.AreEqual(new Vector3(1, 2, 3), crate.transform.position);
            Assert.AreEqual(loadsBefore, SceneManager.sceneCount, "no other copy was loaded");
        }

        [UnityTest]
        public IEnumerator ASceneAPredictedTickUnloadedGoesAsTheServerHasThatTick()
        {
            made = SceneManager.CreateScene("HeldLevel");
            var held = new HeldScenes<int>();
            held.Hold(3, made, 20);
            Scene restored = default, gone = default;
            void Settle(uint verified, bool ended = false) =>
                held.Settle(ended, verified, r => false, (r, scene) => restored = scene, scene => gone = scene);
            Settle(19);
            Assert.AreEqual(1, held.Count);
            Settle(20);
            Assert.IsFalse(held.Contains(made));
            Assert.AreEqual(0, held.Count);
            Assert.AreEqual(made, gone, "the server confirmed it: it goes");
            Assert.IsFalse(restored.IsValid());
            yield return SceneManager.UnloadSceneAsync(made);

            // A scene another unloaded meanwhile (a scene loaded alone) is forgotten; a match that ends lets the rest go
            var other = SceneManager.CreateScene("HeldOther");
            held.Hold(4, other, 30);
            held.Forget(other);
            Assert.AreEqual(0, held.Count);
            made = SceneManager.CreateScene("HeldEnded");
            held.Hold(5, made, 40);
            Settle(0, ended: true);
            Assert.AreEqual(made, gone, "the match ended: the held scene goes");
            yield return SceneManager.UnloadSceneAsync(other);
        }
    }
}
