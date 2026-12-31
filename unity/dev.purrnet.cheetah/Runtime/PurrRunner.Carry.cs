// A frame in which an entity came or went. Its entities are not the last frame's, row
// for row, so the quiet frame's shortcut is not its own; and they are nearly the last frame's, so going through every
// object for it (a lookup by its handle, its place read and compared, whether it is on) is a cost by how many are
// shown for a change of one. Here the frame's rows are held against the last frame's, and each object is carried from
// the row it showed to the row its entity has now: a lookup only where the rows part, and the passes after it go to
// what came, what went and what differs.

using System;
using System.Collections.Generic;
using Unity.Collections.LowLevel.Unsafe;

namespace PurrNet.Cheetah.Unity
{
    public sealed unsafe partial class PurrRunner
    {
        // The frame before's entities and their UnityEngine.Source rows, kept one frame more in the frame that differs
        // from them (SameEntities), and what is known of each's Source rows: how many, how wide, and whether they
        // are in the order of the packet's entities, as the game writes them
        Kept entitiesWas, sourcesWas;
        int sourceRows, sourceRowsWas;
        uint sourceStride, sourceStrideWas;
        bool sourcesOrdered, sourcesOrderedWas;

        // A carried frame's rows against the last frame's. Below `carriedBelow` a row is the last frame's at the same
        // place, byte for byte and with the Source it had; from there, `rowWas[row]` is the row its entity had (-1: it
        // came, or is shown by another object) and `rowNow[row]` where the last frame's is now (-1: gone; -2: its
        // object is let go by the row that has its handle). `carriedWas`: how many the last frame had.
        int carriedBelow, carriedWas;
        int[] rowWas = Array.Empty<int>(), rowNow = Array.Empty<int>();
        // ...a row nothing showed that is shown now: the objects under it are not known, so the passes go through all
        bool carriedWhole;
        readonly List<int> need = new List<int>();        // The rows to look up or make an object for
        readonly List<int> reparented = new List<int>();  // The rows whose parent is not the object it was
        readonly List<PurrEntity> came = new List<PurrEntity>();    // The objects bound to a row by ViewOf this frame
        readonly List<PurrEntity> leaving = new List<PurrEntity>(); // ...and those whose entity the frame hasn't
        readonly List<int> eachWas = new List<int>();
        // A carried frame's Transform section against the last frame's: for each row, the row its entity had (-1:
        // none), and for each of the last frame's, the row its entity has (-1: none)
        int[] sectionOld = Array.Empty<int>(), sectionNew = Array.Empty<int>();
        // How many entities' objects were looked up by their handle in the frames whose entities were not the last
        // frame's (Finds): what a test counts, as a frame in which one came among thousands looks up a few
        internal int Lookups;
        // The tests' switch, to measure against: off, a frame with other entities than the last one's goes through
        // every object, as the first frame does
        internal static bool CarriesRows = true;

        static bool Same32(byte* a, byte* b)
        {
            return ((ulong*)a)[0] == ((ulong*)b)[0] && ((ulong*)a)[1] == ((ulong*)b)[1] && ((ulong*)a)[2] == ((ulong*)b)[2] && ((ulong*)a)[3] == ((ulong*)b)[3];
        }

        // Whether two entity rows are of the same entity: its handle, and the world it is of
        static bool SameKey(byte* a, byte* b)
        {
            return ((ulong*)a)[0] == ((ulong*)b)[0] && ((ulong*)a)[1] == ((ulong*)b)[1] && ((((uint*)a)[4] ^ ((uint*)b)[4]) & 4u) == 0;
        }

        // How many of `n` ascending numbers are below `value`
        static int Lower(uint* of, int n, uint value)
        {
            int low = 0, high = n;
            while (low < high)
            {
                var middle = (low + high) >> 1;
                if (of[middle] < value) low = middle + 1;
                else high = middle;
            }
            return low;
        }

        static bool Ordered(uint* of, int n)
        {
            for (var i = 1; i < n; i++)
            {
                if (of[i] <= of[i - 1]) return false;
            }
            return true;
        }

        // Where the last frame's row `row` is in a carried frame, or less than 0
        int Now(uint row)
        {
            return row < (uint)carriedBelow ? (int)row : row < (uint)carriedWas ? rowNow[row] : -1;
        }

        Func<uint, int> carriedNow; // Now, as a value

