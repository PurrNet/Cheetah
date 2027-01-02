// "Make bodies simulated" of a prefab's bodies, wheels and joints (PurrBodies, PurrOverrides): what its variants, the
// prefabs that hold it and those placed in scenes changed on them, they changed on the package's too. In scenes that are
// open and in those that aren't, and one Undo brings everybody's back. The same of an Animator's (PurrAnimatorMenu); the
// 2D bodies are the 2D project's MakeSimulated2DTests. The prefabs and scenes are made here.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Directory = System.IO.Directory;
using File = System.IO.File;
using Match = System.Text.RegularExpressions.Match;
using Object = UnityEngine.Object;
using Path = System.IO.Path;

namespace Yard.EditorTests
{
    public class MakeSimulatedPrefabTests
    {
        const string Folder = "Assets/MakeSimulatedPrefabs";

        static string At(string name) => $"{Folder}/{name}";

        [SetUp]
        public void AFolder()
        {
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            AssetDatabase.CreateFolder("Assets", "MakeSimulatedPrefabs");
        }

        [TearDown]
        public void Gone()
        {
            StageUtility.GoToMainStage();
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            AssetDatabase.DeleteAsset(Folder);
        }

        static GameObject Saved(GameObject o)
        {
            var saved = PrefabUtility.SaveAsPrefabAsset(o, At(o.name + ".prefab"));
            Object.DestroyImmediate(o);
            return saved;
        }

        static GameObject Placed(GameObject prefab, string name, Transform parent = null)
        {
            var placed = (GameObject)PrefabUtility.InstantiatePrefab(prefab, parent);
            placed.name = name;
            return placed;
        }

        static GameObject Prefab(string name) => AssetDatabase.LoadAssetAtPath<GameObject>(At(name + ".prefab"));

        // A field of the one component of a type on an object, or under it at `path`
        static SerializedProperty Field<T>(GameObject o, string field, string path = null) where T : Component
        {
            var at = path == null ? o.transform : o.transform.Find(path);
            Assert.IsNotNull(at, $"{o.name} has {path}");
            Assert.AreEqual(1, at.GetComponents<T>().Length, $"{o.name}'s {path ?? "own"} {typeof(T).Name}s");
            return new SerializedObject(at.GetComponent<T>()).FindProperty(field);
        }

        static float Mass(GameObject o, string path = null) => Field<PurrRigidbody>(o, "m_Mass", path).floatValue;
        static float UnitysMass(GameObject o, string path = null) => Field<Rigidbody>(o, "m_Mass", path).floatValue;

        static GameObject Root(string name, Scene? scene = null) => (scene ?? SceneManager.GetActiveScene()).GetRootGameObjects().Single(o => o.name == name);

