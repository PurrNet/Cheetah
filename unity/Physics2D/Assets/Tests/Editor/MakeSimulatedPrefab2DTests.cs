// "Make bodies simulated" of a prefab's 2D bodies and joints (PurrBodies, PurrOverrides): what its variants and those
// placed in scenes changed on them, they changed on the package's too, the body a CompositeCollider2D keeps as well. The
// rest is the 3D project's MakeSimulatedPrefabTests. The prefabs and scenes are made here.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using File = System.IO.File;
using Object = UnityEngine.Object;

namespace Yard2D.EditorTests
{
    public class MakeSimulatedPrefab2DTests
    {
        const string Folder = "Assets/MakeSimulatedPrefabs2D";

        static string At(string name) => $"{Folder}/{name}";

        [SetUp]
        public void AFolder()
        {
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            AssetDatabase.CreateFolder("Assets", "MakeSimulatedPrefabs2D");
        }

        [TearDown]
        public void Gone()
        {
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            AssetDatabase.DeleteAsset(Folder);
        }

        static GameObject Saved(GameObject o)
        {
            var saved = PrefabUtility.SaveAsPrefabAsset(o, At(o.name + ".prefab"));
            Object.DestroyImmediate(o);
            return saved;
        }

        static GameObject Placed(GameObject prefab, string name)
        {
            var placed = (GameObject)PrefabUtility.InstantiatePrefab(prefab);
            placed.name = name;
            return placed;
        }

        static GameObject Prefab(string name) => AssetDatabase.LoadAssetAtPath<GameObject>(At(name + ".prefab"));

        static GameObject Root(string name) => SceneManager.GetActiveScene().GetRootGameObjects().Single(o => o.name == name);

        static void Set(Component c, params (string field, object value)[] values)
        {
            var fields = new SerializedObject(c);
            foreach (var (field, value) in values)
            {
                var p = fields.FindProperty(field);
                if (value is float number) p.floatValue = number;
                else if (value is Object o) p.objectReferenceValue = o;
                else p.intValue = (int)value;
            }
            fields.ApplyModifiedPropertiesWithoutUndo();
        }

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

        static readonly Type[] kinds =
        {
            typeof(Rigidbody2D), typeof(HingeJoint2D), typeof(FixedJoint2D), typeof(DistanceJoint2D), typeof(SpringJoint2D), typeof(SliderJoint2D), typeof(WheelJoint2D), typeof(FrictionJoint2D),
        };

        // Every field the package's takes over, changed by a variant, is what it is on one made without a prefab
        [Test]
        public void EveryFieldAVariantChangedIsKept([ValueSource(nameof(kinds))] Type kind)
        {
            var made = new GameObject("Kind", typeof(Rigidbody2D));
            if (kind != typeof(Rigidbody2D)) made.AddComponent(kind);
            var prefab = Saved(made);
            var variant = Placed(prefab, "Changed");
            Change(variant.GetComponent(kind));
            var alone = Object.Instantiate(variant); // (no prefab's any more)
            Assert.Greater(PurrBodies.MakeSimulated(alone), 0);
            Saved(variant);
            Assert.Greater(PurrBodies.MakeSimulated(prefab), 0);
            AssetDatabase.SaveAssets();

            var twin = Type.GetType($"PurrNet.Cheetah.Purr{kind.Name}, PurrNet.Cheetah.Api", true);
            Assert.IsNull(Prefab("Changed").GetComponent(kind), $"Unity's {kind.Name} is gone");
            Assert.IsEmpty(Others(alone.GetComponent(twin), Prefab("Changed").GetComponent(twin)));
            Assert.IsNotEmpty(Others(alone.GetComponent(twin), Prefab("Kind").GetComponent(twin)), "the prefab has its own");
        }

