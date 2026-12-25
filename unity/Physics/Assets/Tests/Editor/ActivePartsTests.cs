// What the runner says as the simulation turns off an object whose collider, or one under it, is in the body of a
// PurrRigidbody above it (PurrRunner.Active.cs, PartsOff): the simulation keeps that collider in the body while the object
// is off, where Unity takes it out. Said once for each object, with what to write; an object
// whose colliders are its own body's, a body's own object, or one under a Rigidbody of Unity's own, which is no body of
// the match's, is said nothing of. The build says the same of an object saved off (compiler/cli/unity_active.inc,
// active_part). The 2D project has the same for a PurrRigidbody2D (Yard2D.EditorTests.ActivePartsTests).

using System.Collections.Generic;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.TestTools;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;

namespace Yard.EditorTests
{
    public class ActivePartsTests
    {
        readonly List<GameObject> made = new List<GameObject>();

        [TearDown]
        public void Gone()
        {
            foreach (var o in made)
                if (o != null) Object.DestroyImmediate(o);
            made.Clear();
        }

        GameObject Make(string name, GameObject parent = null)
        {
            var o = new GameObject(name);
            made.Add(o);
            if (parent != null) o.transform.SetParent(parent.transform, false);
            return o;
        }

        [Test]
        public void AnObjectTurnedOffWithACollidersInABodyAboveIsSaidOnce()
        {
            var runner = Make("Runner").AddComponent<PurrRunner>();
            // Cart's PurrRigidbody, with Lid's collider, Pin's under Shelf, and Crate with a PurrRigidbody of its own; and
            // Debris, a Rigidbody of Unity's own, with Chip's collider under it
            var cart = Make("Cart");
            cart.AddComponent<PurrRigidbody>();
            cart.AddComponent<BoxCollider>();
            var lid = Make("Lid", cart);
            lid.AddComponent<BoxCollider>();
            var shelf = Make("Shelf", cart);
            Make("Pin", shelf).AddComponent<BoxCollider>();
            var crate = Make("Crate", cart);
            crate.AddComponent<PurrRigidbody>();
            crate.AddComponent<BoxCollider>();
            var debris = Make("Debris");
            debris.AddComponent<Rigidbody>();
            var chip = Make("Chip", debris);
            chip.AddComponent<BoxCollider>();

            LogAssert.Expect(LogType.Warning, new Regex(@"^Purr: Lid's Collider stays part of Cart's PurrRigidbody while Lid is off, so it still collides\. " +
                @"To stop that, also turn the collider off in simulated code with `GetComponent<Collider>\(\)\.enabled = false;`\.$"));
            runner.PartsOff(lid);
            runner.PartsOff(lid);
            LogAssert.Expect(LogType.Warning, new Regex(@"^Purr: Pin's Collider stays part of Cart's PurrRigidbody while Shelf is off, "));
            runner.PartsOff(shelf);
            runner.PartsOff(crate);
            runner.PartsOff(cart);
            runner.PartsOff(chip);
            LogAssert.NoUnexpectedReceived();
        }
    }
}