        // As a person saves in Prefab Mode
        static void Save(PrefabStage stage)
        {
            EditorSceneManager.MarkSceneDirty(stage.scene);
            Assert.AreEqual(true, typeof(PrefabStage).GetMethod("SavePrefab", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(stage, null), "the prefab is saved");
        }

        public enum Way { PrefabMode, Asset, Script, ScriptOnTheAsset }

        static void MakeSimulated(string name, Way way)
        {
            Undo.IncrementCurrentGroup();
            switch (way)
            {
                case Way.PrefabMode:
                    var stage = PrefabStageUtility.OpenPrefab(At(name + ".prefab"));
                    Assert.Greater(PurrBodies.MakeSimulated(stage.prefabContentsRoot, true), 0);
                    Save(stage);
                    break;
                case Way.Asset:
                    Assert.Greater(PurrBodies.MakeSimulated(Prefab(name), true), 0);
                    break;
                case Way.Script:
                    var loaded = PrefabUtility.LoadPrefabContents(At(name + ".prefab"));
                    Assert.Greater(PurrBodies.MakeSimulated(loaded), 0);
                    PrefabUtility.SaveAsPrefabAsset(loaded, At(name + ".prefab"));
                    PrefabUtility.UnloadPrefabContents(loaded);
                    break;
                default:
                    Assert.Greater(PurrBodies.MakeSimulated(Prefab(name)), 0);
                    AssetDatabase.SaveAssets();
                    break;
            }
        }

        // Truck, 5, with a Door hinged to it, and what has it:
        //   BigTruck, a variant, 50; HugeTruck, BigTruck's, which changed its Door alone; PlainTruck, which changed nothing
        //   Convoy, which holds a Truck, First, 70, and a BigTruck, Second, as it is
        //   Level and Closed, scenes of the same: a Truck, 2, a BigTruck, 51, and a Convoy whose Second is 71
        void Trucks()
        {
            var made = new GameObject("Truck");
            made.AddComponent<Rigidbody>().mass = 5;
            var door = new GameObject("Door");
            door.transform.SetParent(made.transform);
            door.AddComponent<Rigidbody>();
            door.AddComponent<HingeJoint>().connectedBody = made.GetComponent<Rigidbody>();
            var truck = Saved(made);

            var big = Placed(truck, "BigTruck");
            big.GetComponent<Rigidbody>().mass = 50;
            big.GetComponent<Rigidbody>().linearDamping = 0.5f;
            big.GetComponent<Rigidbody>().centerOfMass = new Vector3(0, -1, 0);
            var bigTruck = Saved(big);
            var huge = Placed(bigTruck, "HugeTruck");
            huge.transform.Find("Door").GetComponent<Rigidbody>().mass = 60;
            huge.transform.Find("Door").GetComponent<HingeJoint>().breakForce = 600;
            Saved(huge);
            Saved(Placed(truck, "PlainTruck"));
            var convoy = new GameObject("Convoy");
            Placed(truck, "First", convoy.transform).GetComponent<Rigidbody>().mass = 70;
            Placed(bigTruck, "Second", convoy.transform);
            var convoys = Saved(convoy);

            var placed = Placed(truck, "Truck").GetComponent<Rigidbody>();
            placed.mass = 2;
            placed.angularDamping = 0.25f;
            placed.isKinematic = true;
            Placed(bigTruck, "BigTruck").GetComponent<Rigidbody>().mass = 51;
            Placed(convoys, "Convoy").transform.Find("Second").GetComponent<Rigidbody>().mass = 71;
            // Another truck's body holds this one's door
            var holds = new SerializedObject(Placed(truck, "Towed").transform.Find("Door").GetComponent<HingeJoint>());
            holds.FindProperty("m_ConnectedBody").objectReferenceValue = Root("Truck").GetComponent<Rigidbody>();
            holds.ApplyModifiedPropertiesWithoutUndo();
            Assert.IsTrue(EditorSceneManager.SaveScene(SceneManager.GetActiveScene(), At("Level.unity")));
            Assert.IsTrue(AssetDatabase.CopyAsset(At("Level.unity"), At("Closed.unity")));
        }

        static void TheirOwn(string where, GameObject truck, GameObject big, GameObject convoy, GameObject towed, float mass)
        {
            Assert.AreEqual((2f, 0.25f, true), (Mass(truck), Field<PurrRigidbody>(truck, "m_AngularDamping").floatValue, Field<PurrRigidbody>(truck, "m_IsKinematic").boolValue), $"the Truck in {where}");
            Assert.AreEqual(51, Mass(big), $"the BigTruck in {where}");
            Assert.AreEqual(0.5f, Field<PurrRigidbody>(big, "m_LinearDamping").floatValue, $"the BigTruck in {where} has its prefab's damping");
            Assert.AreEqual(70, Mass(convoy, "First"), $"the Convoy's first in {where}");
            Assert.AreEqual(71, Mass(convoy, "Second"), $"the Convoy's second in {where}");
            Assert.AreEqual(mass, Mass(towed), $"the Truck in {where} that changed no mass");
            Assert.AreSame(truck.GetComponent<PurrRigidbody>(), Field<PurrHingeJoint>(towed, "m_ConnectedBody", "Door").objectReferenceValue, $"the door in {where} that holds to another truck");
            Assert.AreSame(big.GetComponent<PurrRigidbody>(), Field<PurrHingeJoint>(big, "m_ConnectedBody", "Door").objectReferenceValue);
        }

        static void InScene(string where, Scene scene, float mass = 5) => TheirOwn(where, Root("Truck", scene), Root("BigTruck", scene), Root("Convoy", scene), Root("Towed", scene), mass);

        [Test]
        public void VariantsAndPlacedOnesKeepTheirOwn([Values] Way way)
        {
            Trucks();
            LogAssert.Expect(LogType.Log, new Regex(@"^Purr: .*BigTruck\.prefab.*: what they changed on Assets/MakeSimulatedPrefabs/Truck\.prefab's components is on the new ones too\. Save Assets/MakeSimulatedPrefabs/Level\.unity, which is open\.$"));
            MakeSimulated("Truck", way);
            LogAssert.NoUnexpectedReceived();

            Assert.AreEqual(5, Mass(Prefab("Truck")));
            var big = Prefab("BigTruck");
            Assert.AreEqual(50, Mass(big));
            Assert.AreEqual(0.5f, Field<PurrRigidbody>(big, "m_LinearDamping").floatValue);
            Assert.AreEqual(new Vector3(0, -1, 0), Field<PurrRigidbody>(big, "m_CenterOfMass").vector3Value);
            Assert.IsFalse(Field<PurrRigidbody>(big, "m_ImplicitCom").boolValue);
            var huge = Prefab("HugeTruck");
            Assert.AreEqual(50, Mass(huge), "BigTruck's, which it didn't change");
            Assert.AreEqual(60, Mass(huge, "Door"));
            Assert.AreEqual(600, Field<PurrHingeJoint>(huge, "m_BreakForce", "Door").floatValue);
            Assert.AreSame(huge.GetComponent<PurrRigidbody>(), Field<PurrHingeJoint>(huge, "m_ConnectedBody", "Door").objectReferenceValue);
            Assert.AreEqual(70, Mass(Prefab("Convoy"), "First"));
            Assert.AreEqual(50, Mass(Prefab("Convoy"), "Second"));
            StageUtility.GoToMainStage();
            InScene("the open scene", SceneManager.GetActiveScene());
            Assert.IsTrue(SceneManager.GetActiveScene().isDirty, "the open scene is to be saved");
            TrucksMass(5.5f); // The prefab changes later on: they keep their own
            InScene("the open scene", SceneManager.GetActiveScene(), 5.5f);

            // Saved and opened again it has them still, as the one that was closed does
            Assert.IsTrue(EditorSceneManager.SaveScene(SceneManager.GetActiveScene()));
            foreach (var level in new[] { "Closed", "Level" })
            {
                InScene(level, EditorSceneManager.OpenScene(At(level + ".unity")), 5.5f);
                LogAssert.NoUnexpectedReceived();
            }

            // What none of them changed follows Truck as it did
            Assert.IsFalse(Field<PurrRigidbody>(big, "m_UseGravity").prefabOverride);
            Assert.IsFalse(Field<PurrRigidbody>(big, "m_Mass", "Door").prefabOverride);
            Assert.IsFalse(Field<PurrRigidbody>(Prefab("PlainTruck"), "m_Mass").prefabOverride);
            TrucksMass(6);
            Assert.AreEqual((6f, 50f, 70f), (Mass(Prefab("PlainTruck")), Mass(Prefab("BigTruck")), Mass(Prefab("Convoy"), "First")));
            InScene("Level", SceneManager.GetActiveScene(), 6);
        }

        // Unity looks by halves for the place of a new change among an instance's, which those of a body destroyed in the
        // asset had out of order: one in four of these lost what it changed as the prefab was saved again
        [Test]
        public void WhatManyBodiesOfOneChangedStaysAsThePrefabChanges([Values] Way way)
        {
            const int count = 30;
            var made = new GameObject("Train");
            for (var i = 0; i < count; i++)
            {
                var wagon = new GameObject("Wagon" + i);
                wagon.transform.SetParent(made.transform);
                wagon.AddComponent<Rigidbody>().mass = 5;
            }
            var train = Placed(Saved(made), "Train");
            for (var i = 0; i < count; i++)
            {
                var wagon = train.transform.Find("Wagon" + i);
                wagon.name = "Coach" + i;
                var body = wagon.GetComponent<Rigidbody>();
                body.mass = 10 + i;
                body.angularDamping = 0.25f;
                body.isKinematic = true;
            }
            Assert.IsTrue(EditorSceneManager.SaveScene(SceneManager.GetActiveScene(), At("Level.unity")));
            Assert.IsTrue(AssetDatabase.CopyAsset(At("Level.unity"), At("Closed.unity")));
            Assert.AreEqual(count / 2, PurrBodies.MakeSimulated(Enumerable.Range(0, count / 2).Select(i => Prefab("Train").transform.Find("Wagon" + i).gameObject).ToList(), true));
            AssetDatabase.SaveAssets();
            MakeSimulated("Train", way);
            StageUtility.GoToMainStage();

            void Have(string where, float damping = 0)
            {
                var root = Root("Train");
                for (var i = 0; i < count; i++)
                {
                    var coach = "Coach" + i;
                    Assert.AreEqual((10f + i, 0.25f, true, damping), (Mass(root, coach), Field<PurrRigidbody>(root, "m_AngularDamping", coach).floatValue,
                        Field<PurrRigidbody>(root, "m_IsKinematic", coach).boolValue, Field<PurrRigidbody>(root, "m_LinearDamping", coach).floatValue), $"{coach} in {where}");
                }
            }
            void Changes(float mass)
            {
                var prefab = PrefabUtility.LoadPrefabContents(At("Train.prefab"));
                foreach (var body in prefab.GetComponentsInChildren<PurrRigidbody>()) Set(body, "m_Mass", mass);
                PrefabUtility.SaveAsPrefabAsset(prefab, At("Train.prefab"));
                PrefabUtility.UnloadPrefabContents(prefab);
            }
            void Set(PurrRigidbody body, string field, float value)
            {
                using var fields = new SerializedObject(body);
                fields.FindProperty(field).floatValue = value;
                fields.ApplyModifiedPropertiesWithoutUndo();
            }
            Have("the open scene");
            Changes(6);
            Have("the open scene, with the prefab changed");
            // ...and what is changed on the new ones, by hand
            foreach (var body in Root("Train").GetComponentsInChildren<PurrRigidbody>()) Set(body, "m_LinearDamping", 0.5f);
            Changes(7);
            Have("the open scene, changed by hand", 0.5f);
            Assert.IsTrue(EditorSceneManager.SaveScene(SceneManager.GetActiveScene()));
            foreach (var (level, damping) in new[] { ("Closed", 0f), ("Level", 0.5f) })
            {
                EditorSceneManager.OpenScene(At(level + ".unity"));
                Have(level, damping);
                Changes(8 + damping);
                Have(level + ", with the prefab changed", damping);
            }
        }

        // Truck.prefab's own mass, changed once it is simulated
        static void TrucksMass(float mass)
        {
            var truck = PrefabUtility.LoadPrefabContents(At("Truck.prefab"));
            var body = new SerializedObject(truck.GetComponent<PurrRigidbody>());
            body.FindProperty("m_Mass").floatValue = mass;
            body.ApplyModifiedPropertiesWithoutUndo();
            PrefabUtility.SaveAsPrefabAsset(truck, At("Truck.prefab"));
            PrefabUtility.UnloadPrefabContents(truck);
        }

        // A variant's bodies made simulated: Truck and what has it stay Unity's, and what has the variant keeps its own
        [Test]
        public void WhatHasAVariantMadeSimulatedKeepsItsOwn([Values] Way way)
        {
            Trucks();
            MakeSimulated("BigTruck", way);
            StageUtility.GoToMainStage();
            Assert.AreEqual(5, UnitysMass(Prefab("Truck")));
            Assert.AreEqual(50, Mass(Prefab("BigTruck")));
            Assert.AreEqual((50f, 60f), (Mass(Prefab("HugeTruck")), Mass(Prefab("HugeTruck"), "Door")));
            Assert.AreEqual((70f, 50f), (UnitysMass(Prefab("Convoy"), "First"), Mass(Prefab("Convoy"), "Second")));
            void InScene(string where)
            {
                Assert.AreEqual((2f, 51f), (UnitysMass(Root("Truck")), Mass(Root("BigTruck"))), where);
                Assert.AreEqual((70f, 71f), (UnitysMass(Root("Convoy"), "First"), Mass(Root("Convoy"), "Second")), where);
                Assert.IsNull(Root("BigTruck").GetComponent<Rigidbody>(), where);
            }
            InScene("the open scene");
            Assert.IsTrue(EditorSceneManager.SaveScene(SceneManager.GetActiveScene()));
            foreach (var level in new[] { "Closed", "Level" })
            {
                EditorSceneManager.OpenScene(At(level + ".unity"));
                InScene(level);
            }
        }

        // One Undo, and each has Unity's again with what it changed: the files that aren't open are as they were to the letter
        [Test]
        public void OneUndoBringsEverybodysBack([Values(Way.PrefabMode, Way.Asset)] Way way)
        {
            Trucks();
            using (var fields = new SerializedObject(Root("Truck").GetComponent<Rigidbody>()))
            {
                fields.FindProperty("m_Interpolate").intValue = (int)RigidbodyInterpolation.Interpolate; // (the package's has no field for it)
                fields.ApplyModifiedPropertiesWithoutUndo();
            }
            Assert.IsTrue(EditorSceneManager.SaveScene(SceneManager.GetActiveScene()));
            var files = new[] { "BigTruck.prefab", "HugeTruck.prefab", "PlainTruck.prefab", "Convoy.prefab", "Closed.unity" };
            var before = files.Select(file => File.ReadAllText(At(file))).ToArray();
            MakeSimulated("Truck", way);
            Assert.AreEqual(50, Mass(Prefab("BigTruck")));
            Assert.AreNotEqual(before[0], File.ReadAllText(At(files[0])));

            for (var times = 0; times < 2; times++)
            {
                Undo.PerformUndo();
                if (way == Way.PrefabMode) Save(PrefabStageUtility.GetCurrentPrefabStage());
                Assert.AreEqual((5f, 50f, 60f, 70f), (UnitysMass(Prefab("Truck")), UnitysMass(Prefab("BigTruck")), UnitysMass(Prefab("HugeTruck"), "Door"), UnitysMass(Prefab("Convoy"), "First")));
                for (var i = 0; i < files.Length; i++) Assert.AreEqual(before[i], File.ReadAllText(At(files[i])), files[i]);
                var level = SceneManager.GetActiveScene();
                Assert.AreEqual((2f, 51f, 71f), (UnitysMass(Root("Truck", level)), UnitysMass(Root("BigTruck", level)), UnitysMass(Root("Convoy", level), "Second")));
                var truck = Root("Truck", level).GetComponent<Rigidbody>();
                Assert.AreEqual((0.25f, true, RigidbodyInterpolation.Interpolate), (truck.angularDamping, truck.isKinematic, truck.interpolation));
                Assert.AreSame(truck, Root("Towed", level).transform.Find("Door").GetComponent<HingeJoint>().connectedBody, "the towed one's door holds to the other truck again");
                Assert.IsNull(Root("Truck", level).GetComponent<PurrRigidbody>());

                Undo.PerformRedo();
                if (way == Way.PrefabMode) Save(PrefabStageUtility.GetCurrentPrefabStage());
                Assert.AreEqual((5f, 50f, 60f, 70f), (Mass(Prefab("Truck")), Mass(Prefab("BigTruck")), Mass(Prefab("HugeTruck"), "Door"), Mass(Prefab("Convoy"), "First")));
                InScene("the open scene", level);
            }
        }

        // A component a variant or a placed one took off stays off, one it added stays Unity's with its values, and one of
        // the package's it had already is the one it has
        [Test]
        public void WhatTheyTookOffOrAddedStays([Values(Way.PrefabMode, Way.Asset)] Way way)
        {
            Trucks();
            var truck = Prefab("Truck");
            var welded = Placed(truck, "Welded");
            Object.DestroyImmediate(welded.transform.Find("Door").GetComponent<HingeJoint>());
            Object.DestroyImmediate(welded.transform.Find("Door").GetComponent<Rigidbody>());
            var box = new GameObject("Box");
            box.transform.SetParent(welded.transform);
            box.AddComponent<Rigidbody>().mass = 9;
            Saved(welded);
            var ours = Placed(truck, "Ours");
            ours.AddComponent<PurrRigidbody>();
            var own = new SerializedObject(ours.GetComponent<PurrRigidbody>());
            own.FindProperty("m_Mass").floatValue = 8;
            own.ApplyModifiedPropertiesWithoutUndo();
            Saved(ours);
            var level = SceneManager.GetActiveScene();
            var bare = Placed(truck, "Bare");
            Object.DestroyImmediate(bare.transform.Find("Door").GetComponent<HingeJoint>());
            Object.DestroyImmediate(bare.transform.Find("Door").GetComponent<Rigidbody>());
            Placed(Prefab("Welded"), "Welded");
            Placed(Prefab("Ours"), "Ours");
            var placed = Placed(truck, "PlacedOurs").AddComponent<PurrRigidbody>();
            own = new SerializedObject(placed);
            own.FindProperty("m_Mass").floatValue = 7;
            own.ApplyModifiedPropertiesWithoutUndo();
            Assert.IsTrue(EditorSceneManager.SaveScene(level, At("Level.unity")));
            Assert.IsTrue(AssetDatabase.DeleteAsset(At("Closed.unity")) && AssetDatabase.CopyAsset(At("Level.unity"), At("Closed.unity")));

            MakeSimulated("Truck", way);
            StageUtility.GoToMainStage();
            void Are(string where, Func<string, GameObject> of)
            {
                foreach (var name in new[] { "Welded", "Bare" })
                {
                    var one = of(name);
                    if (one == null) continue;
                    Assert.AreEqual(5, Mass(one), $"{name} in {where}");
                    Assert.AreEqual(1, one.transform.Find("Door").GetComponents<Component>().Length, $"{name}'s Door in {where} has nothing but its Transform");
                    if (name == "Welded") Assert.AreEqual(9, UnitysMass(one, "Box"), $"in {where}");
                }
                Assert.AreEqual(8, Mass(of("Ours")), $"in {where}");
                Assert.AreEqual(1, Mass(of("Ours"), "Door"), $"in {where}");
                if (of("PlacedOurs") != null) Assert.AreEqual(7, Mass(of("PlacedOurs")), $"in {where}");
            }
            Are("their prefabs", name => Prefab(name));
            Are("the open scene", name => Root(name));
            EditorSceneManager.SaveScene(SceneManager.GetActiveScene());
            foreach (var scene in new[] { "Closed", "Level" })
            {
                EditorSceneManager.OpenScene(At(scene + ".unity"));
                Are(scene, name => Root(name));
            }
        }

        // ...and after the Undo too
        [Test]
        public void WhatAPlacedOneTookOffIsOffAfterTheUndo([Values(Way.PrefabMode, Way.Asset)] Way way)
        {
            Trucks();
            var bare = Placed(Prefab("Truck"), "Bare").transform.Find("Door").gameObject;
            Object.DestroyImmediate(bare.GetComponent<HingeJoint>());
            Object.DestroyImmediate(bare.GetComponent<Rigidbody>());
            MakeSimulated("Truck", way);
            Assert.AreEqual(1, bare.GetComponents<Component>().Length, string.Join(", ", bare.GetComponents<Component>().Select(c => c.GetType().Name)));
            Undo.PerformUndo();
            if (way == Way.PrefabMode) Save(PrefabStageUtility.GetCurrentPrefabStage());
            Assert.AreEqual(1, bare.GetComponents<Component>().Length, string.Join(", ", bare.GetComponents<Component>().Select(c => c.GetType().Name)));
            Assert.AreEqual(5, UnitysMass(bare.transform.parent.gameObject));
        }

        // A joint or a wheel of their own holds to the prefab's body, which is no body of Unity's now
        [Test]
        public void TheirOwnJointsAndWheelsOnItAreSaid()
        {
            Trucks();
            var truck = Prefab("Truck");
            var towing = Placed(truck, "Towing");
            var hook = new GameObject("Hook");
            hook.transform.SetParent(towing.transform);
            hook.AddComponent<Rigidbody>();
            hook.AddComponent<HingeJoint>().connectedBody = towing.GetComponent<Rigidbody>();
            var axle = new GameObject("Axle");
            axle.transform.SetParent(towing.transform);
            var spare = new GameObject("Spare");
            spare.transform.SetParent(axle.transform);
            spare.AddComponent<WheelCollider>();
            towing.AddComponent<FixedJoint>();
            Saved(towing);
            var chain = new GameObject("Chain");
            chain.AddComponent<Rigidbody>();
            Root("Truck").name = "Lorry";
            chain.AddComponent<SpringJoint>().connectedBody = Root("Lorry").GetComponent<Rigidbody>();
            var level = SceneManager.GetActiveScene();
            Assert.IsTrue(EditorSceneManager.SaveScene(level, At("Level.unity")));
            Assert.IsTrue(AssetDatabase.DeleteAsset(At("Closed.unity")) && AssetDatabase.CopyAsset(At("Level.unity"), At("Closed.unity")));

            static string Said(string where, string name, string type, string body, bool connected) =>
                $"Purr: in {At(where)}, {name}'s {type} is Unity's, but {body}'s Rigidbody is a PurrRigidbody now. Open it, use Make Bodies Simulated on {name}" +
                (connected ? $", then set {name}'s Connected Body to {body} again." : ".");
            var said = new List<string>();
            void Hear(string text, string stack, LogType type)
            {
                if (type == LogType.Warning && text.StartsWith("Purr: ")) said.Add(text); // (Unity says too that it gives Towing a Rigidbody for its FixedJoint)
            }
            Application.logMessageReceived += Hear;
            try { MakeSimulated("Truck", Way.PrefabMode); }
            finally { Application.logMessageReceived -= Hear; }
            CollectionAssert.AreEquivalent(new[]
            {
                Said("Towing.prefab", "Hook", "HingeJoint", "Towing", true), Said("Towing.prefab", "Spare", "WheelCollider", "Towing", false), Said("Towing.prefab", "Towing", "FixedJoint", "Towing", false),
                Said("Closed.unity", "Chain", "SpringJoint", "Lorry", true), Said("Level.unity", "Chain", "SpringJoint", "Lorry", true),
            }, said);

            // ...and each holds as it did after the Undo
            Undo.PerformUndo();
            Save(PrefabStageUtility.GetCurrentPrefabStage());
            Assert.AreSame(Prefab("Towing").GetComponent<Rigidbody>(), Prefab("Towing").transform.Find("Hook").GetComponent<HingeJoint>().connectedBody);
            Assert.AreSame(Root("Lorry", level).GetComponent<Rigidbody>(), Root("Chain", level).GetComponent<SpringJoint>().connectedBody);
        }

        // A file nothing can write: what it changed is lost, and that's said. It's as it was, and nothing is left beside it
        [Test]
        public void AFileThatCantBeWrittenIsSaid()
        {
            Trucks();
            File.SetAttributes(At("Closed.unity"), FileAttributes.ReadOnly);
            try { IsSaid("it's read-only"); }
            finally { File.SetAttributes(At("Closed.unity"), FileAttributes.Normal); }
        }

        // (elsewhere a file another program has open can be written)
        [Test, UnityPlatform(RuntimePlatform.WindowsEditor)]
        public void AFileThatIsLockedIsSaid()
        {
            Trucks();
            using (File.Open(At("Closed.unity"), FileMode.Open, FileAccess.Read, FileShare.Read)) IsSaid(".+[^.]");
        }

        // ...and one that another program has open for a moment, as Windows Search does, is written once it's let go
        [Test, UnityPlatform(RuntimePlatform.WindowsEditor)]
        public void AFileThatIsLockedForAMomentIsWritten()
        {
            Trucks();
            string file = At("Closed.unity"), beside = Path.GetFullPath(file) + ".purr.tmp";
            var before = File.ReadAllBytes(file);
            var held = File.Open(file, FileMode.Open, FileAccess.Read, FileShare.Read);
            var other = new Thread(() =>
            {
                for (var waited = 0; waited < 30000 && !File.Exists(beside); waited++) Thread.Sleep(1);
                Thread.Sleep(100);
                held.Dispose();
            });
            other.Start();
            try { MakeSimulated("Truck", Way.PrefabMode); }
            finally { other.Join(); }
            CollectionAssert.AreNotEqual(before, File.ReadAllBytes(file));
            Assert.IsEmpty(Directory.GetFiles(Folder, "*.tmp"));
        }

        static void IsSaid(string why)
        {
            var before = File.ReadAllBytes(At("Closed.unity"));
            LogAssert.Expect(LogType.Warning, new Regex($@"^Purr: Assets/MakeSimulatedPrefabs/Closed\.unity can't be changed: {why}\. What it changed on (?=.*Truck's Rigidbody)(?=.*BigTruck's Rigidbody)(?=.*Door's HingeJoint)[^.]+ isn't on the new ones\. To keep it, undo, fix that and convert again\.$"));
            MakeSimulated("Truck", Way.PrefabMode);
            CollectionAssert.AreEqual(before, File.ReadAllBytes(At("Closed.unity")));
            Assert.IsEmpty(Directory.GetFiles(Folder, "*.tmp"));
            Assert.AreEqual(50, Mass(Prefab("BigTruck")), "the others have theirs");
            StageUtility.GoToMainStage();
            InScene("the open scene", SceneManager.GetActiveScene());
        }

        // A file is replaced by one that is whole, not written over, which an editor that ends in the middle would cut short:
        // who has the old one open still reads all of it
        [Test]
        public void AFileIsReplacedAsAWhole()
        {
            Trucks();
            string[] files = { At("BigTruck.prefab"), At("Closed.unity") };
            var before = files.Select(File.ReadAllBytes).ToArray();
            var open = files.Select(file => new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)).ToArray();
            try
            {
                MakeSimulated("Truck", Way.PrefabMode);
                for (var i = 0; i < files.Length; i++)
                {
                    CollectionAssert.AreNotEqual(before[i], File.ReadAllBytes(files[i]), files[i]);
                    using var read = new MemoryStream();
                    open[i].CopyTo(read);
                    CollectionAssert.AreEqual(before[i], read.ToArray(), files[i]);
                }
            }
            finally
            {
                foreach (var one in open) one.Dispose();
            }
            Assert.IsEmpty(Directory.GetFiles(Folder, "*.tmp"));
        }

