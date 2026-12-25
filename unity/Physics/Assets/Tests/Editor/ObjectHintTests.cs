// The editor's hint of what the simulation takes of an object (PurrNet.Cheetah.Editor.PurrObjectHints):
// the model the Inspector and Hierarchy marks draw, word for
// word. Of objects of the physics scene and its prefab as the build baked them (Library/Purr/objects.json), and of
// objects made here, which no build has read, as their types alone say: purr's own answer of each kind of component
// (`purr unity --kinds`). An object changed since the build, or one whose path names two, is answered by its types.

using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;

namespace Yard.EditorTests
{
    public class ObjectHintTests
    {
        const string Scene = "Assets/Scenes/Physics.unity";

        // What purr says of a kind, as the hint shows it after the component's name and its word
        const string Placed = "the object's position in the match, if the object is in the simulation";
        const string Box = "a box on this object's PurrRigidbody or one above it, or static without one";
        const string Sphere = "a sphere on this object's PurrRigidbody or one above it, or static without one";
        const string Body = "a physics body in the match (Box3D), with its Mass, drag and gravity";
        const string Controller = "a character that code moves with Move: an upright capsule with its slope limit, " +
                                  "step offset and skin width";
        const string Mesh = "a mesh exported by the editor. Convex: a hull on this object's PurrRigidbody or one " +
                            "above it, or static without one. Not Convex: static, with no PurrRigidbody above it";
        const string UnitysBody = "Unity's own physics, which isn't in the match, nor are the colliders on this " +
                                  "object and under it. Use PurrRigidbody for the match";
        const string NoMesh = "a MeshCollider with no Mesh, so it's left out of the simulation. Give it a mesh, or " +
                              "remove it";

        [OneTimeSetUp]
        public void TheSceneIsOpenAndWhatTheHintSaysIsRead()
        {
            // The run that built the game before these tests wrote the record: a project that has none is built here
            if (!File.Exists(Path.Combine(PurrSettings.ProjectFolder, "Library/Purr/objects.json")))
            {
                Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            }
            Assert.IsTrue(PurrObjectHints.Load(120), "purr answers what the bake does with each kind of component");
            Assert.IsTrue(PurrObjectHints.RecordKnown, "the build's record of each object is read");
            EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
        }

        [OneTimeTearDown]
        public void TheSceneIsLeftUnsaved()
        {
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        }

        static GameObject Find(string name)
        {
            var found = EditorSceneManager.GetActiveScene().GetRootGameObjects().Where(go => go.name == name).ToList();
            Assert.AreEqual(1, found.Count, $"one {name} in the scene");
            return found[0];
        }

        static void AreLines(PurrObjectHint hint, params string[] lines)
        {
            Assert.AreEqual(string.Join("\n", lines), string.Join("\n", hint.rows.Select(r => r.Line)), "the hint's lines:\n" + hint);
        }

        [Test]
        public void StartupMarksAgreeWithTheCompiler()
        {
            foreach (var early in PurrObjectHints.StartupKinds.Values)
            {
                var built = PurrObjectHints.LoadedKinds[early.type];
                Assert.AreEqual((built.word, built.read, built.physics, built.keeps),
                    (early.word, early.read, early.physics, early.keeps), early.type);
            }
            foreach (var kind in PurrObjectHints.LoadedKinds.Values)
                if (kind.word == "simulated") Assert.IsTrue(PurrObjectHints.StartupKinds.ContainsKey(kind.type), kind.type);
        }

        [Test]
        public void HeadersStayMarkedBeforeTheToolchainAndFirstFrame()
        {
            var sphere = new GameObject("Sphere");
            try
            {
                var collider = sphere.AddComponent<SphereCollider>();
                var body = sphere.AddComponent<PurrRigidbody>();
                var renderer = sphere.AddComponent<MeshRenderer>();
                var hint = PurrObjectHints.Of(sphere, PurrObjectHints.StartupKinds);
                foreach (var part in new Component[] { sphere.transform, collider, body })
                {
                    var badge = PurrObjectHintsGUI.Badge(hint, part);
                    Assert.AreEqual(PurrHintWord.Simulated, badge.word);
                    Assert.AreEqual("Included in the simulation", PurrObjectHintsGUI.BadgeContent(badge).tooltip);
                }
                Assert.IsNull(PurrObjectHintsGUI.Badge(hint, renderer));
            }
            finally
            {
                Object.DestroyImmediate(sphere);
            }

            foreach (var name in new[] { "Coin", "Floor", "Statue", "Crate", "TrapCrate" })
            {
                var go = Find(name);
                var early = PurrObjectHints.Of(go, PurrObjectHints.StartupKinds);
                var built = PurrObjectHints.Of(go);
                foreach (var part in go.GetComponents<Component>())
                    Assert.AreEqual(PurrObjectHintsGUI.Badge(built, part)?.word, PurrObjectHintsGUI.Badge(early, part)?.word, part.ToString());
            }
        }

