// FindAll<T>() of a component struct in plain C#: this frame's rows of T, read in place
// from the frame's packet, read-only, with nothing made for the GC. The API's Found<T> holds how many and the frame;
// each read comes here, which checks the frame (a Found kept past it would read a packet that is gone) and follows
// the packet where it was written again in the same frame.

using System;
using System.Buffers;
using Unity.Collections.LowLevel.Unsafe;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    sealed class PurrFound : global::PurrNet.Cheetah.FoundRows
    {
        static int mainThread;

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            mainThread = global::System.Threading.Thread.CurrentThread.ManagedThreadId;
            Rows = new PurrFound();
        }

        internal static void CheckThread<T>()
        {
            if (global::System.Threading.Thread.CurrentThread.ManagedThreadId != mainThread)
            {
                throw new InvalidOperationException(
                    $"FindAll<{typeof(T).Name}>() must be called on Unity's main thread, like from Update or LateUpdate.");
            }
        }

        internal override global::PurrNet.Cheetah.FoundReader<T> Find<T>(out int count, out int frame)
        {
            count = 0;
            frame = 0;
            CheckThread<T>();
            var runner = PurrRunner.current;
            if (runner == null || !runner.running || runner.schema == null) return null;
            var reader = ReaderOf<T>.Reader;
            if (!ReferenceEquals(reader?.Owner, runner)) reader = ReaderOf<T>.Reader = new PurrFoundOf<T>(runner);
            count = reader.Take(runner);
            frame = runner.Frames;
            return reader;
        }

        static class ReaderOf<T>
        {
            internal static PurrFoundOf<T> Reader;
        }
    }

    sealed unsafe class PurrFoundOf<T> : global::PurrNet.Cheetah.FoundReader<T>
    {
        static readonly bool StructRows = typeof(T).IsValueType;
        PurrSchema viewSchema;
        readonly PurrRunner runner;
        internal PurrRunner Owner => runner;
        internal PurrFoundOf(PurrRunner runner) => this.runner = runner;
        bool direct;
        int serial = -1; // The packet the pointers are into (PurrRunner.PacketSerial)
        int moves = -1, checkedFrame; // PurrPacketMoves.At and the frame of the last Now that found them good
        int type = -1, local = -1;
        int count;
        uint stride, size, localSize;
        uint* entities;
        byte* values;
        // A T holding text, lists, maps or sets: each row's last value, whose containers a read fills where they are,
        // so a frame's reads make nothing new (as PurrEntity.TryGet keeps one)
        T[] kept = Array.Empty<T>();

        // This frame's rows, asked for from the match from here on: how many
        internal int Take(PurrRunner with)
        {
            var schema = with.schema;
            // A static view with just a Unity wrapper iterates the matching component's
            // entity handles. The weaver gets each wrapper from its shown object (OwnAt).
            if (StructRows)
                type = PurrValue<T>.Index(schema);
            else if (schema != viewSchema)
            {
                viewSchema = schema;
                type = ViewType(schema);
            }
            if (type < 0)
            {
                serial = -1;
                count = 0;
                return 0;
            }
            size = schema.types[type].size;
            local = StructRows ? PurrValue<T>.LocalIndex(schema) : -1;
            localSize = local >= 0 ? schema.types[local].size : 0;
            Point(with);
            return count;
        }

        static int ViewType(PurrSchema schema)
        {
            switch (typeof(T).Name)
            {
                case "PurrRigidbody": return schema.TypeIndex("Box3D.Body");
                case "PurrRigidbody2D": return schema.TypeIndex("Box2D.Body");
                case "PurrWheelCollider": return schema.TypeIndex("Box3D.Wheel");
                case "PurrCar": return schema.TypeIndex("Box3D.Car");
                case "PurrCharacterController": return schema.TypeIndex("Box3D.CharacterController");
                case "PurrCharacterController2D": return schema.TypeIndex("Box2D.CharacterController");
                case "PurrAnimator": return schema.TypeIndex("Animator.Animated");
                case "PurrNavMeshAgent": return schema.TypeIndex("Navigation.Agent");
                case "NavMeshObstacle": return schema.TypeIndex("Navigation.Obstacle");
                case "NavMeshLink":
                case "OffMeshLink": return schema.TypeIndex("Navigation.Link");
                case "Tilemap": return schema.TypeIndex("Tiles.Tilemap");
                case "Grid": return schema.TypeIndex("Tiles.CellGrid");
                default: return -1;
            }
        }

        void Point(PurrRunner with)
        {
            count = with.FoundRows(type, PurrValue<T>.Local, out stride, out entities, out values);
            direct = StructRows && stride == size && PurrValue<T>.Direct(stride);
            serial = with.PacketSerial;
        }

        // The runner the rows are of, still on the frame they were found in
        PurrRunner Now(int frame)
        {
            var r = runner;
            if (!ReferenceEquals(r, PurrRunner.current) || !r.running || r.Frames != frame)
            {
                throw new InvalidOperationException(
                    $"FindAll<{typeof(T).Name}>()'s rows are only valid in the frame they were found. Call it again each frame.");
            }
            // The packet was written again this frame (something asked for a type it hadn't): the same rows, elsewhere
            if (type >= 0 && r.PacketSerial != serial) Point(r);
            moves = PurrPacketMoves.At;
            checkedFrame = frame;
            return r;
        }

        internal override T Row(int i, int frame)
        {
            // The rows a Now found good, and nothing moved since: one read of a foreach after another
            if (moves == PurrPacketMoves.At && frame == checkedFrame && direct && (uint)i < (uint)count) return UnsafeUtility.As<byte, T>(ref *(values + (long)i * stride));
            var r = Now(frame);
            if ((uint)i >= (uint)count) throw new ArgumentOutOfRangeException(nameof(i), $"FindAll<{typeof(T).Name}>() found {count} this frame, so there is no row {i}");
            if (direct) return UnsafeUtility.As<byte, T>(ref *(values + (long)i * stride));
            return Decode(r, i);
        }

        T Decode(PurrRunner r, int i)
        {
            T had = default;
            var holds = PurrValue<T>.Holds;
            if (holds)
            {
                if (kept.Length < count) Array.Resize(ref kept, global::System.Math.Max(count, kept.Length * 2));
                had = kept[i];
            }
            var value = PurrValue<T>.Read(r.schema, values + (ulong)i * stride, size, r.packet, r, had);
            if (local >= 0)
            {
                // Its [Local] fields, from its local part's row; none where it has none
                var row = r.RowOf(local, (int)entities[i]);
                value = PurrValue<T>.ReadLocal(row >= 0 ? r.packet.Row((uint)local, row, out _, true) : null, localSize, r.packet, r, value);
            }
            if (holds) kept[i] = value;
            return value;
        }

        void Check(int frame, int length)
        {
            PurrFound.CheckThread<T>();
            Now(frame);
            if (count != length) throw new InvalidOperationException($"The rows changed. Call FindAll<{typeof(T).Name}>() again.");
        }

        internal override void Copy(int frame, int length, Span<T> destination)
        {
            Check(frame, length);
            if (length == 0) return;
            if (direct) new ReadOnlySpan<T>(values, length).CopyTo(destination);
            else for (int i = 0; i < length; i++) destination[i] = Decode(runner, i);
        }

        internal override void Read(int frame, int length, Found<T>.ReadAction visit)
        {
            Check(frame, length);
            if (length == 0) { visit(ReadOnlySpan<T>.Empty); return; }
            if (direct)
            {
                runner.BorrowRows();
                try { visit(new ReadOnlySpan<T>(values, length)); }
                finally { runner.ReturnRows(); }
                return;
            }
            // A nested read needs its own buffer. Rich values follow the indexer's container lifetime.
            var scratch = ArrayPool<T>.Shared.Rent(length);
            try
            {
                for (int i = 0; i < length; i++) scratch[i] = Decode(runner, i);
                visit(scratch.AsSpan(0, length));
            }
            finally { ArrayPool<T>.Shared.Return(scratch, PurrValue<T>.Holds); }
        }

        static class Element<U>
        {
            internal static readonly int Size = typeof(U).IsValueType && UnsafeUtility.IsUnmanaged(typeof(U)) ? UnsafeUtility.SizeOf(typeof(U)) : 0;
        }

        internal override void Project<U>(int frame, int length, Span<U> destination, Func<T, U> select)
        {
            Check(frame, length);
            if (length == 0) return;
            if (!direct)
            {
                for (int i = 0; i < length; i++) destination[i] = select(Row(i, frame));
                return;
            }
            var name = FoundFields.Field(select);
            if (name != null && Element<U>.Size > 0)
            {
                var f = runner.schema.types[type].Field(name);
                if (f != null && f.size == Element<U>.Size && f.size <= stride && f.offset <= stride - f.size)
                {
                    fixed (byte* to = &UnsafeUtility.As<U, byte>(ref destination[0]))
                        UnsafeUtility.MemCpyStride(to, (int)f.size, values + f.offset, (int)stride, (int)f.size, length);
                    return;
                }
            }
            runner.BorrowRows();
            try
            {
                var rows = new ReadOnlySpan<T>(values, length);
                for (int i = 0; i < length; i++) destination[i] = select(rows[i]);
            }
            finally { runner.ReturnRows(); }
        }

        internal override global::PurrNet.Cheetah.Entity EntityAt(int i, int frame)
        {
            var r = Now(frame);
            if ((uint)i >= (uint)count) throw new ArgumentOutOfRangeException(nameof(i), $"FindAll<{typeof(T).Name}>() found {count} this frame, so there is no row {i}");
            var e = r.packet.Entity((int)entities[i]);
            return new global::PurrNet.Cheetah.Entity(e.birth, e.lineage);
        }
    }
}