        // Finds the frame's objects from the last frame's: false, with nothing done, where it can't (rows of a
        // Source that are not in the entities' order).
        bool Carry(int count)
        {
            var wasCount = shownWas;
            if (!sourcesOrdered || !sourcesOrderedWas) return false;
            uint* sourceNow = null;
            byte* sourceNowValues = null;
            uint stride = 0;
            var sn = sourceType >= 0 ? packet.Rows((uint)sourceType, out stride, out sourceNow, out sourceNowValues) : 0;
            var so = sourceRowsWas;
            if (sn != sourceRows || (sn > 0 && so > 0 && stride != sourceStrideWas)) return false;
            var strideWas = (long)sourceStrideWas;
            var sourceWas = (uint*)sourcesWas.At;
            var sourceWasValues = sourcesWas.At + (((long)so * 4 + 7) & ~7L);
            const int Bytes = PurrPacket.EntityBytes;
            var now = packet.Entities;
            var was = entitiesWas.At;

            // The rows before the first that differs are the last frame's: nothing of theirs is touched
            var both = Math.Min(count, wasCount);
            var below = 0;
            while (below < both)
            {
                var some = Math.Min(64, both - below);
                if (UnsafeUtility.MemCmp(now + (long)below * Bytes, was + (long)below * Bytes, (long)some * Bytes) != 0) break;
                below += some;
            }
            while (below < both && Same32(now + (long)below * Bytes, was + (long)below * Bytes)) below++;
            // ...where their Sources are the last frame's too
            var kn = Lower(sourceNow, sn, (uint)below);
            var ko = Lower(sourceWas, so, (uint)below);
            if (kn != ko || (kn > 0 && (UnsafeUtility.MemCmp(sourceNow, sourceWas, (long)kn * 4) != 0
                || UnsafeUtility.MemCmp(sourceNowValues, sourceWasValues, kn * (long)stride) != 0)))
            {
                below = kn = ko = 0;
            }

            if (rowWas.Length < count) rowWas = new int[Math.Max(count, rowWas.Length * 2)];
            if (rowNow.Length < wasCount) rowNow = new int[Math.Max(wasCount, rowNow.Length * 2)];
            for (var r = below; r < wasCount; r++) rowNow[r] = -1;
            if (byRow.Length < count)
            {
                var grown = new PurrEntity[Math.Max(count, byRow.Length * 2)];
                Array.Copy(byRowWas, grown, below);
                byRow = grown;
            }

            // Each row from there on: the last frame's next row where it is the same entity, as it is while rows
            // only moved up or down together; else the row after that (one went), else the row of the object that
            // shows the entity (a table's last row moved into the place of one that went)
            var j = below;
            var koFor = below;
            for (var i = below; i < count; i++)
            {
                var e = now + (long)i * Bytes;
                var at = -1;
                if (j < wasCount && SameKey(e, was + (long)j * Bytes)) at = j;
                else if (j + 1 < wasCount && SameKey(e, was + (long)(j + 1) * Bytes)) at = j + 1;
                else
                {
                    Lookups++;
                    var byId = (((uint*)e)[4] & 4u) != 0 ? shownLocal : shown;
                    if (byId.TryGetValue(new PurrEntityId { birth = ((ulong*)e)[0], lineage = ((ulong*)e)[1] }, out var had) && !ReferenceEquals(had, null))
                    {
                        var r = had.Row;
                        if (r >= below && r < wasCount && ReferenceEquals(byRowWas[r], had) && SameKey(e, was + (long)r * Bytes)) at = r;
                    }
                }
                // This row's Source, and the one the entity had: both sections are in the entities' order
                var source = kn < sn && sourceNow[kn] == (uint)i ? sourceNowValues + kn++ * (long)stride : null;
                if (at >= 0 && rowNow[at] == -1)
                {
                    j = at + 1;
                    if (at != koFor) ko = Lower(sourceWas, so, (uint)at);
                    koFor = at + 1;
                    var sourceHad = ko < so && sourceWas[ko] == (uint)at ? sourceWasValues + ko++ * strideWas : null;
                    // The entity the object was made for (ViewOf's Same): the one with its Source
                    var same = (source == null) == (sourceHad == null);
                    if (same && source != null)
                    {
                        same = *(int*)(source + sourceAsset) == *(int*)(sourceHad + sourceAsset) && *(int*)(source + sourceNode) == *(int*)(sourceHad + sourceNode);
                    }
                    if (same) rowNow[at] = i;
                    else
                    {
                        rowNow[at] = -2;
                        at = -1;
                    }
                }
                else at = -1;
                rowWas[i] = at;
            }

            carriedBelow = below;
            carriedWas = wasCount;
            shownCount = count;
            FollowScenes(count, false, true); // (Carried: a packet was read)

            // A scene may have finished loading. Nothing else in the prefix needs a handle lookup.
            need.Clear();
            reparented.Clear();
            for (var k = 0; k < waitingSources.Count; k++)
            {
                var row = waitingSources[k];
                if (row < below) need.Add(row);
            }
            waitingSources.Clear();
            // A row before the first that differs whose parent is after it: the same row, of another entity or object?
            for (var i = 0; i < below; i++)
            {
                var over = ((uint*)(now + (long)i * Bytes))[6];
                if (over == uint.MaxValue || over < (uint)below) continue;
                if (over >= (uint)count || rowWas[over] != (int)over || ReferenceEquals(byRowWas[over], null)) reparented.Add(i);
            }
            // Each carried object at its entity's row
            var ks = Lower(sourceNow, sn, (uint)below);
            var shiftedData = false;
            for (var i = below; i < count; i++)
            {
                var r = rowWas[i];
                var view = r >= 0 ? byRowWas[r] : null;
                byRow[i] = view;
                if (ReferenceEquals(view, null))
                {
                    if (r < 0)
                    {
                        need.Add(i);
                        continue;
                    }
                    while (ks < sn && sourceNow[ks] < (uint)i) ks++;
                    if (ks < sn && sourceNow[ks] == (uint)i)
                    {
                        var sv = sourceNowValues + ks * (long)stride;
                        var asset = *(int*)(sv + sourceAsset);
                        var node = *(int*)(sv + sourceNode);
                        if (!ShownByNone(map, asset, node)) need.Add(i);
                    }
                    else if (views.Count != 0)
                    {
                        if (((uint*)(now + (long)i * Bytes))[5] != ((uint*)(was + (long)r * Bytes))[5]) need.Add(i);
                        else if (i != r) shiftedData = true;
                    }
                    continue;
                }
                var e = now + (long)i * Bytes;
                var o = was + (long)r * Bytes;
                if (i != r)
                {
                    view.Row = i;
                    if (view.Rule >= 0) shiftedData = true;
                }
                if (!Same32(e, o))
                {
                    view.entity = packet.Entity(i);
                    if (view.Rule >= 0 && ((uint*)e)[5] != ((uint*)o)[5]) ruleCandidates.Add(i); // Another prefab's entity
                }
                uint over = ((uint*)e)[6], overWas = ((uint*)o)[6];
                if (over == uint.MaxValue && overWas == uint.MaxValue) continue;
                var under = over < (uint)count && overWas < (uint)wasCount && (over < (uint)below ? over == overWas : rowWas[over] == (int)overWas)
                    && !ReferenceEquals(byRowWas[overWas], null);
                if (!under) reparented.Add(i);
            }
            for (var i = count; i < wasCount && i < byRow.Length; i++) byRow[i] = null;
            // The objects whose entity the frame hasn't: let go once the frame's leaving lines are played (Left)
            for (var r = below; r < wasCount; r++)
            {
                if (rowNow[r] != -1) continue;
                var view = byRowWas[r];
                if (ReferenceEquals(view, null)) continue;
                view.Seen = false;
                view.Row = -1;
                leaving.Add(view);
            }
            // ...and an object for each row that has none: made, or found by its handle
            for (var k = 0; k < need.Count; k++)
            {
                var i = need[k];
                if (ViewOf(i) == null) WaitForSource(i);
                else if (i < below || rowWas[i] >= 0) carriedWhole = true;
            }
            if ((views.Count != 0 || rulesDirty) && RetryRules(count, shiftedData ? below : count, true)) carriedWhole = true;
            return true;
        }

