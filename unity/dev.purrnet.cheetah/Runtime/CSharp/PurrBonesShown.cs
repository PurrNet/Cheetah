// Thousands of bones that move are written by Unity's worker threads. A bone is written its place by one call into
// Unity on the main thread, and a crowd of animated characters has more bones than a match has objects: a hundred of
// sixty bones each took 230 to 280 microseconds a frame so, and 85 by a job (Windows, IL2CPP, a Ryzen 7 5800X). Unity gives
// each root object's Transforms to one thread, so characters go to as many threads as there are. As for the objects
// (PurrRunner.Jobs.cs), the job is waited for where the bones are placed, and what runs after sees each in its pose.
//
// A job costs something however few bones it writes, so it is for a frame in which many moved; its array is made once
// that has gone on for some frames, and kept in step as an animator comes or goes, a bone at a time.

#if PURR_UNITY_ANIMATION
using System;
using Unity.Collections;
using Unity.Collections.LowLevel.Unsafe;
using Unity.Jobs.LowLevel.Unsafe;
using UnityEngine;
using UnityEngine.Jobs;

namespace PurrNet.Cheetah.Unity
{
    // The pose a PurrAnimator's bones were last written, as the packet had it, and where a job's array has each bone
    sealed unsafe class PurrPoseKept
    {
        internal byte* At;
        internal long Bytes;
        internal int Owner = -1; // Among the array's animators, or -1
        internal int[] Slots;    // ...and each bone's place in it, -1 for one that isn't there

        internal void Room(long bytes)
        {
            if (Bytes == bytes) return;
            Free();
            At = (byte*)UnsafeUtility.Malloc(bytes, 16, Allocator.Persistent);
            Bytes = bytes;
        }

        void Free()
        {
            if (At != null) UnsafeUtility.Free(At, Allocator.Persistent);
            At = null;
            Bytes = 0;
        }

        ~PurrPoseKept() => Free();
    }

    static unsafe class PurrBonesShown
    {
        // The tests': how many bones have to move for a job to write them, and whether one no faster than the main
        // thread is kept (a busy machine's)
        internal const int Few = 2000;
        internal static int From = Few;
        internal static bool KeepSlow;
        internal static int JobFrames, Builds, Slow; // How many frames a job wrote, and how often its array was made and let go as no faster
        internal static int Holds => count;

        const int Settled = 4, Idle = 120, Long = 512, Adds = 1024;

        static TransformAccessArray access;
        static int count, room;               // The array's bones
        static int* slotOwner, slotBone;      // ...whose each is, and which of its
        static PurrPoseKept[] owners = Array.Empty<PurrPoseKept>();
        static int ownerCount, ownerRoom;
        static byte** nowOf, thenOf;          // By animator: the frame's pose (null: it stands), and the one written
        static int stable, idle, unworthy, waits;

        // Where a pose's bone has what is written
        internal struct Laid
        {
            internal int Size, Position, Rotation, Scale;
        }

        struct WriteBones : IJobParallelForTransform
        {
            [NativeDisableUnsafePtrRestriction] public byte** nowOf, thenOf;
            [NativeDisableUnsafePtrRestriction] public int* slotOwner, slotBone;
            public Laid laid;

            public void Execute(int index, TransformAccess transform)
            {
                var owner = slotOwner[index];
                var now = nowOf[owner];
                if (now == null) return;
                var at = (long)slotBone[index] * laid.Size;
                now += at;
                var then = thenOf[owner] + at;
                var went = Went(now, then, laid);
                var grew = !Same12(now + laid.Scale, then + laid.Scale);
                if (!went && !grew) return;
                *(Vector3*)(then + laid.Position) = *(Vector3*)(now + laid.Position);
                *(Quaternion*)(then + laid.Rotation) = *(Quaternion*)(now + laid.Rotation);
                *(Vector3*)(then + laid.Scale) = *(Vector3*)(now + laid.Scale);
                if (!transform.isValid) return;
                if (went) transform.SetLocalPositionAndRotation(*(Vector3*)(now + laid.Position), *(Quaternion*)(now + laid.Rotation));
                if (grew) transform.localScale = *(Vector3*)(now + laid.Scale);
            }
        }

        static bool Same12(byte* a, byte* b) => *(ulong*)a == *(ulong*)b && ((uint*)a)[2] == ((uint*)b)[2];

        static bool Went(byte* now, byte* then, in Laid laid) => !Same12(now + laid.Position, then + laid.Position)
            || *(ulong*)(now + laid.Rotation) != *(ulong*)(then + laid.Rotation)
            || *(ulong*)(now + laid.Rotation + 8) != *(ulong*)(then + laid.Rotation + 8);

