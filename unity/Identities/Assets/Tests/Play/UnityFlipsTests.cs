// Unity's own transforms under ones with a scale below zero, with no match in the test: what the lowering of a simulated
// class's `transform` takes as its measure. Each object of a chain is turned, placed and scaled at random, some of its
// scales below zero, and each member is held to the rule this file writes out: a rotation in the world is the
// localRotations of the chain, each turned about by the signs of the scales above it (never by their sizes).

using System.Collections.Generic;
using NUnit.Framework;
using UnityEngine;

namespace Identities.Tests
{
    public class UnityFlipsTests
    {
        readonly List<GameObject> made = new List<GameObject>();
        System.Random random;

        [TearDown]
        public void Clean()
        {
            foreach (var o in made)
                if (o != null) Object.DestroyImmediate(o);
            made.Clear();
        }

        // ---- The rule ----

        static float Sign(float x) => x < 0 ? -1 : 1;
        static Vector3 Signs(Vector3 s) => new Vector3(Sign(s.x), Sign(s.y), Sign(s.z));

        // A rotation seen through scales of these signs
        static Quaternion Seen(Vector3 scale, Quaternion q)
        {
            var s = Signs(scale);
            return new Quaternion(q.x * s.y * s.z, q.y * s.x * s.z, q.z * s.x * s.y, q.w);
        }

        // The rotation in the world of what has `local` under `above`
        static Quaternion World(Transform above, Quaternion local)
        {
            for (var up = above; up != null; up = up.parent) local = up.localRotation * Seen(up.localScale, local);
            return local;
        }

        // The localRotation that gives an object under `above` the rotation `q` in the world
        static Quaternion Local(Transform above, Quaternion q)
        {
            if (above == null) return q;
            return Seen(above.localScale, Quaternion.Inverse(above.localRotation) * Local(above.parent, q));
        }

        // The axes what is above an object flips for it, by its signs
        static Vector3 Flips(Transform t)
        {
            var flips = Vector3.one;
            for (var up = t.parent; up != null; up = up.parent) flips = Vector3.Scale(flips, Signs(up.localScale));
            return flips;
        }

        // ---- Holding Unity to it ----

        static void Same(string what, Vector3 unity, Vector3 rule) =>
            Assert.Less((unity - rule).magnitude / Mathf.Max(1, rule.magnitude), 0.001f, what + ": Unity's " + unity.ToString("F4") + ", by the rule " + rule.ToString("F4"));

        static void Same(string what, Quaternion unity, Quaternion rule) =>
            Assert.Less(1 - Mathf.Abs(Quaternion.Dot(unity.normalized, rule.normalized)), 0.00001f, what + ": Unity's " + unity.ToString("F4") + ", by the rule " + rule.ToString("F4"));

        float Next(float from, float to) => from + (float)random.NextDouble() * (to - from);
        Vector3 Point() => new Vector3(Next(-3, 3), Next(-3, 3), Next(-3, 3));
        Quaternion Turn() => Quaternion.Euler(Next(-180, 180), Next(-80, 80), Next(-180, 180));

        // Even, even with some below zero, and uneven with some below zero
        Vector3 Scale(int kind)
        {
            float size = Next(0.5f, 2);
            var scale = kind == 2 ? new Vector3(size, Next(0.5f, 2), Next(0.5f, 2)) : new Vector3(size, size, size);
            return kind == 0 ? scale : Vector3.Scale(scale, new Vector3(random.Next(2) * 2 - 1, random.Next(2) * 2 - 1, random.Next(2) * 2 - 1));
        }

        Transform Chain(int deep, int kind)
        {
            Transform at = null;
            for (int i = 0; i < deep; i++)
            {
                var o = new GameObject("Link " + i);
                made.Add(o);
                o.transform.SetParent(at, false);
                o.transform.localPosition = Point();
                o.transform.localRotation = Turn();
                o.transform.localScale = Scale(kind);
                at = o.transform;
            }
            return at;
        }

