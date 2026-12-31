// A crowd that moves is written by Unity's worker threads. An object the simulation
// moved is written its place by one call into Unity on the main thread, a tenth of a microsecond each, which for
// thousands that move every frame is most of what showing them costs. Unity writes Transforms from its job threads
// through a TransformAccessArray: the objects whose only work is that write are kept in one, and a frame in which
// thousands of them moved hands them to a job, waited for inside the placing, so what runs after it sees every
// object where the match has it, as before.
//
// The array costs more to make than a frame of it saves, and a job costs something for every object in it, moved or
// not: so it is made only once some frames were placed without going through every object, used only in a frame
// in which enough of its objects moved, and kept in step with the shown objects through a frame in which an entity
// came or went (an object taken out or put in is a third of a microsecond, where the array made anew is hundreds).

using System;
using Unity.Collections;
using Unity.Collections.LowLevel.Unsafe;
using UnityEngine;
using UnityEngine.Jobs;

namespace PurrNet.Cheetah.Unity
{
    public sealed unsafe partial class PurrRunner
    {
        // Off for the tests' measure to hold the job against the main thread's writes
        internal static bool PlacesByJob = true;
        // A job member placed through the hierarchy or claimed by an animator may no
        // longer qualify even if its entity and Transform stayed in the same rows.
        internal bool RecheckJobViews;
        internal bool ReuseJobPrefix = true;
        internal bool ReuseShiftedRows = true;
        internal bool CheckShiftedRows;
        internal int CheckedShifts;
        internal bool KeepInJob = true;
        internal bool KeepSlowJobs; // On a test's busy machine too, where a job may be no faster than the main thread
        internal bool CheckKeptRows;
        internal int CheckedKeptFrames;
        // How many frames a job wrote objects in, and how many objects the job's array holds now (the tests)
        internal int JobFrames;
        internal int JobHolds => jobValid ? jobCount : 0;
        // ...and the stopwatch's ticks those jobs took, how many times the array was made, and how many times it
        // was let go for being no faster than the main thread (the tests' measure)
        internal long JobTicks;
        internal int JobBuilds, JobSlow;

        // A job is worth scheduling from this many moved objects and a quarter of those it holds (it looks at each
        // one it holds, and a thousand objects are written no faster by a job than by the main thread; measured);
        // the array is made once this many frames were placed without going
        // through every object, twice as many each time one was let go younger than `JobLives` frames, up to
        // `JobLong`; and an object that first moved after it was made is put in it, this many a frame at most
        const int JobFew = 1000, JobSettled = 4, JobLives = 16, JobLong = 512, JobAdds = 512;

        TransformAccessArray jobAccess;     // The objects a job writes, in no order of the packet's
        bool jobValid;                      // ...which are the kept section's rows `jobRows`, while this holds
        PurrEntity[] jobViews = Array.Empty<PurrEntity>(); // Each one's view
        Transform[] jobScratch;             // Their Transforms as the array is made, as many as it holds
        int* jobRows;                       // Each one's row in the Transform section
        int* jobRowsWas;                    // ...and in a carried frame, the row it had in the last frame's
        ulong* jobMask;                     // By the section's row: a job writes it
        int jobRoom, jobMaskRoom, jobCount, jobSection, jobAdded;
        long jobHead;                       // Where the kept section's values start
        int jobStable;                      // The frames placed in a row without going through every object
        int jobNeed = JobSettled, jobBuiltAt, jobUnworthy;

        static readonly global::Unity.Profiling.ProfilerMarker placeWorkers = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Place.Workers");
        static readonly global::Unity.Profiling.ProfilerMarker placeRemaining = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Place.Remaining");

        struct PlaceJob : IJobParallelForTransform
        {
            [NativeDisableUnsafePtrRestriction] public byte* now, then;
            [NativeDisableUnsafePtrRestriction] public int* rows, rowsThen;
            public long stride;
            public int position, rotation, scale;

            // As PlaceRow: what differs from the row kept of its entity is written, and nothing else is asked
            public void Execute(int index, TransformAccess transform)
            {
                var value = now + rows[index] * stride;
                var last = then + rowsThen[index] * stride;
                var went = !Same12(value + position, last + position) || !Same12(value + rotation, last + rotation)
                    || ((uint*)(value + rotation))[3] != ((uint*)(last + rotation))[3];
                var grew = !Same12(value + scale, last + scale);
                if ((!went && !grew) || !transform.isValid) return;
                if (went) transform.SetLocalPositionAndRotation(*(Vector3*)(value + position), *(Quaternion*)(value + rotation));
                if (grew) transform.localScale = *(Vector3*)(value + scale);
            }
        }

