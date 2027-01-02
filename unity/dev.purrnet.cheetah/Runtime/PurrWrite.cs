using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;
using Unity.Collections.LowLevel.Unsafe;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // What writes a data struct of dev.purrnet.cheetah.generated's into the layout of the game's C (its PutN and PutLocalN): `into` the
    // value's bytes, which hold what the local state has now, its text and containers left as they are
    // (PurrLocalWriter.Keep), and `writer` where the text and containers written go.
    public unsafe delegate void PurrDataWriter<T>(in T value, byte* into, PurrLocalWriter writer);

    // ...and what finds the first of a data struct's match fields that differs between two values: its name, or null.
    public delegate string PurrDataChanged<T>(in T value, in T now);

    // A script's write of local state (PurrEntity.Set, PurrRunner.Set) as purr_embed_local_value takes it: the local
    // fields' value as the game's C lays it out, then its text and containers as the view packet's STRINGS has them
    // (a count, each one's {offset, length}, their bytes), each field holding its entry's place + 1, 0 for empty, and
    // Keep for one left as it is. Its memory is its own, written again by each write, so a write makes nothing new
    // once it's had room for the biggest.
    public sealed unsafe class PurrLocalWriter
    {
        // A text's or a container's handle that leaves the field as it is
        public const uint Keep = 0xFFFFFFFFu;

        const int InlineEntries = 16; // Reserve header room before `held` so Bytes() avoids copying held payloads
        byte* value;
        int valueCapacity, valueSize;
        byte* held; // Prefix room for inline header, then text and containers' bytes, one after another
        int heldCapacity, heldPrefix, heldSize;
        int[] entries = new int[16]; // Each one's offset and length in `held`
        int entryCount;
        byte* packed;
        int packedCapacity;
        readonly PurrRunner runner;
        internal static string Refused; // Why the last write isn't one the game can be given, until it's said

        // Whether something in the value holds itself, which these bytes can't say: then there are none
        internal bool Round { get; private set; }
        string round; // What does, as C# writes its type

        internal void GoesRound(Type type)
        {
            round = type.Name;
            if (type.IsGenericType) round = round.Substring(0, round.IndexOf('`')) + "<" + string.Join(", ", System.Array.ConvertAll(type.GetGenericArguments(), of => of.Name)) + ">";
            Round = true;
            RoundIn(null);
        }

        // ...and the field or the command's value it is in: said by each on the way out, so what is kept is the one that was set
        internal void RoundIn(string field)
        {
            Refused = $"a {round} in {(field == null ? "it" : $"`{field}`")} holds itself, or goes too deep. Set it in a [Simulate] method.";
        }

        // What goes to Purr another way, after the value: Unity's objects for fields of their own, by their places in
        // the value
        internal int ObjectCount;
        internal uint[] ObjectOffsets = new uint[4];
        internal UnityEngine.Object[] Objects = new UnityEngine.Object[4];

        internal PurrLocalWriter(PurrRunner runner)
        {
            this.runner = runner;
        }

        ~PurrLocalWriter()
        {
            if (value != null) Marshal.FreeHGlobal((IntPtr)value);
            if (held != null) Marshal.FreeHGlobal((IntPtr)held);
            if (packed != null) Marshal.FreeHGlobal((IntPtr)packed);
        }

        static void Room(ref byte* memory, ref int capacity, int size, int keep)
        {
            if (size <= capacity) return;
            var grown = Math.Max(size, Math.Max(256, capacity * 2));
            var made = (byte*)Marshal.AllocHGlobal(grown);
            if (memory != null)
            {
                if (keep > 0) Buffer.MemoryCopy(memory, made, grown, keep);
                Marshal.FreeHGlobal((IntPtr)memory);
            }
            memory = made;
            capacity = grown;
        }

        // A write's start: `size` bytes of the value, as `current` has them (zeros for none), with each text and
        // container of the schema's type `laid` (its structs' too) left as it is till something's written there.
        internal byte* Begin(byte* current, int size, PurrSchema schema, PurrSchemaType laid)
        {
            Room(ref value, ref valueCapacity, Math.Max(size, 1), 0);
            valueSize = size;
            if (current != null) Buffer.MemoryCopy(current, value, valueCapacity, size);
            else if (size > 0) UnsafeUtility.MemClear(value, size);
            heldSize = entryCount = 0;
            Round = false;
            Refused = null;
            for (var i = 0; i < ObjectCount; i++) Objects[i] = null;
            ObjectCount = 0;
            Kept(value, size, schema, laid, 0);
            return value;
        }

        // A single-field write's start (purr_embed_local_field): `size` zeroed bytes for the field alone, with its
        // text and containers written after it as a whole-type write's are.
        internal byte* BeginField(int size)
        {
            Room(ref value, ref valueCapacity, Math.Max(size, 1), 0);
            valueSize = size;
            if (size > 0) UnsafeUtility.MemClear(value, size);
            heldSize = entryCount = 0;
            Round = false;
            Refused = null;
            for (var i = 0; i < ObjectCount; i++) Objects[i] = null;
            ObjectCount = 0;
            return value;
        }

        static void Kept(byte* at, int size, PurrSchema schema, PurrSchemaType laid, int depth)
        {
            if (laid == null || depth > 16) return;
            foreach (var f in laid.fields)
            {
                if (f.offset + 4 > size) continue;
                switch (f.kind)
                {
                    case "text":
                    case "list":
                    case "map":
                    case "grid":
                        *(uint*)(at + f.offset) = Keep;
                        break;
                    case "struct":
                        var inner = schema.Type(f.@ref);
                        if (inner != null && f.offset + inner.size <= size) Kept(at + f.offset, (int)inner.size, schema, inner, depth + 1);
                        break;
                }
            }
        }

        // Whether the value holds no text and no container that isn't empty
        internal bool Alone => entryCount == 0;

        // The bytes for purr_embed_local_value, valid until the next write
        internal byte* Bytes(out uint size)
        {
            var table = checked(4 + entryCount * 8);
            var headSize = checked(valueSize + table);
            var whole = checked(headSize + heldSize);
            // Only ReserveRaw allocates the prefix for this write. A previous write may
            // have left a much smaller held buffer behind.
            byte* start;
            if (entryCount > 0 && headSize <= heldPrefix) start = held + (heldPrefix - headSize);
            else
            {
                Room(ref packed, ref packedCapacity, whole, 0);
                start = packed;
                if (heldSize > 0) Buffer.MemoryCopy(held + heldPrefix, start + headSize, heldSize, heldSize);
            }
            Buffer.MemoryCopy(value, start, headSize, valueSize);
            var head = (uint*)(start + valueSize);
            head[0] = (uint)entryCount;
            for (var i = 0; i < entryCount; i++)
            {
                head[1 + i * 2] = (uint)entries[i * 2];
                head[2 + i * 2] = (uint)entries[i * 2 + 1];
            }
            size = Round ? 0u : (uint)whole;
            return start;
        }

        // `size` more bytes of the held, as an entry: its handle, and where its bytes start among the held (what
        // HeldAt points at, until the next entry)
        public uint Reserve(int size, out int at)
        {
            var handle = ReserveRaw(size, out at);
            if (size > 0) UnsafeUtility.MemClear(HeldAt(at), size);
            return handle;
        }

        // Same as Reserve without clearing the reserved bytes, for callers that immediately overwrite all of them
        internal uint ReserveRaw(long bytes, out int at)
        {
            if (entryCount == 0) heldPrefix = checked(valueSize + 4 + InlineEntries * 8 + 15) & ~15;
            if (bytes < 0 || bytes > int.MaxValue - heldPrefix - heldSize)
                throw new ArgumentOutOfRangeException(nameof(bytes), "The combined packet is too large. Send smaller arrays.");
            int size = (int)bytes;
            Room(ref held, ref heldCapacity, heldPrefix + heldSize + size, heldSize == 0 ? 0 : heldPrefix + heldSize);
            if (entries.Length < (entryCount + 1) * 2) System.Array.Resize(ref entries, entries.Length * 2);
            at = heldSize;
            entries[entryCount * 2] = heldSize;
            entries[entryCount * 2 + 1] = size;
            entryCount++;
            heldSize += size;
            return (uint)entryCount;
        }

        public byte* HeldAt(int at) => held + heldPrefix + at;

        public PurrText Text(string text)
        {
            if (string.IsNullOrEmpty(text)) return default;
            var size = Encoding.UTF8.GetByteCount(text);
            var handle = Reserve(size, out var at);
            fixed (char* chars = text) Encoding.UTF8.GetBytes(chars, text.Length, HeldAt(at), size);
            return new PurrText { handle = handle };
        }

        // False where `one` is being written already, as it holds itself (or lies too deep): these bytes can't say that
        internal bool Into(object one)
        {
            if (!Round && RuntimeHelpers.TryEnsureSufficientExecutionStack() && PurrAround.Here.Written.Add(one)) return true;
            GoesRound(one.GetType());
            return false;
        }

        // A list of values laid out as Unity code has them
        public PurrList List<T>(List<T> items) where T : unmanaged
        {
            if (items == null || items.Count == 0) return default;
            var handle = Reserve(items.Count * sizeof(T), out var at);
            var to = (T*)HeldAt(at);
            for (var i = 0; i < items.Count; i++) to[i] = items[i];
            return new PurrList { handle = handle };
        }

        // ...or each made the game's by `conv`, which may write text and containers of its own
        public PurrList List<C, L>(List<C> items, Func<C, PurrLocalWriter, L> conv) where L : unmanaged
        {
            if (items == null || items.Count == 0) return default;
            var again = PurrHoldsItself<C>.Is;
            if (again && !Into(items)) return default;
            var handle = Reserve(items.Count * sizeof(L), out var at);
            for (var i = 0; i < items.Count; i++)
            {
                var e = conv(items[i], this);
                *(L*)HeldAt(at + i * sizeof(L)) = e;
            }
            if (again) PurrAround.Here.Written.Remove(items);
            return new PurrList { handle = handle };
        }

        public PurrList Texts(List<string> items)
        {
            if (items == null || items.Count == 0) return default;
            var handle = Reserve(items.Count * sizeof(PurrText), out var at);
            for (var i = 0; i < items.Count; i++)
            {
                var e = Text(items[i]);
                *(PurrText*)HeldAt(at + i * sizeof(PurrText)) = e;
            }
            return new PurrList { handle = handle };
        }

        // A set: its count, 0, then its keys (to 8 bytes), in the order C# goes through them
        public PurrMap Set<C, L>(HashSet<C> items, Func<C, PurrLocalWriter, L> conv) where L : unmanaged
        {
            if (items == null || items.Count == 0) return default;
            var keys = (items.Count * sizeof(L) + 7) & ~7;
            var handle = Reserve(8 + keys, out var at);
            *(uint*)HeldAt(at) = (uint)items.Count;
            var i = 0;
            foreach (var item in items)
            {
                var e = conv(item, this);
                *(L*)HeldAt(at + 8 + i++ * sizeof(L)) = e;
            }
            return new PurrMap { handle = handle };
        }

        // ...or a set as Unity code authors it (a local singleton's component), in its order, a key it has twice once
        public PurrMap Set<C, L>(PurrSet<C> items, Func<C, PurrLocalWriter, L> conv) where L : unmanaged
        {
            if (items == null || items.Count == 0) return default;
            var list = items.Items;
            var count = 0;
            for (var i = 0; i < list.Count; i++) count += list.IndexOf(list[i]) == i ? 1 : 0;
            var keys = (count * sizeof(L) + 7) & ~7;
            var handle = Reserve(8 + keys, out var at);
            *(uint*)HeldAt(at) = (uint)count;
            var n = 0;
            for (var i = 0; i < list.Count; i++)
            {
                if (list.IndexOf(list[i]) != i) continue;
                var e = conv(list[i], this);
                *(L*)HeldAt(at + 8 + n++ * sizeof(L)) = e;
            }
            return new PurrMap { handle = handle };
        }

        // An entity field's handle: the match entity a GameObject shows this frame (none for null, or one that shows none
        // or a local entity), or this machine's local entity one shows (LocalEntity: none for a match entity's)
        public PurrEntityId Entity(GameObject shown) => runner != null ? runner.EntityOf(shown) : default;
        public PurrLocalEntityId LocalEntity(GameObject shown) => runner != null ? runner.LocalEntityOf(shown) : default;

        // A map: its count, 0, its keys (to 8 bytes), then its values, in the order C# goes through them (the order they
        // were added in, for a Dictionary nothing was taken out of)
        public PurrMap Map<CK, CV, LK, LV>(Dictionary<CK, CV> items, Func<CK, PurrLocalWriter, LK> key, Func<CV, PurrLocalWriter, LV> value)
            where LK : unmanaged where LV : unmanaged
        {
            if (items == null || items.Count == 0) return default;
            var again = PurrHoldsItself<CV>.Is;
            if (again && !Into(items)) return default;
            var keys = (items.Count * sizeof(LK) + 7) & ~7;
            var handle = Reserve(8 + keys + items.Count * sizeof(LV), out var at);
            *(uint*)HeldAt(at) = (uint)items.Count;
            var i = 0;
            foreach (var pair in items)
            {
                var k = key(pair.Key, this);
                var v = value(pair.Value, this);
                *(LK*)HeldAt(at + 8 + i * sizeof(LK)) = k;
                *(LV*)HeldAt(at + 8 + keys + i * sizeof(LV)) = v;
                i++;
            }
            if (again) PurrAround.Here.Written.Remove(items);
            return new PurrMap { handle = handle };
        }

        // A fixed-length array's elements into its bytes in the value: `length` of them, zeros past what `items` has
        public void Array<C, L>(C[] items, byte* into, int length, Func<C, PurrLocalWriter, L> conv) where L : unmanaged
        {
            for (var i = 0; i < length; i++) ((L*)into)[i] = items != null && i < items.Length ? conv(items[i], this) : default;
        }

        // One of Unity's objects (a Mesh, a Material, an AudioClip) for a field of its own: the number Purr holds it by
        public ulong Object(UnityEngine.Object item) => runner != null ? runner.ObjectNumber(item) : 0;

        // ...a local part's own, which Purr is handed too (purr_embed_local_object), as an Inspector's is: a tick time
        // travel shows again has it
        public ulong Object(uint offset, UnityEngine.Object item)
        {
            if (ObjectCount == Objects.Length)
            {
                System.Array.Resize(ref Objects, ObjectCount * 2);
                System.Array.Resize(ref ObjectOffsets, ObjectCount * 2);
            }
            ObjectOffsets[ObjectCount] = offset;
            Objects[ObjectCount++] = item;
            return Object(item);
        }
    }

    // Whether two values a data struct holds are the same, for what tells match fields apart (PurrDataChanged): text,
    // containers and arrays by what they hold, an empty one the same as none. Elements are compared by `same`, which a
    // lambda that takes nothing from around it is (C# makes it once).
    public static class PurrSame
    {
        [ThreadStatic] static int within;

        // Two of what can hold itself: false where they are being compared already, or were, or lie deeper than a compare goes
        static bool Into(object a, object b)
        {
            if (!RuntimeHelpers.TryEnsureSufficientExecutionStack() || !PurrAround.Here.Compared.Add((a, b))) return false;
            within++;
            return true;
        }

        static void Out()
        {
            if (--within == 0) PurrAround.Here.Compared.Clear();
        }

        public static bool Text(string a, string b)
        {
            return string.IsNullOrEmpty(a) ? string.IsNullOrEmpty(b) : string.Equals(a, b, StringComparison.Ordinal);
        }

        public static bool List<T>(List<T> a, List<T> b, Func<T, T, bool> same)
        {
            var count = a?.Count ?? 0;
            if (count != (b?.Count ?? 0)) return false;
            if (count == 0 || ReferenceEquals(a, b)) return true;
            var again = PurrHoldsItself<T>.Is;
            if (again && !Into(a, b)) return true;
            var are = true;
            for (var i = 0; are && i < count; i++) are = same(a[i], b[i]);
            if (again) Out();
            return are;
        }

        public static bool Set<T>(HashSet<T> a, HashSet<T> b)
        {
            var count = a?.Count ?? 0;
            if (count != (b?.Count ?? 0)) return false;
            if (count == 0) return true;
            foreach (var item in a)
            {
                if (!b.Contains(item)) return false;
            }
            return true;
        }

        public static bool Map<K, V>(Dictionary<K, V> a, Dictionary<K, V> b, Func<V, V, bool> same)
        {
            var count = a?.Count ?? 0;
            if (count != (b?.Count ?? 0)) return false;
            if (count == 0 || ReferenceEquals(a, b)) return true;
            var again = PurrHoldsItself<V>.Is;
            if (again && !Into(a, b)) return true;
            var are = true;
            foreach (var pair in a)
            {
                are = b.TryGetValue(pair.Key, out var other) && same(pair.Value, other);
                if (!are) break;
            }
            if (again) Out();
            return are;
        }

        public static bool Array<T>(T[] a, T[] b, Func<T, T, bool> same)
        {
            var count = a?.Length ?? 0;
            if (count != (b?.Length ?? 0)) return false;
            for (var i = 0; i < count; i++)
            {
                if (!same(a[i], b[i])) return false;
            }
            return true;
        }

        public static bool Optional<T>(T? a, T? b, Func<T, T, bool> same) where T : struct
        {
            if (a.HasValue != b.HasValue) return false;
            return !a.HasValue || same(a.Value, b.Value);
        }

        // Unity's objects: the same object, or none for both
        public static bool Object(UnityEngine.Object a, UnityEngine.Object b) => ReferenceEquals(a, b) || (a == null && b == null);
    }
}