        // A joint of a placed one that holds to another placed one's body, which a 2D joint saves under a name of its own
        [Test]
        public void APlacedOnesJointHoldsToAnothersBody()
        {
            var crate = Saved(new GameObject("Crate", typeof(Rigidbody2D), typeof(HingeJoint2D)));
            var hook = Placed(crate, "Hook");
            Set(Placed(crate, "Crate").GetComponent<HingeJoint2D>(), ("m_ConnectedRigidBody", hook.GetComponent<Rigidbody2D>()));
            Assert.IsTrue(EditorSceneManager.SaveScene(SceneManager.GetActiveScene(), At("Level.unity")));
            Assert.IsTrue(AssetDatabase.CopyAsset(At("Level.unity"), At("Closed.unity")));
            Assert.Greater(PurrBodies.MakeSimulated(crate), 0);
            AssetDatabase.SaveAssets();
            Assert.AreSame(Root("Hook").GetComponent<PurrRigidbody2D>(), new SerializedObject(Root("Crate").GetComponent<PurrHingeJoint2D>()).FindProperty("m_ConnectedRigidBody").objectReferenceValue);
            EditorSceneManager.OpenScene(At("Closed.unity"));
            Assert.AreSame(Root("Hook").GetComponent<PurrRigidbody2D>(), new SerializedObject(Root("Crate").GetComponent<PurrHingeJoint2D>()).FindProperty("m_ConnectedRigidBody").objectReferenceValue);
        }

        // Unity won't have a CompositeCollider2D's body removed: it stays, and moves nothing by itself on a variant or a
        // placed one either, which had made it a Dynamic one
        [Test]
        public void ACompositesBodyMovesNothingOnAVariantEither()
        {
            static void Has(GameObject o, RigidbodyType2D type, float gravity) => Set(o.GetComponent<Rigidbody2D>(), ("m_BodyType", (int)type), ("m_GravityScale", gravity));
            var made = new GameObject("Merged", typeof(BoxCollider2D), typeof(CompositeCollider2D));
            Has(made, RigidbodyType2D.Kinematic, 1);
            var merged = Saved(made);
            var falling = Placed(merged, "Falling");
            Has(falling, RigidbodyType2D.Dynamic, 0.5f);
            Saved(falling);
            Has(Placed(merged, "Placed"), RigidbodyType2D.Dynamic, 0.25f);
            Assert.IsTrue(EditorSceneManager.SaveScene(SceneManager.GetActiveScene(), At("Level.unity")));
            Assert.IsTrue(AssetDatabase.CopyAsset(At("Level.unity"), At("Closed.unity")));
            string[] files = { At("Falling.prefab"), At("Closed.unity") };
            var before = files.Select(File.ReadAllText).ToArray();

            static void Is(GameObject o, RigidbodyType2D type, float gravity)
            {
                var body = new SerializedObject(o.GetComponent<PurrRigidbody2D>());
                Assert.AreEqual((type, gravity, RigidbodyType2D.Kinematic), ((RigidbodyType2D)body.FindProperty("m_BodyType").intValue, body.FindProperty("m_GravityScale").floatValue, o.GetComponent<Rigidbody2D>().bodyType), o.name);
            }
            Undo.IncrementCurrentGroup();
            Assert.AreEqual(1, PurrBodies.MakeSimulated(merged, true));
            AssetDatabase.SaveAssets();
            Is(Prefab("Merged"), RigidbodyType2D.Kinematic, 1);
            Is(Prefab("Falling"), RigidbodyType2D.Dynamic, 0.5f);
            Is(Root("Placed"), RigidbodyType2D.Dynamic, 0.25f);

            for (var times = 0; times < 2; times++)
            {
                Undo.PerformUndo();
                AssetDatabase.SaveAssets();
                for (var i = 0; i < files.Length; i++) Assert.AreEqual(before[i], File.ReadAllText(files[i]), files[i]);
                var back = Root("Placed").GetComponent<Rigidbody2D>();
                Assert.IsNull(back.GetComponent<PurrRigidbody2D>());
                Assert.AreEqual((RigidbodyType2D.Dynamic, 0.25f), (back.bodyType, back.gravityScale));

                Undo.PerformRedo();
                AssetDatabase.SaveAssets();
                Is(Root("Placed"), RigidbodyType2D.Dynamic, 0.25f);
            }
            EditorSceneManager.OpenScene(At("Closed.unity"));
            Is(Root("Placed"), RigidbodyType2D.Dynamic, 0.25f);
        }
    }
}