        // Line endings of both kinds, a mark of the encoding and letters of any language stay as they are in a file: its lines
        // are all there to the byte, and after the Undo it is what it was
        [Test]
        public void WhatElseIsInAFileStaysToTheByte([Values(Way.PrefabMode, Way.Asset)] Way way)
        {
            Trucks();
            var ours = Placed(Prefab("Truck"), "Ours");
            ours.AddComponent<PurrRigidbody>();
            Saved(ours);
            string[] files = { At("BigTruck.prefab"), At("Convoy.prefab"), At("Ours.prefab"), At("Closed.unity") };
            foreach (var file in files)
            {
                var text = File.ReadAllText(file).Replace("\r\n", "\n").Replace("m_Name: Towed\n", "m_Name: Towed\n    # \u00e9 \u732b\n");
                var parts = text.Split('\n');
                var mixed = string.Concat(parts.Select((part, i) => i == parts.Length - 1 ? part : part + (i % 3 == 0 ? "\n" : "\r\n")));
                File.WriteAllText(file, mixed, new UTF8Encoding(true));
                AssetDatabase.ImportAsset(file);
            }
            var before = files.Select(File.ReadAllBytes).ToArray();
            MakeSimulated("Truck", way);
            for (var i = 0; i < files.Length; i++)
            {
                var now = File.ReadAllBytes(files[i]);
                CollectionAssert.AreNotEqual(before[i], now, files[i]);
                CollectionAssert.AreEqual(new byte[] { 0xEF, 0xBB, 0xBF }, now.Take(3), files[i]);
                var lines = Lines(now);
                var at = 0;
                foreach (var line in Lines(before[i]))
                {
                    if (line.StartsWith("    m_RemovedComponents: []")) continue; // (it has one now)
                    at = lines.IndexOf(line, at) + 1;
                    Assert.Greater(at, 0, $"{files[i]} has its line, ending and all: {line}");
                }
            }
            Assert.AreEqual((50f, 70f), (Mass(Prefab("BigTruck")), Mass(Prefab("Convoy"), "First")));
            Undo.PerformUndo();
            if (way == Way.PrefabMode) Save(PrefabStageUtility.GetCurrentPrefabStage());
            for (var i = 0; i < files.Length; i++) CollectionAssert.AreEqual(before[i], File.ReadAllBytes(files[i]), files[i]);
        }