        // A PurrRigidbody with a BoxCollider and a MeshRenderer: the scene's TrapCrate as the build baked it, given a mesh
        // here, which the bake doesn't read, so the build's record is still of it
        [Test]
        public void ABodyWithABoxAndARenderer()
        {
            var crate = Find("TrapCrate");
            crate.AddComponent<MeshFilter>();
            crate.AddComponent<MeshRenderer>();
            try
            {
                var hint = PurrObjectHintsGUI.Made(crate);
                Assert.AreEqual(PurrHintWord.Simulated, PurrObjectHintsGUI.Badge(hint, crate.transform).word);
                Assert.AreEqual(Box, PurrObjectHintsGUI.Badge(hint, crate.GetComponent<BoxCollider>()).detail);
                Assert.AreEqual(Body, PurrObjectHintsGUI.Badge(hint, crate.GetComponent<PurrRigidbody>()).detail);
                Assert.IsNull(PurrObjectHintsGUI.Badge(hint, crate.GetComponent<MeshRenderer>()));
                Assert.IsNull(PurrObjectHintsGUI.Badge(hint, crate.GetComponent<MeshFilter>()));
                Assert.IsTrue(hint.fromBuild, "the build's record is of it: " + hint);
                Assert.AreEqual(PurrHintEntity.Yes, hint.entity);
                Assert.AreEqual("An entity of the match: its PurrRigidbody", hint.entityLine);
                AreLines(hint,
                    "Transform (Simulated): " + Placed,
                    "BoxCollider (Simulated): " + Box,
                    "PurrRigidbody (Simulated): " + Body,
                    "MeshFilter (Unity's)",
                    "MeshRenderer (Unity's)");
                Assert.AreEqual("Simulated: Transform, BoxCollider, PurrRigidbody · Unity's: MeshFilter, MeshRenderer", hint.summary);
                Assert.IsTrue(hint.shown && hint.marked && !hint.notTaken);
            }
            finally
            {
                Object.DestroyImmediate(crate.GetComponent<MeshRenderer>());
                Object.DestroyImmediate(crate.GetComponent<MeshFilter>());
            }
        }

        [Test]
        public void EachColliderHasItsOwnMark()
        {
            var pair = Find("L").GetComponents<BoxCollider>();
            Assert.AreEqual(2, pair.Length);
            var hint = PurrObjectHintsGUI.Made(pair[0].gameObject);
            foreach (var box in pair) Assert.AreSame(box, PurrObjectHintsGUI.Badge(hint, box).source);
            var floor = Find("Floor");
            Assert.IsNull(PurrObjectHintsGUI.Badge(hint, floor.GetComponent<BoxCollider>()));
            Assert.IsNull(PurrObjectHintsGUI.Badge(PurrObjectHintsGUI.Made(floor), floor.transform));
        }

        // A collider with no body: the floor, scenery the build makes a static body that keeps no Transform
        [Test]
        public void AColliderWithNoBody()
        {
            var hint = PurrObjectHints.Of(Find("Floor"));
            Assert.IsTrue(hint.fromBuild, hint.ToString());
            Assert.AreEqual("An entity of the match: its static colliders", hint.entityLine);
            AreLines(hint,
                "Transform (Unity's): the match doesn't move this object. It is static scenery",
                "BoxCollider (Simulated): " + Box);
            Assert.AreEqual("Simulated: BoxCollider · Unity's: Transform", hint.summary);
            Assert.IsTrue(hint.marked && !hint.notTaken);
        }