        static PurrPoseKept KeptOf(PurrAnimator a) => a.Pose as PurrPoseKept;

        // Whether the animator's bones were last written this very pose
        internal static bool Stands(PurrAnimator a, byte* pose, int bones, in Laid laid)
        {
            var kept = KeptOf(a);
            var bytes = (long)bones * laid.Size;
            return a.PosePrimed && kept != null && kept.Bytes == bytes && UnsafeUtility.MemCmp(pose, kept.At, bytes) == 0;
        }

        // The bones that differ from what was last written of them, by the main thread
        internal static void Write(PurrAnimator a, Transform[] bones, byte* pose, int n, in Laid laid)
        {
            var kept = KeptOf(a);
            if (kept == null) a.Pose = kept = new PurrPoseKept();
            var bytes = (long)n * laid.Size;
            var primed = a.PosePrimed && kept.Bytes == bytes;
            kept.Room(bytes);
            var then = kept.At;
            int size = laid.Size, position = laid.Position, rotation = laid.Rotation, scale = laid.Scale;
            for (var b = 0; b < n; b++, pose += size, then += size)
            {
                // (Fields, not a copy by Unity's MemCpy: a call into it costs a tenth of a bone's write)
                float* p = (float*)(pose + position), q = (float*)(pose + rotation), s = (float*)(pose + scale);
                uint* wasP = (uint*)(then + position), wasQ = (uint*)(then + rotation), wasS = (uint*)(then + scale);
                uint* nowP = (uint*)p, nowQ = (uint*)q, nowS = (uint*)s;
                var went = !primed || wasP[0] != nowP[0] || wasP[1] != nowP[1] || wasP[2] != nowP[2]
                    || wasQ[0] != nowQ[0] || wasQ[1] != nowQ[1] || wasQ[2] != nowQ[2] || wasQ[3] != nowQ[3];
                var grew = !primed || wasS[0] != nowS[0] || wasS[1] != nowS[1] || wasS[2] != nowS[2];
                if (!went && !grew) continue;
                var t = bones[b];
                var there = t != null;
                if (went)
                {
                    *(Vector3*)wasP = *(Vector3*)p;
                    *(Quaternion*)wasQ = *(Quaternion*)q;
                    if (there) t.SetLocalPositionAndRotation(*(Vector3*)p, *(Quaternion*)q);
                }
                if (grew)
                {
                    *(Vector3*)wasS = *(Vector3*)s;
                    if (there) t.localScale = *(Vector3*)s;
                }
            }
            // What else a bone's pose has, if ever anything, for Stands
            if (size != 40) UnsafeUtility.MemCpy(kept.At, pose - bytes, bytes);
            a.PosePrimed = true;
        }

        // An animator whose pose is another than the one written, and that pose in the frame's packet
        internal struct Moving
        {
            internal PurrAnimator Of;
            internal byte* Pose;
            internal int Bones;
        }

        // The frame's animators that move, by a job where they have enough bones
        internal static void Write(Moving[] moving, int n, in Laid laid)
        {
            int bones = 0, held = 0;
            for (var i = 0; i < n; i++)
            {
                if (!moving[i].Of.PosePrimed) continue; // (Written whole, by the main thread)
                bones += moving[i].Bones;
                if (KeptOf(moving[i].Of).Owner >= 0) held += moving[i].Bones;
            }
            if (waits > 0) waits--;
            var many = bones >= From && JobsUtility.JobWorkerCount > 0;
            stable = many ? stable + 1 : 0;
            // An array of none has each animator that moves put in it below
            var adds = count > 0 || (many && stable >= Settled && waits == 0);
            if (adds && count == 0) Builds++;
            var byJob = count > 0 && held >= From && held >= count / 4;
            if (count > 0 && !many && ++idle > Idle) Clear();
            if (many) idle = 0;

            if (byJob)
            {
                for (var i = 0; i < n; i++)
                {
                    var kept = KeptOf(moving[i].Of);
                    if (moving[i].Of.PosePrimed && kept.Owner >= 0) nowOf[kept.Owner] = moving[i].Pose;
                }
                var started = System.Diagnostics.Stopwatch.GetTimestamp();
                new WriteBones { nowOf = nowOf, thenOf = thenOf, slotOwner = slotOwner, slotBone = slotBone, laid = laid }.Schedule(access).Complete();
                var took = System.Diagnostics.Stopwatch.GetTimestamp() - started;
                UnsafeUtility.MemClear(nowOf, (long)ownerCount * sizeof(byte*));
                JobFrames++;
                // Held against 0.06 microseconds a bone, less than the main thread's write is: every character under
                // one root object is one thread's, and a busy machine has none to spare
                unworthy = took * 50_000_000L > held * 3L * System.Diagnostics.Stopwatch.Frequency ? unworthy + 1 : 0;
            }
            var left = count == 0 ? int.MaxValue : Adds;
            for (var i = 0; i < n; i++)
            {
                var a = moving[i].Of;
                if (byJob && a.PosePrimed && KeptOf(a).Owner >= 0) continue;
                Write(a, a.Bones, moving[i].Pose, moving[i].Bones, laid);
                if (!adds || left <= 0 || KeptOf(a).Owner >= 0) continue;
                Add(KeptOf(a), a.Bones);
                left -= moving[i].Bones;
            }
            if (unworthy < 3 || KeepSlow) return;
            Clear();
            waits = Long;
            Slow++;
        }