        // Lets go of the objects a carried frame found without an entity (Forget goes through every object for them)
        void Left()
        {
            for (var i = 0; i < leaving.Count; i++)
            {
                var view = leaving[i];
                if (view.Seen) continue; // (Found after all, by its handle)
                (view.entity.local ? shownLocal : shown).Remove(view.entity.Key);
                Release(view);
            }
            leaving.Clear();
        }

        static readonly global::Unity.Profiling.ProfilerMarker carryMap = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Place.Map");
        static readonly global::Unity.Profiling.ProfilerMarker carryJob = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Place.RemapJob");
        static readonly global::Unity.Profiling.ProfilerMarker carryKeep = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Place.Keep");

        // Places a carried frame's objects: those that came, those under another object than they were, and those
        // whose Transform is not the one their entity had, each row held against the row kept of the same entity.
        // What the last frame placed stays where it is.
        void PlaceCarried(int count)
        {
            uint stride = 0;
            uint* rowEntities = null;
            byte* values = null;
            var n = count > 0 && transformType >= 0 ? packet.Rows((uint)transformType, out stride, out rowEntities, out values) : 0;
            var nWas = placedRows;
            if (count == 0 || carriedWhole || !placedWhole || !placedOrdered || !Ordered(rowEntities, n) || (n > 0 && nWas > 0 && stride != placedStride))
            {
                PlaceAll(count, false);
                return;
            }
            placeTable = null;
            placeTabled = false;
            placeStride = stride;
            placeValues = n > 0 ? values : null;
            placeEntities = packet.Entities;
            var head = n > 0 ? values - (byte*)rowEntities : 0;
            var size = n > 0 ? head + (long)n * stride : 0;
            var old = (uint*)placedKept.At;
            var oldValues = placedKept.At + (((long)nWas * 4 + 7) & ~7L);
            var below = carriedBelow;

            // The rows placed every frame, where their entities are now, and whatever joins them
            eachWas.Clear();
            eachWas.AddRange(placedEachFrame);
            placedEachFrame.Clear();
            placingWhole = true;
            StandsMove(carriedNow ??= Now);
            for (var k = 0; k < eachWas.Count; k++)
            {
                var i = Now((uint)eachWas[k]);
                if ((uint)i >= (uint)count) continue;
                var view = byRow[i];
                if (view != null) Place(view, i);
            }
            for (var k = 0; k < came.Count; k++)
            {
                var view = came[k];
                if ((uint)view.Row < (uint)count && ReferenceEquals(byRow[view.Row], view)) Place(view, view.Row);
            }
            for (var k = 0; k < reparented.Count; k++)
            {
                var view = byRow[reparented[k]];
                if (view != null) Place(view, reparented[k]);
            }
            StandsSettle();

            // The Transforms of the rows before the first that differs: the same rows of the same entities, held
            // against each other as a quiet frame's are
            carryMap.Begin();
            var from = Lower(rowEntities, n, (uint)below);
            var fromWas = Lower(old, nWas, (uint)below);
            if (from != fromWas || (from > 0 && UnsafeUtility.MemCmp(rowEntities, old, (long)from * 4) != 0)) from = fromWas = 0;
            // ...and for each one after, the last frame's row its entity had (`sectionOld`), and where each of those
            // is now (`sectionNew`)
            if (sectionNew.Length < nWas) sectionNew = new int[Math.Max(nWas, sectionNew.Length * 2)];
            if (sectionOld.Length < n) sectionOld = new int[Math.Max(n, sectionOld.Length * 2)];
            for (var q = fromWas; q < nWas; q++) sectionNew[q] = -1;
            var ko = fromWas;
            for (var k = from; k < n; k++)
            {
                var at = -1;
                var e = rowEntities[k];
                var r = e >= (uint)count ? -1 : e < (uint)below ? (int)e : rowWas[e];
                if (r >= 0)
                {
                    if (ko >= nWas || old[ko] != (uint)r) ko = Lower(old, nWas, (uint)r);
                    if (ko < nWas && old[ko] == (uint)r)
                    {
                        at = ko;
                        sectionNew[ko++] = k;
                    }
                }
                sectionOld[k] = at;
            }
            carryMap.End();
            // By a job where thousands of the objects it holds moved, its array moved to the frame's rows
            // (PurrRunner.Jobs.cs): it holds what the last frame's did but for those whose entity went
            var byJob = false;
            var slow = false;
            if (jobValid && !PlacesByJob) JobEnd(true);
            if (jobValid)
            {
                jobAdded = 0;
                carryJob.Begin();
                JobCarry(count, n, rowEntities, sectionNew, nWas, fromWas);
                carryJob.End();
                var mine = JobMoved(values, oldValues);
                if (jobCount >= JobFew && mine >= JobFew + jobCount / 4)
                {
                    placeWorkers.Begin();
                    slow = JobRun(values, oldValues, jobRowsWas, mine);
                    placeWorkers.End();
                    byJob = true;
                }
            }
            placeRemaining.Begin();
            // The rows before the first that differs, as a quiet frame's
            if (from > 0)
            {
                if (byJob) PlaceBut(count, from, rowEntities, oldValues, keep: !ReuseShiftedRows);
                else PlaceMoved(count, from, rowEntities, oldValues);
            }
            // ...and each one after, against the row its entity had
            for (var k = from; k < n; k++)
            {
                var e = rowEntities[k];
                if (e >= (uint)count) continue;
                if (byJob && (jobMask[k >> 6] >> (k & 63) & 1) != 0) continue;
                var q = sectionOld[k];
                var last = q >= 0 ? oldValues + q * (long)stride : null;
                var value = values + k * (long)stride;
                if (last != null && SameBytes(value, last, stride)) continue;
                var view = byRow[e];
                if (view == null) continue;
                PlaceRow(view, (int)e, value, last);
                if (jobValid && view.JobAt < 0 && JobTakes(view)) JobAdd(view, k);
            }
            // An entity that had a Transform and has none now
            for (var q = fromWas; q < nWas; q++)
            {
                if (sectionNew[q] >= 0) continue;
                var i = Now(old[q]);
                if ((uint)i >= (uint)count) continue;
                var view = byRow[i];
                if (view != null) Place(view, i);
            }
            placeRemaining.End();
            carryKeep.Begin();
            placingWhole = false;
            Placed((byte*)rowEntities, size, n, stride, ordered: true);
            carryKeep.End();
            if (jobValid) JobCarried(n, head, slow);
        }
    }
}