        // Stable, fully covered tables have one writer per row. Keep its previous pose
        // here while both rows are hot. A carried table may still need that old row elsewhere.
        struct PoseRow
        {
            public Vector3 position;
            public Quaternion rotation;
            public Vector3 scale;
        }

        struct KeepPoseJob : IJobParallelForTransform
        {
            [NativeDisableUnsafePtrRestriction] public PoseRow* now, then;
            [NativeDisableUnsafePtrRestriction] public int* rows;

            public void Execute(int index, TransformAccess transform)
            {
                var row = rows[index];
                var value = now + row;
                var last = then + row;
                var went = !Same12((byte*)&value->position, (byte*)&last->position)
                    || !Same12((byte*)&value->rotation, (byte*)&last->rotation)
                    || *(uint*)&value->rotation.w != *(uint*)&last->rotation.w;
                var grew = !Same12((byte*)&value->scale, (byte*)&last->scale);
                if (!went && !grew) return;
                *last = *value;
                if (!transform.isValid) return;
                if (went) transform.SetLocalPositionAndRotation(value->position, value->rotation);
                if (grew) transform.localScale = value->scale;
            }
        }

        // An object a job may write: placed by its own row under the parent it has, moved before (where it was is
        // kept for when it is let go), and with nothing of the physics' that a move tells (PlaceRow's long way)
        static bool JobTakes(PurrEntity view)
        {
            return view.Placed && view.PlacedRow && view.Moved && !view.Collides && !view.Collides2D && !view.Posed && view.Stand == null;
        }

        // A quiet frame's moved objects, by a job where enough of them moved: the `n` rows of the Transform section
        // against the values kept of them (`was`, after `head` bytes of their entities), which are the frame's from
        // here on. False where the main thread is to write them all (PlaceMoved).
        bool JobPlaced(int count, int n, uint* rowEntities, byte* was, long head)
        {
            if (!PlacesByJob)
            {
                if (jobValid) JobEnd(true);
                return false;
            }
            if (!jobValid && (jobStable < jobNeed || n < JobFew)) return false;
            // How many moved, by four rows of every 64
            var stride = (long)placeStride;
            int looked = 0, differ = 0;
            for (var from = 5; from < n; from += 16)
            {
                looked++;
                if (!SameBytes(placeValues + from * stride, was + from * stride, stride)) differ++;
            }
            if (looked == 0) return false;
            if (!jobValid)
            {
                if ((long)n * differ / looked < JobFew + n / 4) return false;
                if (global::Unity.Jobs.LowLevel.Unsafe.JobsUtility.JobWorkerCount < 1) return false; // The main thread would run it
                JobBuild(count, n, rowEntities, head);
                if (!jobValid) return false;
            }
            var mine = (int)((long)jobCount * differ / looked);
            if (mine < JobFew + jobCount / 4) return false;

            jobAdded = 0;
            placeWorkers.Begin();
            var full = jobCount == n && differ == looked;
            var keep = full && KeepInJob && placeStride == sizeof(PoseRow) && transformPosition == 0
                && transformRotation == 12 && transformScale == 28;
            var slow = JobRun(placeValues, was, jobRows, mine, keep);
            placeWorkers.End();
            placeRemaining.Begin();
            // Other layouts still need a bulk copy. Partial coverage can skip stationary groups.
            var missed = 0;
            if (!full) missed = PlaceBut(count, n, rowEntities, was);
            else if (!keep) UnsafeUtility.MemCpy(was, placeValues, (long)n * placeStride);
            else if (CheckKeptRows)
            {
                if (UnsafeUtility.MemCmp(was, placeValues, (long)n * placeStride) != 0)
                    throw new InvalidOperationException("The job kept different Transform rows from the packet.");
                CheckedKeptFrames++;
            }
            placeRemaining.End();
            if (slow) JobSlowEnd();
            // Objects that could be a job's and weren't put in it (more than a frame puts in): made again
            else if (jobValid && missed > 256 + jobCount / 4) JobEnd(true);
            return true;
        }

