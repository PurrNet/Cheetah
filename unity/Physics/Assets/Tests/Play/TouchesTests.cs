// The Touches scene, played in Unity (Assets/Editor/TouchesSetup.cs makes it): a crate's
// [On, Local] OnTouchedLocal(Touched t) is plain C# that Unity's runner calls as this machine hears the crate land, with
// what it landed on as Unity's own GameObject and the colliders as Unity's own: the ledge's second BoxCollider, which
// the bake made a part (BoxCollider_2), found by the bake's order; and null where the touch could be either of two, a
// part beside another part or an entity of two colliders. The scene is not in Build Settings (the match starts in the
// Physics scene), so it is opened by its path, which an editor does and a player doesn't: these are an editor's tests.
// And a reader the runner calls (PurrTypes.Data) that asks for a type the packet doesn't carry, as the touch's once
// did: the packet isn't written again under it (PurrRunner.Reading); and a handler that asks for one, which has the
// packet written again at once, while the frame's events stay as they were sent (PurrRunner.HeardPacket).

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public class TouchesTests
    {
        const string Scene = "Assets/Scenes/Touches.unity";

        PurrRunner runner;
        GameObject shelf, rack, plinth;
        Thud shelfCrate, rackCrate, plinthCrate;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            shelf = GameObject.Find("Shelf");
            rack = GameObject.Find("Rack");
            plinth = GameObject.Find("Plinth");
            shelfCrate = GameObject.Find("ShelfCrate").GetComponent<Thud>();
            rackCrate = GameObject.Find("RackCrate").GetComponent<Thud>();
            plinthCrate = GameObject.Find("PlinthCrate").GetComponent<Thud>();
            Assert.IsNotNull(shelf, "the Touches scene has the Shelf (Assets/Editor/TouchesSetup.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            // Thud's two more [On, Local] methods of the test's own, said before the game starts as the post-processor
            // says a class's; they do nothing until a test asks them to
            IdentityWeave.Heard<Events.Touched>(typeof(Thud), nameof(AsksForAComponent), false, AsksForAComponent);
            IdentityWeave.Heard<Events.Touched>(typeof(Thud), nameof(KeepsWhatItHeard), false, KeepsWhatItHeard);
            asking = false;
            asked = null;
            heardAfter.Clear();
            // As Play does for a scene with simulated classes (PurrIdentities.RunnerForOpenScenes)
            Runners.Make();
            runner = current = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(shelf) && Shown(rack) && Shown(plinth) && Shown(shelfCrate.gameObject), 30, "the match to show the ledges and the crates");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            asking = false;
            current = null;
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        // Each crate falls onto its ledge, and its [On, Local] hears it as plain C#: the ledge's GameObject, the crate's
        // own BoxCollider, and the ledge's collider it landed on where one is that collider alone
        [UnityTest]
        public IEnumerator ALocalHandlerIsHandedTheObjectsAndCollidersThisMachineShows()
        {
            var crates = new[] { shelfCrate, rackCrate, plinthCrate };
            Assert.IsTrue(crates.All(c => c.thuds == 0), "no crate has landed before the match runs");
            yield return Until(() => crates.All(c => c.thuds > 0), 20, "each crate to land on its ledge");

            foreach (var (crate, ledge) in new[] { (shelfCrate, shelf), (rackCrate, rack), (plinthCrate, plinth) })
            {
                Assert.AreSame(ledge, crate.shownOn, $"{crate.name} landed on {ledge.name}, which `t.other` is, Unity's own GameObject");
                Assert.AreSame(crate.GetComponent<BoxCollider>(), crate.ownCollider, $"{crate.name}'s `t.thisCollider` is its own BoxCollider");
            }
            // The Shelf's second BoxCollider is a part of its own (BoxCollider_2), the Shelf's only one: the bake's
            // order, the colliders after the first of their kind, says which collider shows it
            var shelfs = shelf.GetComponents<BoxCollider>();
            Assert.AreEqual(2, shelfs.Length);
            Assert.AreSame(shelfs[1], shelfCrate.shownCollider, "the ShelfCrate landed on the Shelf's second BoxCollider, which `t.collider` is");
            // The Rack's second is a part beside the third's, and the packet doesn't say which of the two came first
            Assert.IsNull(rackCrate.shownCollider, "the Rack has two parts of no object's, and `t.collider` is neither rather than a guess");
            // The Plinth's BoxCollider and SphereCollider are both its entity's, and the touch says the entity
            Assert.IsNull(plinthCrate.shownCollider, "the Plinth's entity has two colliders, and `t.collider` is neither rather than a guess");
        }

        // What a reader of the test's own read: the type it asked for, which the packet in hand didn't carry, and
        // whether the packet carried it as the reader went on
        struct Asked
        {
            public string name;
            public bool carried;
        }

        // A reader of the event `name` (as PurrTouches reads the physics' events) that asks for the first component the
        // packet in hand doesn't carry, as the touch's part lookup once did (RowOf), while it holds the event's bytes
        static unsafe void AskWhileReading(string name)
        {
            PurrTypes.Data<Asked>(name, (bytes, packet, reading, had) =>
            {
                var types = reading.schema.types;
                for (var t = 0; t < types.Length; t++)
                {
                    if (types[t].kind != "component" || reading.Reads(types[t].name)) continue;
                    reading.RowOf(t, 0);
                    return new Asked { name = types[t].name, carried = reading.Reads(types[t].name) };
                }
                return default;
            });
        }

        // The packet isn't written again while a reader holds its bytes, which would leave them in memory it no longer
        // owns: what the reader asks for is read from the next frame's (PurrRunner.Reading)
        [UnityTest]
        public IEnumerator AReaderAskingForATypeIsNotHandedAPacketWrittenAgainUnderIt()
        {
            var heard = new List<Asked>();
            Action<Asked> hear = heard.Add;
            AskWhileReading("Box3D.Touched");
            runner.On(hear);
            try
            {
                yield return Until(() => heard.Any(a => a.name != null), 20, "a crate to land, read by the test's reader while the packet lacks a component");
            }
            finally
            {
                runner.Off(hear);
            }
            var asked = heard.First(a => a.name != null);
            Assert.IsFalse(asked.carried, $"the packet was written again with {asked.name} under the reader that asked for it, which held its bytes");
            yield return Until(() => runner.Reads(asked.name), 5, $"the next frame's packet to carry {asked.name}");
        }

        // Thud's [On, Local] methods of a touch beyond its own, run after it on each crate: the first asks for a component
        // the packet doesn't carry, as a plain GetComponent's or HasComponent's first ask does (RowOf), which has the
        // packet written again at once; the second keeps what it was handed, after the ask
        static PurrRunner current;
        static bool asking, askedCarried;
        static string asked;
        static readonly Dictionary<Thud, GameObject> heardAfter = new Dictionary<Thud, GameObject>();

        static void AsksForAComponent(SimulatedIdentity one, Events.Touched t)
        {
            if (!asking || asked != null || current == null) return;
            // The parts, which the Shelf and the Rack have, so the packet written with them is laid out otherwise
            var types = current.schema.types;
            var ask = current.Reads("Box3D.Part") ? -1 : current.schema.TypeIndex("Box3D.Part");
            for (var i = 0; ask < 0 && i < types.Length; i++)
            {
                if (types[i].kind == "component" && !current.Reads(types[i].name)) ask = i;
            }
            if (ask < 0) return;
            current.RowOf(ask, 0);
            asked = types[ask].name;
            askedCarried = current.Reads(asked);
        }

        static void KeepsWhatItHeard(SimulatedIdentity one, Events.Touched t)
        {
            if (asked != null && one is Thud thud && !heardAfter.ContainsKey(thud)) heardAfter[thud] = t.other;
        }

        // A handler's first read of a type has the packet written again at once, and the frame's events go on as they
        // were sent: the event in hand to its next method, and the next events to theirs (PurrRunner.HeardPacket)
        [UnityTest]
        public IEnumerator AHandlerThatHasThePacketWrittenAgainLeavesTheFramesEventsAsSent()
        {
            var crates = new[] { (shelfCrate, shelf), (rackCrate, rack), (plinthCrate, plinth) };
            asking = true;
            yield return Until(() => crates.All(c => heardAfter.ContainsKey(c.Item1)), 20, "each crate's touch heard after a handler's ask");
            Assert.IsNotNull(asked, "a handler asked for a component the packet didn't carry");
            Assert.IsTrue(askedCarried, $"the handler's first read of {asked} had it at once: the packet was written again with it");
            foreach (var (crate, ledge) in crates)
            {
                Assert.AreSame(ledge, heardAfter[crate], $"{crate.name}'s touch, heard after the ask, is the one sent: it landed on {ledge.name}");
            }
        }
    }
}
#endif