        void Members(Transform t)
        {
            var v = Point();
            var matrix = t.localToWorldMatrix;
            var q = World(t.parent, t.localRotation);
            var flips = Flips(t);
            Same("rotation", t.rotation, q);
            Same("right", t.right, q * Vector3.right);
            Same("up", t.up, q * Vector3.up);
            Same("forward", t.forward, q * Vector3.forward);
            Same("TransformDirection", t.TransformDirection(v), q * Vector3.Scale(flips, v));
            Same("InverseTransformDirection", t.InverseTransformDirection(v), Vector3.Scale(flips, Quaternion.Inverse(q) * v));
            Same("TransformVector", t.TransformVector(v), matrix.MultiplyVector(v));
            Same("InverseTransformVector", t.InverseTransformVector(v), matrix.inverse.MultiplyVector(v));
            Same("TransformPoint", t.TransformPoint(v), matrix.MultiplyPoint3x4(v));
            Same("lossyScale", t.lossyScale, new Vector3(Vector3.Dot(q * Vector3.right, matrix.GetColumn(0)), Vector3.Dot(q * Vector3.up, matrix.GetColumn(1)), Vector3.Dot(q * Vector3.forward, matrix.GetColumn(2))));

            // What changes it, each from where it was
            var place = t.localPosition;
            var turned = t.localRotation;
            void Back() { t.localPosition = place; t.localRotation = turned; }

            var to = Turn();
            t.rotation = to;
            Same("rotation set", t.localRotation, Local(t.parent, to));
            Back();
            t.SetPositionAndRotation(v, to);
            Same("SetPositionAndRotation", t.localRotation, Local(t.parent, to));
            Same("SetPositionAndRotation's place", t.position, v);
            Back();
            t.eulerAngles = to.eulerAngles;
            Same("eulerAngles set", t.localRotation, Local(t.parent, to));
            Back();
            t.forward = v;
            Same("forward set", t.localRotation, Local(t.parent, Quaternion.LookRotation(v)));
            Back();
            t.right = v;
            Same("right set", t.localRotation, Local(t.parent, Quaternion.FromToRotation(Vector3.right, v)));
            Back();
            t.LookAt(v);
            Same("LookAt", t.localRotation, Local(t.parent, Quaternion.LookRotation(v - t.position)));
            Back();
            var from = t.position;
            t.Translate(v);
            Same("Translate", t.position - from, q * Vector3.Scale(flips, v));
            Back();
            t.Translate(v, t.root);
            Same("Translate along another", t.position - from, t.root.TransformDirection(v));
            Back();
            t.Rotate(20, 30, 40, Space.World);
            Same("Rotate in the world", t.localRotation, Local(t.parent, Quaternion.Euler(20, 30, 40) * q));
            Back();
            t.Rotate(20, 30, 40);
            Same("Rotate", t.localRotation, turned * Quaternion.Euler(20, 30, 40));
            Back();
            t.Rotate(v, 40);
            Same("Rotate about its own axis", t.localRotation, turned * Quaternion.AngleAxis(40 * flips.x * flips.y * flips.z, v));
            Back();
            t.Rotate(v, 40, Space.World);
            Same("Rotate about an axis of the world", t.localRotation, Local(t.parent, Quaternion.AngleAxis(40, v) * q));
            Back();
            t.RotateAround(Vector3.one, v, 40);
            Same("RotateAround", t.localRotation, Local(t.parent, Quaternion.AngleAxis(40, v) * q));
            Back();
        }

        // Its place in the world kept under another
        void Moved(Transform t, Transform under)
        {
            var at = t.position;
            var turned = t.rotation;
            var size = t.lossyScale;
            t.SetParent(under);
            Same("SetParent's place", t.position, at);
            Same("SetParent's rotation", t.localRotation, Local(under, turned));
            Same("SetParent's scale", t.lossyScale, size);
        }

        [Test]
        public void MembersOfAChainOfScales([Values(0, 1, 2)] int kind)
        {
            random = new System.Random(217);
            for (int i = 0; i < 60; i++)
                foreach (int deep in new[] { 1, 2, 3 })
                    Members(Chain(deep, kind));
            for (int i = 0; i < 60; i++)
            {
                Moved(Chain(1, kind), Chain(2, kind));
                Moved(Chain(3, kind), null);
            }
        }

        // The everyday one: a gun held at 20 degrees by a character turned around
        [Test]
        public void AGunHeldByACharacterTurnedAround()
        {
            var character = new GameObject("Character").transform;
            made.Add(character.gameObject);
            character.localScale = new Vector3(-1, 1, 1);
            var gun = new GameObject("Gun").transform;
            made.Add(gun.gameObject);
            gun.SetParent(character, false);
            gun.localRotation = Quaternion.Euler(0, 0, 20);
            Assert.AreEqual(340, gun.eulerAngles.z, 0.01f);
            Same("right", gun.right, new Vector3(0.9397f, -0.342f, 0));
            Same("TransformDirection", gun.TransformDirection(Vector3.right), new Vector3(-0.9397f, 0.342f, 0));
        }
    }
}