        // The job over the objects of the array: the frame's rows (`now`, by `jobRows`) against the ones kept of
        // their entities (`then`, by `rowsThen`), `mine` of them estimated to differ. True where it was no faster
        // than the main thread's write three frames in a row: the caller lets the array go, once the rows kept are
        // the frame's (JobSlowEnd)
        bool JobRun(byte* now, byte* then, int* rowsThen, int mine, bool keep = false)
        {
            var started = System.Diagnostics.Stopwatch.GetTimestamp();
            if (keep) new KeepPoseJob
            {
                now = (PoseRow*)now, then = (PoseRow*)then, rows = jobRows
            }.Schedule(jobAccess).Complete();
            else new PlaceJob
            {
                now = now, then = then, rows = jobRows, rowsThen = rowsThen, stride = placeStride,
                position = transformPosition, rotation = transformRotation, scale = transformScale,
            }.Schedule(jobAccess).Complete();
            var took = System.Diagnostics.Stopwatch.GetTimestamp() - started;
            JobFrames++;
            JobTicks += took;
            Placings += mine;
            // Held against 0.12 microseconds an object, which the main thread's write is: a job that is no faster
            // (every object under one root is one thread's; a machine with few threads) is let go for long
            if (took * 25_000_000L > mine * 3L * System.Diagnostics.Stopwatch.Frequency) return ++jobUnworthy >= 3 && !KeepSlowJobs;
            jobUnworthy = 0;
            return false;
        }

        void JobSlowEnd()
        {
            JobEnd(false);
            jobNeed = JobLong;
            JobSlow++;
        }

        // The objects of rows `0` to `n` of the Transform section that no job writes, each against the row kept of
        // it (`was`), and those rows kept as the frame's; an object that could be a job's is put in the array. How
        // many could and weren't (more than a frame puts in).
        int PlaceBut(int count, int n, uint* rowEntities, byte* was, bool keep = true)
        {
            var stride = (long)placeStride;
            var missed = 0;
            for (var from = 0; from < n; from += 64)
            {
                var word = jobMask[from >> 6];
                // A carried frame saves the whole section after placement.
                if (!keep && word == ulong.MaxValue) continue;
                var rows = Math.Min(64, n - from);
                var now = placeValues + from * stride;
                var then = was + from * stride;
                if (UnsafeUtility.MemCmp(now, then, rows * stride) == 0) continue;
                for (var k = 0; word != ulong.MaxValue && k < rows; k++)
                {
                    if ((word >> k & 1) != 0) continue;
                    var value = now + k * stride;
                    if (SameBytes(value, then + k * stride, stride)) continue;
                    var e = rowEntities[from + k];
                    if (e >= (uint)count) continue;
                    var view = byRow[e];
                    if (view == null) continue;
                    PlaceRow(view, (int)e, value, then + k * stride);
                    if (JobTakes(view) && view.JobAt < 0 && !JobAdd(view, from + k)) missed++;
                }
                if (keep) Buffer.MemoryCopy(now, then, rows * stride, rows * stride);
            }
            return missed;
        }

        // Room in the arrays beside the job's for `need` objects, what they hold kept
        void JobRoomFor(int need)
        {
            if (jobViews.Length < need) Array.Resize(ref jobViews, Math.Max(need, jobViews.Length * 2));
            if (jobRoom >= need) return;
            var room = Math.Max(need, jobRoom * 2);
            var rows = (int*)UnsafeUtility.Malloc((long)room * 4, 4, Allocator.Persistent);
            var rowsWas = (int*)UnsafeUtility.Malloc((long)room * 4, 4, Allocator.Persistent);
            if (jobRows != null)
            {
                UnsafeUtility.MemCpy(rows, jobRows, (long)jobCount * 4);
                UnsafeUtility.MemCpy(rowsWas, jobRowsWas, (long)jobCount * 4);
                UnsafeUtility.Free(jobRows, Allocator.Persistent);
                UnsafeUtility.Free(jobRowsWas, Allocator.Persistent);
            }
            jobRows = rows;
            jobRowsWas = rowsWas;
            jobRoom = room;
        }

