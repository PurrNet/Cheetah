using System;
using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // What the match's code changed of an object's colliders, as Unity's have it while the physics mirror is on:
    // which are off (`collider.enabled = false`), which are triggers (`isTrigger`), and
    // where a 2D one's `offset` put it, and how large its own size is (`box.size`, `capsule.height`), so a plain script's raycast finds what the simulation's does. One of these is an
    // object's 3D colliders, or its 2D ones, in the order purr unity counts them.
    internal sealed class PurrMirrored
    {
        internal PurrSchema By; // The build whose numbers these are: another may count one that is off, which this one leaves out
        internal Component[] Of = Array.Empty<Component>();
        internal bool[] Off, Trigger; // As Unity's are now, by what the runner last read or wrote
        internal Vector2[] Offset;
        internal (bool off, bool trigger, Vector2 offset)[] Home; // ...and as Unity's file had them
        internal PurrSized[] Size, HomeSize; // A box's, a sphere's or a capsule's own size
        internal bool[] Tiled; // Whether Unity makes its box of its sprite (MirrorTiled): its size and offset are left as they are
        internal bool Changed;
    }

    // A collider's own size, whichever kind it is: a sphere's radius is `size.x`, a 3D capsule's radius and height `size.x`
    // and `size.y`, and a 2D box's Edge Radius `size.z`
    internal struct PurrSized : IEquatable<PurrSized>
    {
        internal Vector3 center, size;
        internal int direction;

        public bool Equals(PurrSized to) => center.Equals(to.center) && size.Equals(to.size) && direction == to.direction;
    }

    public sealed unsafe partial class PurrRunner
    {
        // One of the two physics': the package's types the colliders are read from, found by name in a schema once. A game
        // whose code changes no collider's switch has no UnityColliderPart, and pays nothing here; nor does a frame in
        // which none of these types' rows changed and no object came to show another entity
        sealed class MirrorOf
        {
            internal bool Flat;
            internal PurrSchema Schema;
            internal int Part = -1, PartCollider, Filter = -1, FilterAt, Moved = -1, MovedAt;
            internal int[] Shapes = Array.Empty<int>(), Sensors = Array.Empty<int>();
            internal SizesOf[] Sizes = Array.Empty<SizesOf>();
            internal uint[] Stamps = Array.Empty<uint>();
            internal int Shown;
            internal bool Seen;
        }

        // One kind's component of its own size (Lowerer.Unity.Physics.Sizes.cs), in a game whose code sets one, and where in
        // PurrSized each of its members goes: a float's place there, from 0, or 6 for the direction
        sealed class SizesOf
        {
            internal int Type;
            internal (int at, int to, int floats)[] Members;
        }

        static readonly (string type, (string member, int to)[] members)[] Sizes3D =
        {
            ("UnityBoxColliderShape", new[] { ("center", 0), ("size", 3) }),
            ("UnitySphereColliderShape", new[] { ("center", 0), ("radius", 3) }),
            ("UnityCapsuleColliderShape", new[] { ("center", 0), ("radius", 3), ("height", 4), ("direction", 6) }),
        };
        static readonly (string type, (string member, int to)[] members)[] Sizes2D =
        {
            ("UnityBoxCollider2DShape", new[] { ("size", 3), ("edgeRadius", 5) }),
            ("UnityCircleCollider2DShape", new[] { ("radius", 3) }),
            ("UnityCapsuleCollider2DShape", new[] { ("size", 3), ("direction", 6) }),
        };

        const string PartName = "UnityColliderPart";
        static readonly string[] Shapes3D = { "Box3D.Box", "Box3D.Sphere", "Box3D.Capsule", "Box3D.HullCollider", "Box3D.MeshCollider", "Box3D.HeightFieldCollider" };
        static readonly string[] Shapes2D = { "Box2D.Box", "Box2D.Circle", "Box2D.Capsule", "Box2D.Polygon", "Box2D.Segment", "Box2D.Pieces" };
        static readonly List<Component> mirroredFound = new List<Component>();
        readonly MirrorOf mirror3D = new MirrorOf(), mirror2D = new MirrorOf { Flat = true };
        int[] mirrorMost = Array.Empty<int>(); // By the packet's entity: how many colliders the match has of it, in the frame that asks

        void MirrorLaid(MirrorOf of)
        {
            of.Schema = schema;
            of.Seen = false;
            of.Part = of.Filter = of.Moved = -1;
            of.Shapes = of.Sensors = Array.Empty<int>();
            of.Sizes = Array.Empty<SizesOf>();
            var part = schema.TypeIndex(PartName);
            var collider = schema.Type(part)?.Field("collider");
            if (collider == null || collider.type != "int") return;
            var filterName = of.Flat ? "Box2D.CollisionFilter" : "Box3D.CollisionFilter";
            var filter = schema.TypeIndex(filterName);
            // A 2D filter has its switch, and a 3D one that is off has no category
            var at = schema.Type(filter)?.Field(of.Flat ? "off" : "category");
            if (at == null || at.size != (of.Flat ? 1 : 8)) return;
            var shapes = new List<int>();
            var sensors = new List<int>();
            foreach (var name in of.Flat ? Shapes2D : Shapes3D)
            {
                var shape = schema.TypeIndex(name);
                if (shape < 0) continue;
                var sensor = schema.Type(shape).Field("sensor");
                shapes.Add(shape);
                sensors.Add(sensor != null && sensor.size == 1 ? (int)sensor.offset : -1);
                Want(name);
            }
            of.Shapes = shapes.ToArray();
            of.Sensors = sensors.ToArray();
            of.FilterAt = (int)at.offset;
            of.PartCollider = (int)collider.offset;
            of.Part = part;
            of.Filter = filter;
            Want(PartName);
            Want(filterName);
            var moved = of.Flat ? schema.TypeIndex("UnityCollider2DShape") : -1;
            var offset = schema.Type(moved)?.Field("offset");
            if (offset != null && offset.type == "float2")
            {
                of.Moved = moved;
                of.MovedAt = (int)offset.offset;
                Want("UnityCollider2DShape");
            }
            var sizes = new List<SizesOf>();
            foreach (var (name, members) in of.Flat ? Sizes2D : Sizes3D)
            {
                var type = schema.TypeIndex(name);
                if (type < 0) continue;
                var laid = new List<(int, int, int)>();
                foreach (var (member, to) in members)
                {
                    var field = schema.Type(type).Field(member);
                    if (field != null) laid.Add(((int)field.offset, to, (int)field.size / 4));
                }
                sizes.Add(new SizesOf { Type = type, Members = laid.ToArray() });
                Want(name);
            }
            of.Sizes = sizes.ToArray();
            of.Stamps = new uint[of.Shapes.Length + 3 + of.Sizes.Length];
        }

        // Whether any row this frame's colliders are read from is another than the last time, or an object shows another entity
        bool MirrorStale(MirrorOf of)
        {
            var stale = !of.Seen || of.Shown != shownSerial;
            of.Shown = shownSerial;
            of.Seen = true;
            for (var i = 0; i < of.Stamps.Length; i++)
            {
                var type = i < of.Shapes.Length ? of.Shapes[i] : i == of.Shapes.Length ? of.Part : i == of.Shapes.Length + 1 ? of.Filter
                    : i == of.Shapes.Length + 2 ? of.Moved : of.Sizes[i - of.Shapes.Length - 3].Type;
                if (type < 0) continue;
                var stamp = packet.Stamp((uint)type);
                stale |= stamp == 0 || stamp != of.Stamps[i];
                of.Stamps[i] = stamp;
            }
            return stale;
        }

        // Once the frame's objects are placed, the mirror on: each collider the match has, one of its shapes' rows at a time
        void MirrorPlaced(MirrorOf of)
        {
            if (schema == null) return;
            if (of.Schema != schema) MirrorLaid(of);
            if (of.Part < 0 || !InPacket(of.Filter) || !InPacket(of.Part)) return;
            foreach (var shape in of.Shapes)
                if (!InPacket(shape)) return; // (Asked for this frame: the next one's packet has them)
            if (of.Moved >= 0 && !InPacket(of.Moved)) return;
            foreach (var size in of.Sizes)
                if (!InPacket(size.Type)) return;
            if (!MirrorStale(of)) return;
            var counted = false;
            for (var s = 0; s < of.Shapes.Length; s++)
            {
                var count = packet.Rows((uint)of.Shapes[s], out var stride, out var entities, out var values);
                for (var k = 0; k < count; k++)
                {
                    var entity = (int)entities[k];
                    var has = MirrorAt(of, entity, ref counted, out var i);
                    if (has == null) continue;
                    var filter = Row(of.Filter, entity);
                    var at = filter >= 0 ? packet.Row((uint)of.Filter, filter, out _) + of.FilterAt : null;
                    var off = at != null && (of.Flat ? *at != 0 : *(long*)at == 0);
                    var trigger = of.Sensors[s] >= 0 && values[k * (long)stride + of.Sensors[s]] != 0;
                    if (off != has.Off[i]) MirrorSet(has, i, off, has.Trigger[i]);
                    if (trigger != has.Trigger[i]) MirrorSet(has, i, has.Off[i], trigger);
                    if (of.Moved < 0 || has.Tiled[i]) continue;
                    var moved = Row(of.Moved, entity);
                    if (moved < 0) continue;
                    var offset = *(Vector2*)(packet.Row((uint)of.Moved, moved, out _) + of.MovedAt);
                    if (offset.x == has.Offset[i].x && offset.y == has.Offset[i].y) continue;
                    MirrorMove(has, i, offset);
                }
            }
            foreach (var kind in of.Sizes)
            {
                var count = packet.Rows((uint)kind.Type, out var stride, out var entities, out var values);
                for (var k = 0; k < count; k++)
                {
                    var has = MirrorAt(of, (int)entities[k], ref counted, out var i);
                    if (has == null) continue;
                    var size = default(PurrSized);
                    foreach (var (at, to, floats) in kind.Members)
                        for (var f = 0; f < floats; f++)
                            ((int*)&size)[to + f] = ((int*)(values + k * (long)stride + at))[f];
                    if (has.Tiled[i]) (size.size.x, size.size.y) = (has.Size[i].size.x, has.Size[i].size.y); // (its Edge Radius alone)
                    if (!size.Equals(has.Size[i])) MirrorSize(has, i, size);
                }
            }
        }

        // Unity's collider that the match's `entity` is a shape of: the object's, and which of them. Null for none it knows
        PurrMirrored MirrorAt(MirrorOf of, int entity, ref bool counted, out int i)
        {
            i = 0;
            if ((uint)entity >= (uint)packet.EntityCount) return null;
            var part = Row(of.Part, entity);
            var on = part >= 0 ? (int)packet.Entity(entity).parent : entity;
            var view = (uint)on < (uint)byRow.Length && on < packet.EntityCount ? byRow[on] : null;
            if (view == null || !(of.Flat ? view.Collides2D : view.Collides)) return null;
            var has = of.Flat ? view.Mirrored2D : view.Mirrored;
            if (has == null || has.By != schema)
            {
                if (!counted) MirrorCount(of);
                counted = true;
                MirrorHome(has); // (found by what Unity's file has on, not what another build turned off)
                has = MirrorFound(of, view, on);
                if (of.Flat) view.Mirrored2D = has;
                else view.Mirrored = has;
            }
            if (part >= 0) i = *(int*)(packet.Row((uint)of.Part, part, out _) + of.PartCollider);
            return (uint)i >= (uint)has.Of.Length || has.Of[i] == null ? null : has;
        }

        // How many colliders the match has of each of the packet's entities, by the greatest number a part of it has: one
        // more; and none that this can tell where an entity has two shapes, whose colliders no code tells apart
        void MirrorCount(MirrorOf of)
        {
            var count = packet.EntityCount;
            if (mirrorMost.Length < count) mirrorMost = new int[Math.Max(count, mirrorMost.Length * 2)];
            for (var i = 0; i < count; i++) mirrorMost[i] = 1;
            var parts = packet.Rows((uint)of.Part, out var stride, out var entities, out var values);
            for (var k = 0; k < parts; k++)
            {
                if (entities[k] >= (uint)count) continue;
                var on = packet.Entity((int)entities[k]).parent;
                if (on < (uint)count) mirrorMost[on] = Math.Max(mirrorMost[on], *(int*)(values + k * (long)stride + of.PartCollider) + 1);
            }
        }

        // Unity's colliders of the object by the match's numbers: all of them, in the Inspector's order, or those that are
        // on in Unity's file, as purr unity leaves out one that is off where no code turns it on. None where neither is as
        // many as the match has (one it couldn't carry): which is which isn't known then, and they stay as they are
        PurrMirrored MirrorFound(MirrorOf of, PurrEntity view, int entity)
        {
            var has = new PurrMirrored { By = schema };
            var shapes = 0;
            foreach (var shape in of.Shapes) shapes += Row(shape, entity) >= 0 ? 1 : 0;
            if (shapes > 1) return has;
            mirroredFound.Clear();
            view.GetComponents(of.Flat ? Mirror2DType : Mirror3DType, mirroredFound);
            var counts = 0;
            var on = 0;
            for (var i = 0; i < mirroredFound.Count; i++)
            {
                if (!MirrorRead(view, mirroredFound[i], out var off, out _, out _)) continue;
                mirroredFound[counts++] = mirroredFound[i];
                on += off ? 0 : 1;
            }
            if (counts != mirrorMost[entity] && on != mirrorMost[entity]) counts = 0;
            var all = counts == mirrorMost[entity];
            var n = counts == 0 ? 0 : mirrorMost[entity];
            has.Of = new Component[n];
            has.Off = new bool[n];
            has.Trigger = new bool[n];
            has.Offset = new Vector2[n];
            has.Home = new (bool, bool, Vector2)[n];
            has.Size = new PurrSized[n];
            has.HomeSize = new PurrSized[n];
            has.Tiled = new bool[n];
            for (int i = 0, to = 0; i < counts; i++)
            {
                MirrorRead(view, mirroredFound[i], out var off, out var trigger, out var offset);
                if (off && !all) continue;
                has.Of[to] = mirroredFound[i];
                has.Home[to] = (off, trigger, offset);
                (has.Off[to], has.Trigger[to], has.Offset[to]) = (off, trigger, offset);
                has.Size[to] = has.HomeSize[to] = MirrorSized(mirroredFound[i]);
                has.Tiled[to] = MirrorTiled(mirroredFound[i]);
                to++;
            }
            mirroredFound.Clear();
            return has;
        }

        // An object let go: its colliders as Unity's file had them
        static void MirrorHome(PurrEntity view)
        {
            MirrorHome(view.Mirrored);
            MirrorHome(view.Mirrored2D);
            view.Mirrored = view.Mirrored2D = null;
        }

        static void MirrorHome(PurrMirrored has)
        {
            if (has == null || !has.Changed) return;
            for (var i = 0; i < has.Of.Length; i++)
            {
                if (has.Of[i] == null) continue;
                var (off, trigger, offset) = has.Home[i];
                if (off != has.Off[i] || trigger != has.Trigger[i]) MirrorSet(has, i, off, trigger);
                if (offset != has.Offset[i]) MirrorMove(has, i, offset);
                if (!has.HomeSize[i].Equals(has.Size[i])) MirrorSize(has, i, has.HomeSize[i]);
            }
        }

#if PURR_UNITY_PHYSICS
        static readonly Type Mirror3DType = typeof(Collider);
#else
        static readonly Type Mirror3DType = typeof(Transform);
#endif
#if PURR_UNITY_PHYSICS2D
        static readonly Type Mirror2DType = typeof(Collider2D);
#else
        static readonly Type Mirror2DType = typeof(Transform);
#endif

#if PURR_UNITY_PHYSICS
        // A project may leave out the module Unity's TerrainCollider is of
        static bool IsTerrain(Collider one)
        {
#if PURR_UNITY_TERRAIN_PHYSICS
            return one is TerrainCollider;
#else
            return false;
#endif
        }
#endif

        // What one of Unity's colliders has. False for one the match counts apart: a CharacterController, a wheel, one a
        // composite merges
        static bool MirrorRead(PurrEntity view, Component one, out bool off, out bool trigger, out Vector2 offset)
        {
            off = trigger = false;
            offset = default;
#if PURR_UNITY_PHYSICS
            if (one is Collider solid)
            {
                (off, trigger) = (!solid.enabled, solid.isTrigger);
                return solid is BoxCollider || solid is SphereCollider || solid is CapsuleCollider || solid is MeshCollider || IsTerrain(solid);
            }
#endif
#if PURR_UNITY_PHYSICS2D
            if (one is Collider2D flat)
            {
                (off, trigger, offset) = (!flat.enabled && !(flat is CompositeCollider2D), flat.isTrigger, flat.offset);
#if UNITY_2023_1_OR_NEWER
                var merged = flat.compositeOperation != Collider2D.CompositeOperation.None;
#else
                var merged = flat.usedByComposite;
#endif
                return !(flat is CustomCollider2D) && !(merged && view.GetComponentInParent<CompositeCollider2D>(true) != null);
            }
#endif
            return false;
        }

        // Whether Unity's Auto Tiling makes a box as large as its sprite is drawn, of a size over the sprite drawn once. The
        // match's size is the whole box's, which Unity would make larger once more
        static bool MirrorTiled(Component one)
        {
#if PURR_UNITY_PHYSICS2D
            return one is BoxCollider2D box && box.autoTiling && box.TryGetComponent(out SpriteRenderer drawn) && drawn.sprite != null
                && drawn.drawMode != SpriteDrawMode.Simple;
#else
            return false;
#endif
        }

        static void MirrorSet(PurrMirrored has, int i, bool off, bool trigger)
        {
            has.Changed = true;
#if PURR_UNITY_PHYSICS
            if (has.Of[i] is Collider solid)
            {
                if (off != has.Off[i]) solid.enabled = !off;
                if (trigger != has.Trigger[i]) solid.isTrigger = trigger;
            }
#endif
#if PURR_UNITY_PHYSICS2D
            if (has.Of[i] is Collider2D flat)
            {
                if (off != has.Off[i]) flat.enabled = !off;
                if (trigger != has.Trigger[i]) flat.isTrigger = trigger;
            }
#endif
            (has.Off[i], has.Trigger[i]) = (off, trigger);
        }

        static void MirrorMove(PurrMirrored has, int i, Vector2 offset)
        {
            has.Changed = true;
            has.Offset[i] = offset;
#if PURR_UNITY_PHYSICS2D
            if (has.Of[i] is Collider2D flat) flat.offset = offset;
#endif
        }

        // The own size of one of Unity's colliders; none of a kind whose size no code sets
        static PurrSized MirrorSized(Component one)
        {
            switch (one)
            {
#if PURR_UNITY_PHYSICS
                case BoxCollider box: return new PurrSized { center = box.center, size = box.size };
                case SphereCollider ball: return new PurrSized { center = ball.center, size = new Vector3(ball.radius, 0) };
                case CapsuleCollider capsule: return new PurrSized { center = capsule.center, size = new Vector3(capsule.radius, capsule.height), direction = capsule.direction };
#endif
#if PURR_UNITY_PHYSICS2D
                case BoxCollider2D box: return new PurrSized { size = new Vector3(box.size.x, box.size.y, box.edgeRadius) };
                case CircleCollider2D ball: return new PurrSized { size = new Vector3(ball.radius, 0) };
                case CapsuleCollider2D capsule: return new PurrSized { size = capsule.size, direction = (int)capsule.direction };
#endif
                default: return default;
            }
        }

        // (Only what is another is set: a collider's shape is made again for each)
        static void MirrorSize(PurrMirrored has, int i, PurrSized to)
        {
            var was = has.Size[i];
            has.Changed = true;
            has.Size[i] = to;
            switch (has.Of[i])
            {
#if PURR_UNITY_PHYSICS
                case BoxCollider box:
                    if (!to.center.Equals(was.center)) box.center = to.center;
                    if (!to.size.Equals(was.size)) box.size = to.size;
                    break;
                case SphereCollider ball:
                    if (!to.center.Equals(was.center)) ball.center = to.center;
                    if (to.size.x != was.size.x) ball.radius = to.size.x;
                    break;
                case CapsuleCollider capsule:
                    if (!to.center.Equals(was.center)) capsule.center = to.center;
                    if (to.size.x != was.size.x) capsule.radius = to.size.x;
                    if (to.size.y != was.size.y) capsule.height = to.size.y;
                    if (to.direction != was.direction) capsule.direction = to.direction;
                    break;
#endif
#if PURR_UNITY_PHYSICS2D
                case BoxCollider2D box:
                    if (to.size.x != was.size.x || to.size.y != was.size.y) box.size = to.size;
                    if (to.size.z != was.size.z) box.edgeRadius = to.size.z;
                    break;
                case CircleCollider2D ball:
                    ball.radius = to.size.x;
                    break;
                case CapsuleCollider2D capsule:
                    if (to.size.x != was.size.x || to.size.y != was.size.y) capsule.size = to.size;
                    if (to.direction != was.direction) capsule.direction = (CapsuleDirection2D)to.direction;
                    break;
#endif
                default: break; // (Without either module the switch would be empty, which the compiler warns of)
            }
        }
    }
}
