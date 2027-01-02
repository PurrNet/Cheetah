// The bones of a crowd of PurrAnimators, which a job of Unity's writes (PurrBonesShown): the poses are the test's own,
// no match, so each bone's place is known to the bit. Sixty characters of 48 bones are 2,880, over the 2,000 a job is for.

using System;
using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using Unity.Jobs.LowLevel.Unsafe;
using UnityEngine;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public unsafe class BonesByAJobTests
    {
        const int Each = 48, Floats = 10;
        static readonly PurrBonesShown.Laid laid = new PurrBonesShown.Laid { Size = Floats * 4, Position = 0, Rotation = 12, Scale = 28 };

        sealed class Character
        {
            public PurrAnimator Of;
            public Transform[] Bones = new Transform[Each];
            public float[] Pose = new float[Each * Floats];
            public int Number;
            public float Time;
        }

        readonly List<Character> all = new List<Character>();
        int made;

        [SetUp]
        public void Fresh()
        {
            PurrBonesShown.Clear();
            PurrBonesShown.From = PurrBonesShown.Few;
            PurrBonesShown.KeepSlow = true; // (This machine's worker threads may be busy with other programs)
            made = 0;
        }

        [TearDown]
        public void Gone()
        {
            foreach (var c in all) Object.DestroyImmediate(c.Of.gameObject);
            all.Clear();
            Assert.AreEqual(0, PurrBonesShown.Holds, "nothing is kept of those that are gone");
            PurrBonesShown.From = PurrBonesShown.Few;
            PurrBonesShown.KeepSlow = false;
        }

        // Limbs of six on a spine
        void Come(int count)
        {
            for (var i = 0; i < count; i++)
            {
                var c = new Character { Number = made++ };
                var o = new GameObject("Character " + c.Number);
                for (var b = 0; b < Each; b++)
                {
                    var t = c.Bones[b] = new GameObject("Bone " + b).transform;
                    t.SetParent(b == 0 ? o.transform : b % 6 == 0 ? c.Bones[0] : c.Bones[b - 1], false);
                }
                c.Of = o.AddComponent<PurrAnimator>();
                c.Of.Bones = c.Bones;
                all.Add(c);
                Pose(c, 0);
            }
        }

        void Go(int at)
        {
            Object.DestroyImmediate(all[at].Of.gameObject);
            all.RemoveAt(at);
        }

        // A pose no other character, bone or time has
        static void Pose(Character c, float time)
        {
            c.Time = time;
            for (var b = 0; b < Each; b++)
            {
                var at = b * Floats;
                var turn = Quaternion.Euler(time * 7 % 90, b, c.Number % 90);
                (c.Pose[at], c.Pose[at + 1], c.Pose[at + 2]) = (c.Number, b + time * 0.01f, time);
                (c.Pose[at + 3], c.Pose[at + 4], c.Pose[at + 5], c.Pose[at + 6]) = (turn.x, turn.y, turn.z, turn.w);
                (c.Pose[at + 7], c.Pose[at + 8], c.Pose[at + 9]) = (1, 1 + b * 0.01f, 1 + time * 0.001f);
            }
        }

        // What PurrAnimatorsShown does each frame, and how long it took in microseconds. The poses are somewhere else
        // every time, as a packet's are
        double Show()
        {
            var bytes = new float[all.Count * Each * Floats];
            for (var i = 0; i < all.Count; i++) Array.Copy(all[i].Pose, 0, bytes, i * Each * Floats, Each * Floats);
            var moving = new PurrBonesShown.Moving[all.Count];
            fixed (float* poses = bytes)
            {
                var started = System.Diagnostics.Stopwatch.GetTimestamp();
                var n = 0;
                for (var i = 0; i < all.Count; i++)
                {
                    var pose = (byte*)(poses + i * Each * Floats);
                    if (!PurrBonesShown.Stands(all[i].Of, pose, Each, laid)) moving[n++] = new PurrBonesShown.Moving { Of = all[i].Of, Pose = pose, Bones = Each };
                }
                PurrBonesShown.Write(moving, n, laid);
                return (System.Diagnostics.Stopwatch.GetTimestamp() - started) * 1e6 / System.Diagnostics.Stopwatch.Frequency;
            }
        }

        void Move(float time, Func<Character, bool> which = null)
        {
            foreach (var c in all)
                if (which == null || which(c)) Pose(c, time);
        }

        void EachIsInItsPose(string when)
        {
            foreach (var c in all)
            {
                for (var b = 0; b < Each; b++)
                {
                    var t = c.Bones[b];
                    if (t == null) continue;
                    var at = b * Floats;
                    var (p, s) = (t.localPosition, t.localScale);
                    if (p.x != c.Pose[at] || p.y != c.Pose[at + 1] || p.z != c.Pose[at + 2] || s.y != c.Pose[at + 8] || s.z != c.Pose[at + 9])
                        Assert.Fail($"{when}: character {c.Number}'s bone {b} is at {p:F4} of scale {s:F4}, its pose at ({c.Pose[at]}, {c.Pose[at + 1]}, {c.Pose[at + 2]}) of time {c.Time}");
                    var turn = Quaternion.Dot(t.localRotation, new Quaternion(c.Pose[at + 3], c.Pose[at + 4], c.Pose[at + 5], c.Pose[at + 6]));
                    if (Mathf.Abs(turn) < 0.99999f) Assert.Fail($"{when}: character {c.Number}'s bone {b} is turned otherwise than its pose");
                }
            }
        }

        static void NeedsWorkers()
        {
            if (JobsUtility.JobWorkerCount < 1) Assert.Ignore("no worker threads here: the main thread writes every bone");
        }

        [UnityTest]
        public IEnumerator ACrowdsBonesAreWrittenByAJobAsCharactersComeAndGo()
        {
            NeedsWorkers();
            Come(60);
            Show();
            EachIsInItsPose("as they came");
            Assert.AreEqual(0, PurrBonesShown.Holds, "nothing is kept for a job of a crowd that came and stands");
            var (jobs, builds) = (PurrBonesShown.JobFrames, PurrBonesShown.Builds);
            var time = 0;
            for (; time < 20; time++)
            {
                Move(time + 1);
                Show();
                EachIsInItsPose($"frame {time}");
                yield return null;
            }
            Assert.GreaterOrEqual(PurrBonesShown.JobFrames - jobs, 10, "a job wrote the crowd once it had moved for some frames");
            Assert.AreEqual(60 * Each, PurrBonesShown.Holds);
            Assert.AreEqual(builds + 1, PurrBonesShown.Builds);

            // Ones go from the front, the middle and the end, and others come in their place
            foreach (var at in new[] { 0, 30, all.Count - 3 })
            {
                Go(at);
                Assert.AreEqual(all.Count * Each, PurrBonesShown.Holds, "the one that went is out of the array");
                Move(++time);
                Show();
                EachIsInItsPose("as one went");
                Come(1);
                Show();
                EachIsInItsPose("as one came");
                jobs = PurrBonesShown.JobFrames;
                for (var i = 0; i < 2; i++)
                {
                    Move(++time);
                    Show();
                    EachIsInItsPose("after one came");
                }
                Assert.AreEqual(jobs + 2, PurrBonesShown.JobFrames, "the job writes on");
                Assert.AreEqual(all.Count * Each, PurrBonesShown.Holds, "the one that came is in the array once it moves");
                yield return null;
            }

            // A few stand as the rest move
            Move(++time, c => c.Number % 5 != 0);
            Show();
            EachIsInItsPose("as a fifth stands");
            Move(++time);
            Show();
            EachIsInItsPose("as they move again");

            // A bone the game destroyed is passed over
            Object.DestroyImmediate(all[7].Bones[5].gameObject);
            Move(++time);
            Show();
            EachIsInItsPose("with a bone gone");
            Assert.AreEqual(builds + 1, PurrBonesShown.Builds, "the array was kept in step all along, not made again");

            // Few that move are the main thread's, and go on from what the job wrote
            jobs = PurrBonesShown.JobFrames;
            Move(++time, c => c.Number % 10 == 0);
            Show();
            EachIsInItsPose("as a few move");
            Assert.AreEqual(jobs, PurrBonesShown.JobFrames, "a few are no job's");
            for (var i = 0; i < 200; i++) Show();
            Assert.AreEqual(0, PurrBonesShown.Holds, "the array is let go once the crowd has stood for long");
            EachIsInItsPose("as all stand");
            Move(++time);
            Show();
            EachIsInItsPose("as all move at once");
        }

        // A pose that stays is not written: a bone plain C# moved meanwhile stays where that put it
        [Test]
        public void AStandingCharactersBonesAreNotWritten()
        {
            Come(2);
            Show();
            all[0].Bones[3].localPosition = Vector3.one * 50;
            Show();
            Assert.AreEqual(Vector3.one * 50, all[0].Bones[3].localPosition);
            Move(1);
            Show();
            EachIsInItsPose("as they move");
        }

        [UnityTest]
        public IEnumerator WhatACrowdsBonesCost()
        {
            Come(100);
            var costs = new List<double>[3];
            for (var way = 0; way < 3; way++)
            {
                costs[way] = new List<double>();
                PurrBonesShown.Clear();
                PurrBonesShown.From = way == 1 ? PurrBonesShown.Few : int.MaxValue;
                for (var i = 0; i < 80; i++)
                {
                    if (way < 2) Move(way * 100 + i + 1);
                    var cost = Show();
                    if (i >= 20) costs[way].Add(cost);
                    yield return null;
                }
                costs[way].Sort();
            }
            Debug.Log($"[measured] bones: 100 characters of {Each}, the median of 60 frames: moving {costs[0][30]:F1} us by the main thread and {costs[1][30]:F1} by a job, standing {costs[2][30]:F1}");
        }
    }
}