        // With their endings
        static List<string> Lines(byte[] file) => Regex.Matches(new UTF8Encoding(false, true).GetString(file), "[^\n]*\n|[^\n]+$").Cast<Match>().Select(line => line.Value).ToList();

        // Every value of a component's another, as a person would change it
        static void Change(Component c)
        {
            var fields = new SerializedObject(c);
            var p = fields.GetIterator();
            for (var enter = true; p.NextVisible(enter); enter = true)
            {
                if (p.propertyType == SerializedPropertyType.Float) p.floatValue = p.floatValue > 0 && p.floatValue < 1 ? p.floatValue * 0.5f : 0.25f;
                else if (p.propertyType == SerializedPropertyType.Boolean) p.boolValue = !p.boolValue;
                else if (p.propertyType == SerializedPropertyType.Enum) p.enumValueIndex = p.enumValueIndex == 1 ? 0 : 1;
            }
            Assert.IsTrue(fields.ApplyModifiedPropertiesWithoutUndo());
        }

        // The fields that aren't the same in two components, but what they name
        static List<string> Others(Component a, Component b)
        {
            var others = new List<string>();
            var its = new SerializedObject(b);
            var p = new SerializedObject(a).GetIterator();
            for (var enter = true; p.NextVisible(enter); enter = p.propertyType == SerializedPropertyType.Generic)
            {
                if (p.propertyType != SerializedPropertyType.Generic && p.propertyType != SerializedPropertyType.ObjectReference && !SerializedProperty.DataEquals(p, its.FindProperty(p.propertyPath))) others.Add(p.propertyPath);
            }
            return others;
        }

