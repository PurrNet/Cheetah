using System;
using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // The plain GameObjects above the match's objects: those with nothing of the match on them. One that is moved, turned
    // or sized is an entity where the game's code asks what depends on it, and the map says which are
    // (compiler/cli/unity_plain.inc). The match has it where its file does. Its GameObject stays what it is with no such
    // entity, Unity's side's: a script may move it, turn it off, destroy it or take what is in it out, and the match goes
    // on as if it hadn't, as it does on every other machine.
    //
    // - One no code of the game's can name, so that the match can't change it, has no view: nothing is put on its
    //   GameObject, and nothing asks it anything.
    // - One it can name (`transform.parent`) has a view, for that name to have a GameObject. It is written once the match
    //   moves it, turned off once the match does, and hidden once the match destroys it; until then it's left alone, and
    //   where the match ends it stays as it is, with the scenery in it.
    //
    // What is under one is where the match has it in the world, through the places the match has of those above it.
    public sealed unsafe partial class PurrRunner
    {
        bool plains;           // Whether the map has any: in any other game nothing here is asked
        PurrUnityMap plainsOf; // ...as this one was asked

        bool Plains()
        {
            if (ReferenceEquals(plainsOf, map)) return plains;
            plainsOf = map;
            plains = map != null && Array.Exists(map.assets, asset => asset?.plain is { Length: > 0 });
            return plains;
        }

        // Whether an entity's Source is one that no GameObject shows: a scene's own entity, or a plain GameObject the
        // match has the place of alone
        internal static bool ShownByNone(PurrUnityMap map, int asset, int node) =>
            IsSceneContainer(map, asset, node) || map?.Of(asset) is { plain: { Length: > 0 } } a && a.Plain(node) >= 0 && !a.Reached(node);

        // Whether the GameObject of the packet's entity `row` is left where Unity's side has it, so that what is under it is
        // placed through what the match has of it. A view's is asked once it's placed.
        bool LeftAlone(uint row)
        {
            if (row >= (uint)packet.EntityCount) return false;
            var view = byRow[row];
            if (view != null) return view.PlainStill;
            return SourceOf((int)row, out var asset, out var node) && map.Of(asset) is { } a && a.Plain(node) >= 0;
        }

        // The parent of the packet's entity `row`, among its entities: none is past them all
        uint OverOf(uint row) => ((uint*)(placeEntities + (long)row * PurrPacket.EntityBytes))[6];

        // Whether a plain view's entity is where its file has it: under what that has it under, at the place there
        bool StillThere(PurrEntity view, uint over, bool placed, Vector3 at, Quaternion turn, Vector3 size)
        {
            var a = map.Of(view.SourceAsset);
            var k = a != null ? a.Plain(view.SourceNode) : -1;
            if (k < 0 || (k + 1) * 10 > a.plainPlaces.Length) return false;
            if (over >= (uint)packet.EntityCount || !SourceOf((int)over, out var asset, out var node) || asset != view.SourceAsset || node != a.Above(view.SourceNode)) return false;
            if (!placed) return true;
            var p = a.plainPlaces;
            k *= 10;
            return Alike(at.x, p[k]) && Alike(at.y, p[k + 1]) && Alike(at.z, p[k + 2])
                && Alike(turn.x, p[k + 3]) && Alike(turn.y, p[k + 4]) && Alike(turn.z, p[k + 5]) && Alike(turn.w, p[k + 6])
                && Alike(size.x, p[k + 7]) && Alike(size.y, p[k + 8]) && Alike(size.z, p[k + 9]);
        }

        // The same number, whichever way each was read from its text
        static bool Alike(float a, float b) => Mathf.Abs(a - b) <= 1e-6f * Mathf.Max(1f, Mathf.Abs(b));

        // Puts an object whose parent entity's GameObject is left alone under what the match has it under in Unity too.
        // Where that is what its file has it under, it's under what is above those left alone: whether a script took it out
        // of them, or destroyed them, isn't asked.
        void ReparentThrough(PurrEntity view, Transform moved, uint over, PurrEntity parent, bool placed)
        {
            var a = map.Of(view.SourceAsset);
            var above = a != null ? a.Above(view.SourceNode) : -1;
            var up = over;
            while (above > 0 && LeftAlone(up) && SourceOf((int)up, out var asset, out var node) && asset == view.SourceAsset && node == above)
            {
                above = a.Above(above);
                up = OverOf(up);
            }
            if (up == over || LeftAlone(up)) Reparent(view, moved, over, parent, placed);
            else Reparent(view, moved, up, up < (uint)packet.EntityCount && byRow[up] != null ? byRow[up] : null, placed, above);
        }

        // A plain GameObject that is left alone, for the objects of the match that are in it in Unity: each is where the match
        // has it in the world, as if this one were where the match has it. It is asked once a frame, and not by each of
        // those: while it is where the match has it, they are placed as any other object is, by what the match changed of
        // them alone. Once Unity's side moves it, and each frame it moves in, all of them are placed again.
        internal sealed class PlainStand
        {
            public (PurrEntityId, bool) Key; // Its entity's, and whether that is a local one
            public PlainStand Next;          // Another of the same entity: a script took some of its objects elsewhere
            public uint Row = uint.MaxValue; // Its row among the packet's entities; none until the frame's is known
            public Transform Shown;          // What they are in, in Unity. None at the top of a scene
            public readonly List<PurrEntity> On = new List<PurrEntity>();
            public int At = -1, Way = -1;    // The frame it was last asked in, and what `standWays` was as its way up was
            public PurrEntity Top;           // The nearest object above that isn't left alone, or none
            public Matrix4x4 Under;          // Its place under that one, by the match
            public bool Known, There;        // Whether it was asked; whether it was where the match has it
            public bool Stirred;             // One of its objects has another parent in Unity since
            public Matrix4x4 Its, Now;       // Where the match has it, and where it was
            public Quaternion Turn;          // ...of a stand that wasn't there: what its objects' places are worked out by
            public Vector3 Size, Between;
        }

        readonly Dictionary<(PurrEntityId, bool), PlainStand> standOf = new Dictionary<(PurrEntityId, bool), PlainStand>();
        readonly List<PlainStand> stands = new List<PlainStand>();
        int standWays; // Counts what can change what is above a stand: a frame of other entities, a plain GameObject the match moves

        // How many stands were asked, and how many objects placed again for one (a test counts them)
        internal int StandsAsked, StandsPlaced;

        // The frame's entities are not the last frame's: each stand's row is what `now` says of its last, or found again
        void StandsMove(Func<uint, int> now)
        {
            if (stands.Count == 0) return;
            standWays++;
            for (var i = stands.Count - 1; i >= 0; i--)
            {
                var stand = stands[i];
                var row = now != null && stand.Row != uint.MaxValue ? now(stand.Row) : -1;
                stand.Row = row >= 0 ? (uint)row : uint.MaxValue;
                if (stand.On.Count > 0) continue;
                stands.RemoveAt(i);
                var first = standOf[stand.Key];
                if (ReferenceEquals(first, stand))
                {
                    if (stand.Next == null) standOf.Remove(stand.Key);
                    else standOf[stand.Key] = stand.Next;
                    continue;
                }
                while (!ReferenceEquals(first.Next, stand)) first = first.Next;
                first.Next = stand.Next;
            }
        }

        // Asks every stand that has something in it, and places what the answer moves
        void StandsSettle()
        {
            for (var i = 0; i < stands.Count; i++)
            {
                if (stands[i].On.Count > 0 && stands[i].Row != uint.MaxValue) Settle(stands[i]);
            }
        }

        // Whether `stand` is of the packet's entity `over`
        bool StandIs(PlainStand stand, uint over)
        {
            if (stand.Row == over) return true;
            if (stand.Row != uint.MaxValue || over >= (uint)packet.EntityCount) return false;
            var entity = packet.Entity((int)over);
            if (stand.Key != (entity.Key, entity.local)) return false;
            stand.Row = over;
            return true;
        }

        // The stand of the packet's entity `over` for what is in `shown`
        PlainStand StandFor(uint over, Transform shown)
        {
            var entity = packet.Entity((int)over);
            var key = (entity.Key, entity.local);
            standOf.TryGetValue(key, out var first);
            var stand = first;
            while (stand != null && !ReferenceEquals(stand.Shown, shown)) stand = stand.Next;
            if (stand == null)
            {
                stand = new PlainStand { Key = key, Shown = shown, Next = first };
                standOf[key] = stand;
                stands.Add(stand);
            }
            stand.Row = over;
            return stand;
        }

        static void StandLeft(PurrEntity view)
        {
            var on = view.Stand.On;
            var last = on.Count - 1;
            if (view.StandAt != last)
            {
                on[view.StandAt] = on[last];
                on[view.StandAt].StandAt = view.StandAt;
            }
            on.RemoveAt(last);
            view.Stand = null;
        }

        // Asks a stand where it is, once a frame, and places what is in it again where that is news: where it is no longer,
        // or not yet, where the match has it, or one of its objects was taken out of it or put in it.
        void Settle(PlainStand stand)
        {
            if (stand.At == frames) return;
            stand.At = frames;
            StandsAsked++;
            var alone = true;
            if (stand.Way != standWays)
            {
                // What is above it: one the match has moved is no longer left alone, which its own place tells
                stand.Way = standWays;
                stand.Under = Matrix4x4.identity;
                var up = stand.Row;
                for (;; up = OverOf(up))
                {
                    if (up < (uint)packet.EntityCount && byRow[up] is { Plain: true } plain && plain != null) Place(plain, (int)up);
                    if (!LeftAlone(up)) break;
                    var value = PlaceValue((int)up);
                    if (value == null) continue;
                    stand.Under = Matrix4x4.TRS(*(Vector3*)(value + transformPosition), *(Quaternion*)(value + transformRotation), *(Vector3*)(value + transformScale)) * stand.Under;
                }
                stand.Top = up < (uint)packet.EntityCount ? byRow[up] : null;
                alone = up != stand.Row;
                stand.Way = standWays; // (Said again by one of those that just went)
            }
            var its = stand.Under;
            if (alone && stand.Top != null)
            {
                // (Each of those above it by itself: one may have been written as a row that moved, and what it is in not yet)
                for (var up = stand.Top; up != null && up.Row >= 0;)
                {
                    PlaceAbove(up);
                    var over = OverOf((uint)up.Row);
                    up = over < (uint)packet.EntityCount ? byRow[over] : null;
                }
                if (ReferenceEquals(stand.Top.Self, null)) stand.Top.Self = stand.Top.transform;
                its = stand.Top.Self.localToWorldMatrix * its;
            }
            var now = stand.Shown != null ? stand.Shown.localToWorldMatrix : Matrix4x4.identity;
            var asked = alone && stand.Known && !stand.Stirred;
            if (asked && Same(now, stand.Now) && Same(its, stand.Its)) return; // As the last frame
            var there = alone && Alike(now, its);
            stand.Now = now;
            stand.Its = its;
            if (asked && there && stand.There) return; // It went, and all in it with it, where the match has it
            stand.Known = true;
            stand.Stirred = false;
            stand.There = there;
            if (alone && !there)
            {
                stand.Turn = its.rotation;
                stand.Size = its.lossyScale;
                stand.Between = stand.Shown != null ? stand.Shown.lossyScale : Vector3.one;
            }
            for (var i = stand.On.Count - 1; i >= 0; i--)
            {
                if (i >= stand.On.Count) continue; // One placed for another went out of it
                var view = stand.On[i];
                view.Placed = false;
                if (!alone) StandLeft(view);
                if (view == null || view.Row < 0 || view.PlacedAt == frames) continue; // (One being placed goes on to be)
                StandsPlaced++;
                Place(view, view.Row);
            }
        }

        // Places an object a stand is under, where the frame hasn't yet, and first those it is under itself
        void PlaceAbove(PurrEntity view)
        {
            if (view.PlacedAt == frames) return;
            for (var up = view; up != null && up.PlacedAt != frames; up = up.PlacedUnder)
            {
                if (up.JobAt >= 0 && jobValid) JobSettle(up, jobRows[up.JobAt]); // What was last written to it is the kept row's
            }
            Place(view, view.Row);
        }

        // Places an object under one that is left alone, by where its stand is
        void PlaceThrough(PurrEntity view, PurrEntity parent, Transform moved, uint over, Vector3 at, Quaternion turn, Vector3 size)
        {
            var stand = StandFor(over, moved.parent);
            Settle(stand);
            if (!ReferenceEquals(view.Stand, stand))
            {
                if (view.Stand != null) StandLeft(view);
                view.Stand = stand;
                view.StandAt = stand.On.Count;
                stand.On.Add(view);
            }
            if (stand.There)
            {
                // Its place under them is the one it has, whatever they do to a shape
                moved.GetLocalPositionAndRotation(out var wasAt, out var wasTurned);
                if (wasAt.x != at.x || wasAt.y != at.y || wasAt.z != at.z || wasTurned.x != turn.x || wasTurned.y != turn.y
                    || wasTurned.z != turn.z || wasTurned.w != turn.w)
                {
                    Leave(view, moved);
                    moved.SetLocalPositionAndRotation(at, turn);
                }
                var wasSize = moved.localScale;
                if (wasSize.x != size.x || wasSize.y != size.y || wasSize.z != size.z)
                {
                    Leave(view, moved);
                    moved.localScale = size;
                }
            }
            else PlaceApart(view, moved, at, turn, size);
            view.Placed = true;
            view.PlacedRow = true;
            view.PlacedUnder = parent;
            view.PlacedPosition = at;
            view.PlacedTurn = turn;
            view.PlacedSize = size;
        }

        // ...of a stand that isn't where the match has it: in the world, where the match has the object
        static void PlaceApart(PurrEntity view, Transform moved, Vector3 at, Quaternion turn, Vector3 size)
        {
            var stand = view.Stand;
            Leave(view, moved);
            moved.SetPositionAndRotation(stand.Its.MultiplyPoint3x4(at), stand.Turn * turn);
            var whole = Vector3.Scale(size, stand.Size);
            moved.localScale = new Vector3(Divide(whole.x, stand.Between.x), Divide(whole.y, stand.Between.y), Divide(whole.z, stand.Between.z));
        }

        static bool Same(in Matrix4x4 a, in Matrix4x4 b)
        {
            fixed (Matrix4x4* p = &a, q = &b) return SameBytes((byte*)p, (byte*)q, sizeof(Matrix4x4));
        }

        static bool Alike(in Matrix4x4 a, in Matrix4x4 b)
        {
            const float Near = 1e-5f;
            fixed (Matrix4x4* p = &a, q = &b)
            {
                float* x = (float*)p, y = (float*)q; // Column by column, each one's last a constant
                for (var i = 0; i < 16; i++)
                {
                    if ((i & 3) != 3 && !(Mathf.Abs(x[i] - y[i]) <= Near * Mathf.Max(1f, Mathf.Abs(y[i])))) return false;
                }
            }
            return true;
        }

        // A plain GameObject's entity went. Where the match still has what it is in, the match destroyed it, and it's hidden
        // with all in it; where that went too, it's left as it is
        void PlainGone(PurrEntity view)
        {
            var a = map?.Of(view.SourceAsset);
            var destroyed = a != null && !a.scene;
            if (a is { scene: true })
            {
                foreach (var pair in sceneOf)
                {
                    if (pair.Value == view.FromScene && sceneRoots.ContainsKey(pair.Key)) destroyed = true;
                }
            }
            if (destroyed) PlainHide(view);
        }

        static void PlainHide(PurrEntity view)
        {
            if (!view.gameObject.activeSelf) return;
            view.PlainHidden = true;
            view.gameObject.SetActive(false);
        }

        // Turns off the GameObject of a node whose entity the match no longer has: a plain one's only where the match can
        // have destroyed it, to be on again should its entity come back
        static void HideNode(PurrUnityMap.Asset a, int node, GameObject shown)
        {
            if (a.Plain(node) < 0) shown.SetActive(false);
            else if (a.Reached(node)) PlainHide(Ensure<PurrEntity>(shown));
        }
    }
}