        // A MeshCollider with no mesh, which has nothing to collide with: not taken, in the build's words at the statue,
        // which is no entity of the match, and is marked amber
        [Test]
        public void AColliderTheSimulationDoesntRead()
        {
            var statue = Find("Statue");
            var hint = PurrObjectHintsGUI.Made(statue);
            var skipped = PurrObjectHintsGUI.Badge(hint, statue.GetComponent<MeshCollider>());
            Assert.AreEqual(PurrHintWord.NotTaken, skipped.word);
            Assert.AreEqual("Not included in the simulation", PurrObjectHintsGUI.BadgeContent(skipped).tooltip);
            Assert.AreEqual(NoMesh, skipped.detail);
            Assert.IsTrue(hint.fromBuild, hint.ToString());
            Assert.AreEqual(PurrHintEntity.No, hint.entity);
            Assert.AreEqual("Not an entity of the match", hint.entityLine);
            AreLines(hint, "Transform (Unity's)", "MeshCollider (Not taken): " + NoMesh);
            Assert.AreEqual("Unity's: Transform · 1 not taken", hint.summary);
            Assert.IsTrue(hint.shown && hint.marked && hint.notTaken);
            StringAssert.Contains("MeshCollider (Not taken)", hint.tooltip, "the mark's tooltip says what");
        }

        // A CharacterController on an object no build has read, from its type alone: simulated, a body of its own that
        // makes the object an entity the match places, as a PurrRigidbody does
        [Test]
        public void ACharacterControllerIsTaken()
        {
            var walker = new GameObject("Walker");
            try
            {
                walker.AddComponent<CharacterController>();
                var hint = PurrObjectHints.Of(walker);
                Assert.IsFalse(hint.fromBuild);
                Assert.AreEqual(PurrHintEntity.Yes, hint.entity);
                Assert.AreEqual("An entity of the match once built: its CharacterController", hint.entityLine);
                AreLines(hint, "Transform (Simulated): " + Placed, "CharacterController (Simulated): " + Controller);
                Assert.AreEqual("Simulated: Transform, CharacterController", hint.summary);
                Assert.IsTrue(hint.marked && !hint.notTaken);
            }
            finally
            {
                Object.DestroyImmediate(walker);
            }
        }

        // A lamp, which the simulation has nothing to say of: no line, no mark
        [Test]
        public void APlainLampShowsNothing()
        {
            var lamp = new GameObject("Lamp");
            try
            {
                lamp.AddComponent<Light>();
                var hint = PurrObjectHints.Of(lamp);
                Assert.IsFalse(hint.shown, hint.ToString());
                Assert.IsFalse(hint.marked);
                Assert.IsNull(hint.summary);
            }
            finally
            {
                Object.DestroyImmediate(lamp);
            }
        }

        // A body made here, which no build has read: an entity once built, by its PurrRigidbody, which the match places
        [Test]
        public void ABodyNoBuildHasRead()
        {
            var made = new GameObject("Made");
            try
            {
                made.AddComponent<SphereCollider>();
                made.AddComponent<PurrRigidbody>();
                var hint = PurrObjectHints.Of(made);
                Assert.IsFalse(hint.fromBuild);
                Assert.AreEqual("An entity of the match once built: its PurrRigidbody", hint.entityLine);
                AreLines(hint, "Transform (Simulated): " + Placed, "SphereCollider (Simulated): " + Sphere, "PurrRigidbody (Simulated): " + Body);
            }
            finally
            {
                Object.DestroyImmediate(made);
            }
        }

        // A Rigidbody of Unity's own, on an object made here: Unity's physics has it and the colliders on it and under
        // it, and the match none of them. Said, and not marked: no entity is made of it, and nothing is lost
        [Test]
        public void ABodyOfUnitysOwnKeepsItsCollidersUnitys()
        {
            var made = new GameObject("Debris");
            var part = new GameObject("Part");
            part.transform.SetParent(made.transform);
            try
            {
                made.AddComponent<SphereCollider>();
                made.AddComponent<Rigidbody>();
                part.AddComponent<BoxCollider>();
                var hint = PurrObjectHints.Of(made);
                Assert.IsFalse(hint.fromBuild);
                Assert.AreEqual(PurrHintEntity.Unknown, hint.entity);
                Assert.IsNull(hint.entityLine);
                AreLines(hint,
                    "SphereCollider (Unity's): uses Unity's physics because of the Rigidbody on this object. Use PurrRigidbody for the match",
                    "Rigidbody (Unity's): " + UnitysBody);
                Assert.IsTrue(hint.shown, "a body the bake reads and leaves Unity's is said");
                Assert.IsFalse(hint.marked);
                AreLines(PurrObjectHints.Of(part), "BoxCollider (Unity's): uses Unity's physics because of the Rigidbody on Debris. Use PurrRigidbody for the match");
            }
            finally
            {
                Object.DestroyImmediate(made);
            }
        }