        // The bits of the section's `n` rows, none set
        void JobMaskFor(int n)
        {
            var words = (n + 63) >> 6;
            if (jobMaskRoom < words)
            {
                if (jobMask != null) UnsafeUtility.Free(jobMask, Allocator.Persistent);
                jobMaskRoom = Math.Max(words, jobMaskRoom * 2);
                jobMask = (ulong*)UnsafeUtility.Malloc((long)jobMaskRoom * 8, 8, Allocator.Persistent);
            }
            UnsafeUtility.MemClear(jobMask, (long)words * 8);
        }

        // The array of the objects a job may write, of the frame's Transform section
        void JobBuild(int count, int n, uint* rowEntities, long head)
        {
            jobCount = 0;
            JobRoomFor(n);
            JobMaskFor(n);
            var found = 0;
            for (var r = 0; r < n; r++)
            {
                var e = rowEntities[r];
                if (e >= (uint)count) continue;
                var view = byRow[e];
                if (ReferenceEquals(view, null) || !JobTakes(view)) continue;
                jobViews[found] = view;
                jobRows[found++] = r;
            }
            if (found < JobFew)
            {
                // Too few for a job: not looked for again until twice as many frames were placed so
                Array.Clear(jobViews, 0, found);
                jobNeed = Math.Min(jobNeed * 2, JobLong);
                jobStable = 0;
                return;
            }
            if (jobScratch == null || jobScratch.Length != found) jobScratch = new Transform[found];
            for (var k = 0; k < found; k++)
            {
                var view = jobViews[k];
                var self = view.Self;
                if (ReferenceEquals(self, null)) self = view.Self = view.transform;
                jobScratch[k] = self;
                view.JobAt = k;
                jobMask[jobRows[k] >> 6] |= 1UL << (jobRows[k] & 63);
            }
            jobAccess = new TransformAccessArray(jobScratch);
            Array.Clear(jobScratch, 0, found);
            jobCount = found;
            jobSection = n;
            jobHead = head;
            jobBuiltAt = frames;
            jobUnworthy = 0;
            jobValid = true;
            JobBuilds++;
        }

        // An object that first moved after the array was made, just written at the section's row `row`: put in it,
        // where the frame has room for that. False where it hasn't.
        bool JobAdd(PurrEntity view, int row)
        {
            if (!jobValid || jobAdded >= JobAdds || row >= jobSection) return false;
            jobAdded++;
            JobRoomFor(jobCount + 1);
            var self = view.Self;
            if (ReferenceEquals(self, null)) self = view.Self = view.transform;
            jobAccess.Add(self);
            jobViews[jobCount] = view;
            jobRows[jobCount] = row;
            view.JobAt = jobCount++;
            jobMask[row >> 6] |= 1UL << (row & 63);
            return true;
        }

        // The object at `at` in the array taken out of it (the last one takes its place), its view told the row it
        // was last written by (JobEnd), which is the kept section's `jobRows[at]` while that section is the one the
        // array is of
        void JobDropAt(int at)
        {
            var view = jobViews[at];
            JobSettle(view, jobRows[at]);
            view.JobAt = -1;
            jobAccess.RemoveAtSwapBack(at);
            var last = --jobCount;
            if (at != last)
            {
                jobViews[at] = jobViews[last];
                jobRows[at] = jobRows[last];
                jobRowsWas[at] = jobRowsWas[last];
                jobViews[at].JobAt = at;
            }
            jobViews[last] = null;
        }

        // A view told the row of the kept section it was last written by, which is what the long way (Place) holds
        // the next value against
        void JobSettle(PurrEntity view, int row)
        {
            if (!view.Placed || !view.PlacedRow) return; // Let go since: where it goes isn't the runner's
            if (!placedWhole || placedRows != jobSection || (uint)row >= (uint)placedRows) return;
            var value = placedKept.At + jobHead + row * (long)placedStride;
            view.PlacedPosition = *(Vector3*)(value + transformPosition);
            view.PlacedTurn = *(Quaternion*)(value + transformRotation);
            view.PlacedSize = *(Vector3*)(value + transformScale);
        }

