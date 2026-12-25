// Classes under classes and an interface, in the editor: the bake
// refuses an object with two classes that implement an interface the code reaches entities through, said at the
// prefab and naming the object and both; and a field typed by an interface, which Unity doesn't save, is saved in the
// field the post-processor gives the class, which the Inspector shows as the interface's and fills only with an
// object that has a class that implements it. What the match does with them is BarracksTests' (PlayMode).

using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class KinTests
    {
        [Test]
        public void TwoClassesThatImplementAnInterfaceOnOneObjectFailTheBuild()
        {
            // A Barrel and a Soldier on one object: Unity lets an object have both, and a call through IHittable would
            // run one of them, the first in the Inspector's order, which the simulation doesn't keep
            const string path = "Assets/Both.prefab";
            var root = new GameObject("Both");
            var post = new GameObject("Post");
            post.transform.SetParent(root.transform, false);
            Assert.IsNotNull(post.AddComponent<Barrel>());
            Assert.IsNotNull(post.AddComponent<Soldier>(), "Unity lets an object have a Barrel and a Soldier");
            try
            {
                PrefabUtility.SaveAsPrefabAsset(root, path);
                // The object it was saved from goes: the build is of the open scene as the editor shows it, where
                // this one would be refused as well
                Object.DestroyImmediate(root);
                root = null;
                LogAssert.Expect(LogType.Error, new Regex(@"^purr: Assets/Both\.prefab: error: Post \(""Post""\) has Identities\.Barrel and Identities\.Soldier, which both implement Identities\.IHittable"));
                Assert.IsFalse(PurrBuild.Now(), "an object with two classes that implement IHittable fails the build");
                var error = PurrBuild.Messages.FirstOrDefault(m => m.error);
                Assert.AreEqual(path, error.file, error.text);
                StringAssert.Contains("can't tell which one to use", error.text, "the message says why");
                StringAssert.Contains("Move one to another object", error.text, "...and how to fix it");
            }
            finally
            {
                if (root != null) Object.DestroyImmediate(root);
                AssetDatabase.DeleteAsset(path);
            }
            Assert.IsTrue(PurrBuild.Now(), "without it, it builds again: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        [Test]
        public void AFieldTypedByAnInterfaceIsSavedInTheFieldThePostProcessorGave()
        {
            var sergeant = new GameObject("Sergeant").AddComponent<Sergeant>();
            try
            {
                var saved = new SerializedObject(sergeant);
                Assert.IsNull(saved.FindProperty("mark"), "Unity doesn't save a field typed by an interface");
                var mark = saved.FindProperty("<mark>k__BackingField");
                Assert.IsNotNull(mark, "the post-processor gave the class a field it does");
                Assert.AreEqual(SerializedPropertyType.ObjectReference, mark.propertyType);
                var targets = saved.FindProperty("<targets>k__BackingField");
                Assert.IsTrue(targets != null && targets.isArray, "...and a list of them for a list");
                var field = typeof(Sergeant).GetField("<mark>k__BackingField", BindingFlags.Instance | BindingFlags.NonPublic);
                Assert.AreEqual(typeof(SimulatedIdentity), field.FieldType);
                Assert.AreEqual(typeof(IHittable), field.GetCustomAttribute<IdentityThroughAttribute>()?.Interface, "...marked with the interface, for the Inspector");
                Assert.IsNull(typeof(Sergeant).GetField("<squad>k__BackingField", BindingFlags.Instance | BindingFlags.NonPublic), "a field typed by a class is Unity's own as it is");
            }
            finally
            {
                Object.DestroyImmediate(sergeant.gameObject);
            }
        }

        [Test]
        public void TheInspectorsFieldOfAnInterfaceTakesTheClassThatImplementsIt()
        {
            var barrel = new GameObject("Barrel").AddComponent<Barrel>();
            var medic = new GameObject("Medic").AddComponent<Medic>();
            var sergeant = new GameObject("Sergeant").AddComponent<Sergeant>();
            try
            {
                Assert.AreSame(barrel, PurrThroughDrawer.Accept(barrel, typeof(IHittable)), "the class that implements it");
                Assert.AreSame(barrel, PurrThroughDrawer.Accept(barrel.gameObject, typeof(IHittable)), "...a GameObject dragged onto it, as that class on it");
                Assert.AreSame(barrel, PurrThroughDrawer.Accept(barrel.transform, typeof(IHittable)), "...and another component of its object");
                Assert.AreSame(medic, PurrThroughDrawer.Accept(medic.gameObject, typeof(IHittable)), "...a class under one that implements it");
                Assert.IsNull(PurrThroughDrawer.Accept(sergeant.gameObject, typeof(IHittable)), "an object with none is refused");
                Assert.IsNull(PurrThroughDrawer.Accept(sergeant, typeof(IHittable)), "...and a class that doesn't implement it");
                Assert.IsNull(PurrThroughDrawer.Accept(null, typeof(IHittable)), "...and nothing is nothing");
            }
            finally
            {
                Object.DestroyImmediate(barrel.gameObject);
                Object.DestroyImmediate(medic.gameObject);
                Object.DestroyImmediate(sergeant.gameObject);
            }
        }
    }
}