        static readonly Type[] kinds = { typeof(Rigidbody), typeof(WheelCollider), typeof(HingeJoint), typeof(FixedJoint), typeof(SpringJoint), typeof(CharacterJoint), typeof(ConfigurableJoint) };

        // Every field the package's takes over, changed by a variant, is what it is on one made without a prefab
        [Test]
        public void EveryFieldAVariantChangedIsKept([ValueSource(nameof(kinds))] Type kind)
        {
            var made = new GameObject("Kind");
            made.AddComponent<Rigidbody>();
            if (kind == typeof(WheelCollider)) new GameObject("Under").transform.SetParent(made.transform);
            var on = kind == typeof(WheelCollider) ? made.transform.Find("Under").gameObject : made;
            if (kind != typeof(Rigidbody)) on.AddComponent(kind);
            var prefab = Saved(made);
            var variant = Placed(prefab, "Changed");
            Change(variant.GetComponentInChildren(kind));
            var alone = Object.Instantiate(variant); // (no prefab's any more)
            Assert.Greater(PurrBodies.MakeSimulated(alone), 0);
            Saved(variant);
            MakeSimulated("Kind", Way.PrefabMode);

            var twin = Type.GetType($"PurrNet.Cheetah.Purr{kind.Name}, PurrNet.Cheetah.Api", true);
            Assert.IsNull(Prefab("Changed").GetComponentInChildren(kind), $"Unity's {kind.Name} is gone");
            Assert.IsEmpty(Others(alone.GetComponentInChildren(twin), Prefab("Changed").GetComponentInChildren(twin)));
            Assert.IsNotEmpty(Others(alone.GetComponentInChildren(twin), Prefab("Kind").GetComponentInChildren(twin)), "the prefab has its own");
        }