        // A simulated class: its object is an entity, and the class's fields are the match's
        [Test]
        public void ASimulatedClass()
        {
            var hint = PurrObjectHints.Of(Find("Coin"));
            Assert.IsTrue(hint.fromBuild, hint.ToString());
            Assert.AreEqual("An entity of the match: its simulated class Coin, its static colliders", hint.entityLine);
            AreLines(hint, "Transform (Simulated): " + Placed, "BoxCollider (Simulated): " + Box, "Coin (Simulated): a simulated class. Its fields are in the match");
        }

        // Physics a UnityOnlyPhysics keeps Unity's: said, and no entity; the plain script beside it is Unity's
        [Test]
        public void PhysicsKeptUnitys()
        {
            var hint = PurrObjectHints.Of(Find("Crate"));
            Assert.IsTrue(hint.fromBuild, hint.ToString());
            Assert.AreEqual("Not an entity of the match", hint.entityLine);
            AreLines(hint,
                "Transform (Unity's)",
                "BoxCollider (Unity's): UnityOnlyPhysics on this object",
                "Rigidbody (Unity's): " + UnitysBody,
                "UnityOnlyPhysics (Unity's): keeps Unity's own physics for this object and everything under it",
                "Landing (Unity's): plain C#, not part of the match");
            Assert.IsTrue(hint.shown, "physics the bake reads and leaves Unity's is said");
            Assert.IsFalse(hint.marked, "...and not marked: nothing of it is the match's, and nothing is lost");
        }

        // The prefab's root, as the Project window selects it: an entity, as every prefab's root is
        [Test]
        public void APrefabsRoot()
        {
            var rock = AssetDatabase.LoadAssetAtPath<GameObject>("Assets/Prefabs/Rock.prefab");
            var hint = PurrObjectHints.Of(rock);
            Assert.IsTrue(hint.fromBuild, hint.ToString());
            Assert.AreEqual("An entity of the match: it is a prefab's root, its PurrRigidbody", hint.entityLine);
            AreLines(hint, "Transform (Simulated): " + Placed, "SphereCollider (Simulated): " + Sphere, "PurrRigidbody (Simulated): " + Body);
        }

        // Where the path names two objects (a second Floor beside the first), or the object has kinds the build didn't
        // read of it, the build's record is not used: the types say, and what only the build knows is silence
        [Test]
        public void TwoOfOneNameOrAChangedObjectAreTheTypes()
        {
            var floor = Find("Floor");
            var twin = Object.Instantiate(floor);
            twin.name = "Floor";
            try
            {
                var hint = PurrObjectHints.Of(floor);
                Assert.IsFalse(hint.fromBuild, "a path that names two is the types': " + hint);
                Assert.AreEqual("An entity of the match once built: its colliders", hint.entityLine);
                AreLines(hint, "BoxCollider (Simulated): " + Box);
            }
            finally
            {
                Object.DestroyImmediate(twin);
            }
            var statue = Find("Statue");
            var added = statue.AddComponent<SphereCollider>();
            try
            {
                var hint = PurrObjectHints.Of(statue);
                Assert.IsFalse(hint.fromBuild, "a kind the build didn't read of it: " + hint);
                AreLines(hint, "MeshCollider (Simulated): " + Mesh, "SphereCollider (Simulated): " + Sphere);
            }
            finally
            {
                Object.DestroyImmediate(added);
            }
            Assert.IsTrue(PurrObjectHints.Of(statue).fromBuild, "...and as it was built, the build's again");
        }

        // Both are on unless turned off, in Project Settings > PurrNet Cheetah
        [Test]
        public void TheHintsAreOnByDefault()
        {
            Assert.IsTrue(PurrSettings.instance.hintInInspector);
            Assert.IsTrue(PurrSettings.instance.hintInHierarchy);
        }
    }
}