        // A carried frame (PurrRunner.Carry.cs): each object the array holds moved to the row its entity has in the
        // frame's section of `n` rows (`sectionNew`: the last frame's `nWas` rows' places in it, -1 for one that
        // went), and those whose entity went, whose object is another, or which are no longer a job's taken out.
        // `jobRowsWas` keeps the rows they had, for the job to hold the frame's against. The section the array is
        // of is the frame's once the frame's rows are kept (JobCarried).
        void JobCarry(int count, int n, uint* rowEntities, int[] sectionNew, int nWas, int unchanged)
        {
            JobMaskFor(n);
            var reuse = ReuseJobPrefix && !RecheckJobViews ? unchanged : 0;
            var shifted = ReuseJobPrefix && ReuseShiftedRows && !RecheckJobViews;
            RecheckJobViews = false;
            for (var at = 0; at < jobCount;)
            {
                var was = jobRows[at];
                // Carry verified the same entities and sources, PlaceCarried the same Transform indices.
                if ((uint)was < (uint)reuse)
                {
                    jobRowsWas[at++] = was;
                    jobMask[was >> 6] |= 1UL << (was & 63);
                    continue;
                }
                var k = was;
                if ((uint)was >= (uint)unchanged) k = (uint)was < (uint)nWas ? sectionNew[was] : -1;
                // sectionNew follows the same rowWas mapping that carried the object.
                // A new binding in a carried row already forced PlaceAll.
                if (k >= 0 && (!shifted || CheckShiftedRows))
                {
                    var view = jobViews[at];
                    var e = rowEntities[k];
                    var eligible = e < (uint)count && ReferenceEquals(byRow[e], view) && JobTakes(view);
                    if (shifted && !eligible) throw new InvalidOperationException("Carried Transform row no longer belongs to its job member.");
                    if (!eligible) k = -1;
                    if (shifted && was != k) CheckedShifts++;
                }
                if (k < 0)
                {
                    JobDropAt(at); // (The last one, not looked at yet, takes its place)
                    continue;
                }
                jobRowsWas[at] = was;
                jobRows[at] = k;
                jobMask[k >> 6] |= 1UL << (k & 63);
                at++;
            }
        }

        // ...and once the frame's rows are kept: the array is of them, or let go where it holds too few or was no
        // faster (`slow`)
        void JobCarried(int n, long head, bool slow)
        {
            jobSection = n;
            jobHead = head;
            if (slow) JobSlowEnd();
            else if (jobCount < JobFew) JobEnd(true);
        }

        // How many of the array's objects differ from the rows kept of them, by one in sixteen: a carried frame's,
        // whose rows are others than the last frame's
        int JobMoved(byte* now, byte* then)
        {
            var stride = (long)placeStride;
            int looked = 0, differ = 0;
            for (var at = 5; at < jobCount; at += 16)
            {
                looked++;
                if (!SameBytes(now + jobRows[at] * stride, then + jobRowsWas[at] * stride, stride)) differ++;
            }
            return looked == 0 ? 0 : (int)((long)jobCount * differ / looked);
        }

        // The frame goes through every object, or the array is to be made again (`again`): the array is let go.
        // What a job wrote to each object is the row kept of it, which is what its view is told it was placed by,
        // so the long way (Place) holds the next value against that.
        void JobEnd(bool again)
        {
            if (!again) jobStable = 0;
            if (!jobValid) return;
            jobValid = false;
            if (!again) jobNeed = frames - jobBuiltAt < JobLives ? Math.Min(jobNeed * 2, JobLong) : JobSettled;
            for (var k = 0; k < jobCount; k++)
            {
                var view = jobViews[k];
                JobSettle(view, jobRows[k]);
                view.JobAt = -1;
            }
            Array.Clear(jobViews, 0, jobCount);
            jobCount = 0;
            if (jobAccess.isCreated) jobAccess.Dispose();
        }

        // The runner stops: nothing of a job's is kept
        void JobFree()
        {
            jobValid = false;
            for (var k = 0; k < jobCount; k++)
            {
                if (!ReferenceEquals(jobViews[k], null)) jobViews[k].JobAt = -1;
            }
            Array.Clear(jobViews, 0, jobViews.Length);
            jobCount = 0;
            jobStable = 0;
            jobNeed = JobSettled;
            if (jobAccess.isCreated) jobAccess.Dispose();
            if (jobRows != null) UnsafeUtility.Free(jobRows, Allocator.Persistent);
            if (jobRowsWas != null) UnsafeUtility.Free(jobRowsWas, Allocator.Persistent);
            if (jobMask != null) UnsafeUtility.Free(jobMask, Allocator.Persistent);
            jobRows = jobRowsWas = null;
            jobMask = null;
            jobRoom = jobMaskRoom = 0;
        }
    }
}