        static void Add(PurrPoseKept kept, Transform[] bones)
        {
            if (!access.isCreated) access = new TransformAccessArray(System.Math.Max(bones.Length, 256));
            if (room < count + bones.Length)
            {
                var more = System.Math.Max(count + bones.Length, room * 2);
                slotOwner = (int*)Grown(slotOwner, (long)count * sizeof(int), (long)more * sizeof(int));
                slotBone = (int*)Grown(slotBone, (long)count * sizeof(int), (long)more * sizeof(int));
                room = more;
            }
            if (ownerRoom == ownerCount)
            {
                var more = System.Math.Max(16, ownerRoom * 2);
                nowOf = (byte**)Grown(nowOf, (long)ownerCount * sizeof(byte*), (long)more * sizeof(byte*));
                thenOf = (byte**)Grown(thenOf, (long)ownerCount * sizeof(byte*), (long)more * sizeof(byte*));
                Array.Resize(ref owners, more);
                ownerRoom = more;
            }
            if (kept.Slots == null || kept.Slots.Length != bones.Length) kept.Slots = new int[bones.Length];
            for (var b = 0; b < bones.Length; b++)
            {
                kept.Slots[b] = -1;
                if (bones[b] == null) continue;
                access.Add(bones[b]);
                slotOwner[count] = ownerCount;
                slotBone[count] = b;
                kept.Slots[b] = count++;
            }
            kept.Owner = ownerCount;
            owners[ownerCount] = kept;
            nowOf[ownerCount] = null;
            thenOf[ownerCount++] = kept.At;
        }

        static void* Grown(void* was, long used, long bytes)
        {
            var to = UnsafeUtility.Malloc(bytes, 16, Allocator.Persistent);
            if (was == null) return to;
            UnsafeUtility.MemCpy(to, was, used);
            UnsafeUtility.Free(was, Allocator.Persistent);
            return to;
        }

        // An animator's bones aren't its own to show any more: out of the array, the last in each one's place
        internal static void Release(PurrAnimator a)
        {
            var kept = KeptOf(a);
            if (kept == null || kept.Owner < 0) return;
            for (var b = 0; b < kept.Slots.Length; b++)
            {
                var at = kept.Slots[b];
                if (at < 0) continue;
                kept.Slots[b] = -1;
                access.RemoveAtSwapBack(at);
                var last = --count;
                if (at == last) continue;
                slotOwner[at] = slotOwner[last];
                slotBone[at] = slotBone[last];
                owners[slotOwner[at]].Slots[slotBone[at]] = at;
            }
            var mine = kept.Owner;
            kept.Owner = -1;
            var end = --ownerCount;
            if (mine != end)
            {
                var moved = owners[mine] = owners[end];
                moved.Owner = mine;
                nowOf[mine] = nowOf[end];
                thenOf[mine] = thenOf[end];
                foreach (var slot in moved.Slots)
                    if (slot >= 0) slotOwner[slot] = mine;
            }
            owners[end] = null;
            if (ownerCount == 0) Clear();
        }

        // The array let go: what was written stays kept by each animator
        internal static void Clear()
        {
            for (var i = 0; i < ownerCount; i++)
            {
                owners[i].Owner = -1;
                owners[i] = null;
            }
            count = ownerCount = room = ownerRoom = 0;
            stable = idle = unworthy = 0;
            if (access.isCreated) access.Dispose();
            if (slotOwner != null) UnsafeUtility.Free(slotOwner, Allocator.Persistent);
            if (slotBone != null) UnsafeUtility.Free(slotBone, Allocator.Persistent);
            if (nowOf != null) UnsafeUtility.Free(nowOf, Allocator.Persistent);
            if (thenOf != null) UnsafeUtility.Free(thenOf, Allocator.Persistent);
            slotOwner = slotBone = null;
            nowOf = thenOf = null;
        }
    }
}
#endif