        // An Animator's menu (PurrAnimatorMenu). The prefab's is on or off, the variant's and the placed one's the other
        [Test]
        public void AVariantsAnimatorKeepsItsOwn([Values] bool on)
        {
            var controllers = new[] { "One", "Two", "Three" }.Select(name => UnityEditor.Animations.AnimatorController.CreateAnimatorControllerAtPath(At(name + ".controller"))).ToArray();
            void Has(GameObject o, int controller, bool moves, bool its)
            {
                var animator = new SerializedObject(o.GetComponent<Animator>());
                animator.FindProperty("m_Controller").objectReferenceValue = controllers[controller];
                animator.FindProperty("m_ApplyRootMotion").boolValue = moves;
                animator.FindProperty("m_Enabled").boolValue = its;
                animator.ApplyModifiedPropertiesWithoutUndo();
            }
            var made = new GameObject("Fighter", typeof(Animator));
            Has(made, 0, false, on);
            var fighter = Saved(made);
            var boss = Placed(fighter, "Boss");
            Has(boss, 1, true, !on);
            Saved(boss);
            Saved(Placed(fighter, "Plain"));
            Has(Placed(fighter, "Placed"), 2, false, !on);
            Assert.IsTrue(EditorSceneManager.SaveScene(SceneManager.GetActiveScene(), At("Level.unity")));
            Assert.IsTrue(AssetDatabase.CopyAsset(At("Level.unity"), At("Closed.unity")));
            var before = File.ReadAllText(At("Boss.prefab"));

            Undo.IncrementCurrentGroup();
            PurrAnimatorMenu.MakeSimulated(fighter.GetComponent<Animator>(), true);
            AssetDatabase.SaveAssets();
            void Is(GameObject o, int controller, bool moves, bool its)
            {
                Assert.AreSame(controllers[controller], Field<PurrAnimator>(o, "m_Controller").objectReferenceValue, o.name);
                Assert.AreEqual(moves, Field<PurrAnimator>(o, "m_ApplyRootMotion").boolValue, o.name);
                Assert.AreEqual(its, o.GetComponent<PurrAnimator>().enabled, $"{o.name}'s PurrAnimator is {(its ? "on" : "off")}");
                Assert.IsFalse(o.TryGetComponent<Animator>(out _), $"{o.name}'s Animator is gone");
            }
            Is(Prefab("Fighter"), 0, false, on);
            Is(Prefab("Boss"), 1, true, !on);
            Is(Prefab("Plain"), 0, false, on);
            Is(Root("Placed"), 2, false, !on);

            Undo.PerformUndo();
            AssetDatabase.SaveAssets();
            Assert.AreEqual(before, File.ReadAllText(At("Boss.prefab")));
            var back = Prefab("Boss").GetComponent<Animator>();
            Assert.AreEqual((!on, true, true), (back.enabled, back.applyRootMotion, back.runtimeAnimatorController == controllers[1]));
            back = Root("Placed").GetComponent<Animator>();
            Assert.AreEqual((!on, false, true), (back.enabled, back.applyRootMotion, back.runtimeAnimatorController == controllers[2]));

            Undo.PerformRedo();
            AssetDatabase.SaveAssets();
            Is(Root("Placed"), 2, false, !on);
            EditorSceneManager.OpenScene(At("Closed.unity"));
            Is(Root("Placed"), 2, false, !on);
        }
    }
}
