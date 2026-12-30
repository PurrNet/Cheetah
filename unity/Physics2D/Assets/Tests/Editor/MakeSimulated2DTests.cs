// "Make bodies simulated" (PurrBodies.MakeSimulated) of a body whose colliders a CompositeCollider2D merges: Unity requires
// a Rigidbody2D of a composite and won't have it removed, so it stays, beside the PurrRigidbody2D that has the object, and
// nothing is left for the developer to do. The rest of the converter is the 3D project's MakeSimulatedTests.

using System.Collections.Generic;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;
using PurrRigidbody2D = PurrNet.Cheetah.PurrRigidbody2D;

namespace Yard2D.EditorTests
{
    public class MakeSimulated2DTests
    {
        readonly List<GameObject> made = new List<GameObject>();

        [OneTimeSetUp]
        public void TheHintsAreRead() => Assert.IsTrue(PurrObjectHints.Load(120), "purr answers what the bake does with each kind of component");

        [TearDown]
        public void Gone()
        {
            foreach (var o in made)
                if (o != null) Object.DestroyImmediate(o);
            made.Clear();
        }

        GameObject Merged(RigidbodyType2D type)
        {
            var o = new GameObject("Merged" + type);
            made.Add(o);
            var box = o.AddComponent<BoxCollider2D>();
            o.AddComponent<CompositeCollider2D>();
#if UNITY_2023_1_OR_NEWER
            box.compositeOperation = Collider2D.CompositeOperation.Merge;
#else
            box.usedByComposite = true;
#endif
            var body = o.GetComponent<Rigidbody2D>();
            body.bodyType = type;
            body.gravityScale = 0.5f;
            if (type == RigidbodyType2D.Dynamic) body.mass = 7;
            return o;
        }

        static string Row(GameObject o) => PurrObjectHints.Of(o).rows.Where(row => row.component == "Rigidbody2D").Select(row => $"{row.word}: {row.detail}").Single();

        const string OnlyForIt = "Unity: only here because CompositeCollider2D requires it. The match doesn't use it";

        [Test]
        public void ADynamicOneIsThePackagesAndUnitysStaysForItsComposite()
        {
            var o = Merged(RigidbodyType2D.Dynamic);
            StringAssert.Contains("Use PurrRigidbody2D for the match", Row(o), "before, it is Unity's");
            Assert.AreEqual(1, PurrBodies.MakeSimulated(o));
            LogAssert.NoUnexpectedReceived();
            var body = o.GetComponent<PurrRigidbody2D>();
            Assert.IsNotNull(body, "it has a PurrRigidbody2D");
            Assert.AreEqual((RigidbodyType2D.Dynamic, 7f, 0.5f), (body.bodyType, body.mass, body.gravityScale), "with Unity's values");
            Assert.AreEqual(RigidbodyType2D.Kinematic, o.GetComponent<Rigidbody2D>().bodyType, "Unity's moves nothing by itself now");
            Assert.AreEqual(OnlyForIt, Row(o));
            Assert.AreEqual(0, PurrBodies.MakeSimulated(o), "again, there is nothing of Unity's left to make");
        }

        [Test]
        public void AKinematicOneIsToo()
        {
            var o = Merged(RigidbodyType2D.Kinematic);
            Assert.AreEqual(1, PurrBodies.MakeSimulated(o));
            LogAssert.NoUnexpectedReceived();
            Assert.AreEqual(RigidbodyType2D.Kinematic, o.GetComponent<PurrRigidbody2D>().bodyType);
            Assert.AreEqual(OnlyForIt, Row(o));
        }

        [Test]
        public void AStaticOneIsSceneryAsItIs()
        {
            var o = Merged(RigidbodyType2D.Static);
            Assert.AreEqual(0, PurrBodies.MakeSimulated(o));
            Assert.IsNull(o.GetComponent<PurrRigidbody2D>());
            Assert.AreEqual(OnlyForIt, Row(o));
        }

        [Test]
        public void UndoBringsItBack()
        {
            var o = Merged(RigidbodyType2D.Dynamic);
            Undo.IncrementCurrentGroup();
            Assert.AreEqual(1, PurrBodies.MakeSimulated(o, true));
            Undo.PerformUndo();
            Assert.IsNull(o.GetComponent<PurrRigidbody2D>());
            Assert.AreEqual((RigidbodyType2D.Dynamic, 7f), (o.GetComponent<Rigidbody2D>().bodyType, o.GetComponent<Rigidbody2D>().mass));
        }
    }
}
