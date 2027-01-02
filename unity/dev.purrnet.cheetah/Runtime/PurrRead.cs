using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // A view packet's lists, maps, sets, grids and arrays (purr/embed_game.h's STRINGS) as C#'s, each element made
    // Unity code's by `conv`: what the generated classes and structs read their fields with. Read into `into`, the
    // field's own from the frame before, where it has one: a value read every frame fills the list, map, set or grid
    // it has, and makes a new one only the first time. So what a script reads there is this frame's, and one it keeps
    // changes with the match: copy what should stay.
    public static unsafe class PurrRead
    {
        public static List<C> List<L, C>(PurrPacket packet, PurrRunner runner, uint handle, Func<L, PurrPacket, PurrRunner, C> conv,
            List<C> into = null) where L : unmanaged
        {
            if (PurrHoldsItself<C>.Is) return PurrListAgain<L, C>.Read(packet, runner, handle, conv, null, into);
            var items = into ?? new List<C>();
            Fill(items, packet, runner, handle, conv);
            return items;
        }

        internal static void Fill<L, C>(List<C> items, PurrPacket packet, PurrRunner runner, uint handle, Func<L, PurrPacket, PurrRunner, C> conv)
            where L : unmanaged
        {
            items.Clear();
            var count = 0;
            var at = packet != null ? (L*)packet.List(handle, (uint)sizeof(L), out count) : null;
            if (at == null) return;
            if (items.Capacity < count) items.Capacity = count;
            if (typeof(L) == typeof(C))
            {
                // The same values as they're laid out: no call each
                var same = (List<L>)(object)items;
                for (var i = 0; i < count; i++) same.Add(at[i]);
                return;
            }
            for (var i = 0; i < count; i++) items.Add(conv(at[i], packet, runner));
        }

        // ...each element read into the one the list had there before (`had`: its text, lists and the like filled where
        // they are, as a field's are), so a list of structs holding text makes a string only as one changes
        public static List<C> List<L, C>(PurrPacket packet, PurrRunner runner, uint handle, Func<L, PurrPacket, PurrRunner, C, C> conv,
            List<C> into = null) where L : unmanaged
        {
            if (PurrHoldsItself<C>.Is) return PurrListAgain<L, C>.Read(packet, runner, handle, null, conv, into);
            var items = into ?? new List<C>();
            Fill(items, packet, runner, handle, conv);
            return items;
        }

        internal static void Fill<L, C>(List<C> items, PurrPacket packet, PurrRunner runner, uint handle, Func<L, PurrPacket, PurrRunner, C, C> conv)
            where L : unmanaged
        {
            var count = 0;
            var at = packet != null ? (L*)packet.List(handle, (uint)sizeof(L), out count) : null;
            if (at == null) count = 0;
            if (items.Capacity < count) items.Capacity = count;
            for (var i = 0; i < count; i++)
            {
                if (i < items.Count) items[i] = conv(at[i], packet, runner, items[i]);
                else items.Add(conv(at[i], packet, runner, default));
            }
            if (items.Count > count) items.RemoveRange(count, items.Count - count);
        }

        // What a map's or a set's read had before it's cleared, in the order it went through them, for the read to
        // give back where the packet still says the same: one list a type, each read's from where it starts, so a read
        // inside another's (a map of maps) keeps its own
        static class Before<C>
        {
            internal static readonly List<C> Items = new List<C>();
        }

        // ...a map's keys, apart from its values, as both can be of one type
        static class KeysBefore<C>
        {
            internal static readonly List<C> Items = new List<C>();
        }

        // A list of text: each line that's what the list had there the frame before stays the string it was, so a
        // chat's lines or players' names read every frame make a string only as one changes.
        public static List<string> Texts(PurrPacket packet, uint handle, List<string> into = null)
        {
            var items = into ?? new List<string>();
            var count = 0;
            var at = packet != null ? (PurrText*)packet.List(handle, (uint)sizeof(PurrText), out count) : null;
            if (at == null) count = 0;
            for (var i = 0; i < count; i++)
            {
                if (i < items.Count) items[i] = at[i].Read(packet, items[i]);
                else items.Add(at[i].Read(packet));
            }
            if (items.Count > count) items.RemoveRange(count, items.Count - count);
            return items;
        }

        public static PurrSet<C> Set<L, C>(PurrPacket packet, PurrRunner runner, uint handle, Func<L, PurrPacket, PurrRunner, C> conv,
            PurrSet<C> into = null) where L : unmanaged
        {
            var set = into ?? new PurrSet<C>();
            set.Clear();
            var count = Counted(packet, handle, (uint)sizeof(L), 0, out var keys, out _);
            for (var i = 0; i < count; i++) set.Add(conv(((L*)keys)[i], packet, runner));
            return set;
        }

        // A set as game C# has it (dev.purrnet.cheetah.generated's data structs): C#'s own HashSet
        public static HashSet<C> HashSet<L, C>(PurrPacket packet, PurrRunner runner, uint handle, Func<L, PurrPacket, PurrRunner, C> conv,
            HashSet<C> into = null) where L : unmanaged
        {
            var set = into ?? new HashSet<C>();
            set.Clear();
            var count = Counted(packet, handle, (uint)sizeof(L), 0, out var keys, out _);
            for (var i = 0; i < count; i++) set.Add(conv(((L*)keys)[i], packet, runner));
            return set;
        }

        // ...each key read into the one the set had in its place (`had`): a set of text makes a string only as one changes
        public static HashSet<C> HashSet<L, C>(PurrPacket packet, PurrRunner runner, uint handle, Func<L, PurrPacket, PurrRunner, C, C> conv,
            HashSet<C> into = null) where L : unmanaged
        {
            var set = into ?? new HashSet<C>();
            var before = Before<C>.Items;
            var start = before.Count;
            foreach (var item in set) before.Add(item);
            set.Clear();
            var count = Counted(packet, handle, (uint)sizeof(L), 0, out var keys, out _);
            for (var i = 0; i < count; i++) set.Add(conv(((L*)keys)[i], packet, runner, start + i < before.Count ? before[start + i] : default));
            before.RemoveRange(start, before.Count - start);
            return set;
        }

        // ...each key and value read into the ones the map had in their place (`had`): text keys, and values holding
        // text or containers, make nothing new where the packet says what they were
        public static Dictionary<CK, CV> Map<LK, LV, CK, CV>(PurrPacket packet, PurrRunner runner, uint handle,
            Func<LK, PurrPacket, PurrRunner, CK, CK> key, Func<LV, PurrPacket, PurrRunner, CV, CV> value, Dictionary<CK, CV> into = null)
            where LK : unmanaged where LV : unmanaged
        {
            if (PurrHoldsItself<CV>.Is) return PurrMapAgain<LK, LV, CK, CV>.Read(packet, runner, handle, null, null, key, value, into);
            var map = into ?? new Dictionary<CK, CV>();
            Fill(map, packet, runner, handle, key, value);
            return map;
        }

        internal static void Fill<LK, LV, CK, CV>(Dictionary<CK, CV> map, PurrPacket packet, PurrRunner runner, uint handle,
            Func<LK, PurrPacket, PurrRunner, CK, CK> key, Func<LV, PurrPacket, PurrRunner, CV, CV> value)
            where LK : unmanaged where LV : unmanaged
        {
            var keysBefore = KeysBefore<CK>.Items;
            var valuesBefore = Before<CV>.Items;
            var keyStart = keysBefore.Count;
            var valueStart = valuesBefore.Count;
            foreach (var pair in map)
            {
                keysBefore.Add(pair.Key);
                valuesBefore.Add(pair.Value);
            }
            var had = keysBefore.Count - keyStart;
            map.Clear();
            var count = Counted(packet, handle, (uint)sizeof(LK), (uint)sizeof(LV), out var keys, out var values);
            for (var i = 0; i < count; i++)
            {
                var k = key(((LK*)keys)[i], packet, runner, i < had ? keysBefore[keyStart + i] : default);
                if (k != null) map[k] = value(((LV*)values)[i], packet, runner, i < had ? valuesBefore[valueStart + i] : default);
            }
            keysBefore.RemoveRange(keyStart, keysBefore.Count - keyStart);
            valuesBefore.RemoveRange(valueStart, valuesBefore.Count - valueStart);
        }

        public static Dictionary<CK, CV> Map<LK, LV, CK, CV>(PurrPacket packet, PurrRunner runner, uint handle,
            Func<LK, PurrPacket, PurrRunner, CK> key, Func<LV, PurrPacket, PurrRunner, CV> value, Dictionary<CK, CV> into = null)
            where LK : unmanaged where LV : unmanaged
        {
            if (PurrHoldsItself<CV>.Is) return PurrMapAgain<LK, LV, CK, CV>.Read(packet, runner, handle, key, value, null, null, into);
            var map = into ?? new Dictionary<CK, CV>();
            Fill(map, packet, runner, handle, key, value);
            return map;
        }

        internal static void Fill<LK, LV, CK, CV>(Dictionary<CK, CV> map, PurrPacket packet, PurrRunner runner, uint handle,
            Func<LK, PurrPacket, PurrRunner, CK> key, Func<LV, PurrPacket, PurrRunner, CV> value)
            where LK : unmanaged where LV : unmanaged
        {
            map.Clear();
            var count = Counted(packet, handle, (uint)sizeof(LK), (uint)sizeof(LV), out var keys, out var values);
            for (var i = 0; i < count; i++)
            {
                var k = key(((LK*)keys)[i], packet, runner);
                if (k != null) map[k] = value(((LV*)values)[i], packet, runner);
            }
        }

        // A map's or set's entry: its count, its keys after 8 bytes, its values after them (to 8 bytes); 0 where it
        // doesn't hold what it says.
        static int Counted(PurrPacket packet, uint handle, uint keySize, uint valueSize, out byte* keys, out byte* values)
        {
            keys = values = null;
            uint length = 0;
            var at = packet != null ? packet.Bytes(handle, out length) : null;
            if (at == null || length < 8) return 0;
            var count = *(uint*)at;
            var keyBytes = ((ulong)count * keySize + 7) & ~7ul;
            if (8 + keyBytes + (ulong)count * valueSize > length) return 0;
            keys = at + 8;
            values = at + 8 + keyBytes;
            return (int)count;
        }

        public static PurrGrid2<C> Grid2<L, C>(PurrPacket packet, PurrRunner runner, uint handle, Func<L, PurrPacket, PurrRunner, C> conv,
            PurrGrid2<C> into = null) where L : unmanaged
        {
            var grid = into ?? new PurrGrid2<C>();
            Fill(grid, packet, runner, handle, conv);
            return grid;
        }

        public static PurrGrid3<C> Grid3<L, C>(PurrPacket packet, PurrRunner runner, uint handle, Func<L, PurrPacket, PurrRunner, C> conv,
            PurrGrid3<C> into = null) where L : unmanaged
        {
            var grid = into ?? new PurrGrid3<C>();
            Fill(grid, packet, runner, handle, conv);
            return grid;
        }

        // A grid's chunks into the arrays it has for them: a chunk it had keeps its array, one that's new gets one, and
        // one the grid has no more goes. Cells laid out as Unity code has them are copied whole.
        static void Fill<L, C>(PurrGrid<C> grid, PurrPacket packet, PurrRunner runner, uint handle, Func<L, PurrPacket, PurrRunner, C> conv)
            where L : unmanaged
        {
            if (!grid.Begin(packet, handle, (uint)sizeof(L), out var at, out var count, out var cells, out var each)) return;
            var same = typeof(L) == typeof(C);
            for (var c = 0; c < count; c++)
            {
                var chunk = at + 48 + (long)c * each;
                var position = (int*)chunk;
                var from = (L*)(chunk + 16);
                var values = grid.Chunk(position[0], position[1], position[2], cells);
                if (same)
                {
                    fixed (L* to = (L[])(object)values) Buffer.MemoryCopy(from, to, (long)cells * sizeof(L), (long)cells * sizeof(L));
                    continue;
                }
                for (var i = 0; i < cells; i++) values[i] = conv(from[i], packet, runner);
            }
            grid.End(count);
        }

        // A grid's entry of the packet, its header checked, for a reader of its own (PurrNet.Cheetah.Runtime.CSharp's, into game
        // C#'s PurrNet.Cheetah.Grid2): false for none or one that isn't what it says; else its chunks from `at` + 48, `count` of
        // them of `cells` cells, `each` bytes apart, each 1 << `shift` cells along each axis, and the grid's size
        // (0 on an open axis). A chunk is its place (3 ints) and its cells after 16 bytes.
        public static bool GridEntry(PurrPacket packet, uint handle, uint cellSize, out byte* at, out int count, out int cells, out int each,
            out Vector3Int shift, out Vector3Int size)
        {
            count = cells = each = 0;
            shift = size = default;
            uint length = 0;
            at = packet != null ? packet.Bytes(handle, out length) : null;
            var head = (int*)at;
            if (at == null || length < 48 || head[1] != cellSize || head[2] < 0 || head[2] > 12 || head[3] < 0 || head[3] > 12
                || head[4] < 0 || head[4] > 12 || head[2] + head[3] + head[4] > 24)
            {
                return false;
            }
            cells = 1 << (head[2] + head[3] + head[4]);
            each = 16 + (int)(((long)cells * cellSize + 7) & ~7L);
            count = head[8];
            if (count < 0 || 48 + (long)count * each > length)
            {
                count = 0;
                return false;
            }
            shift = new Vector3Int(head[2], head[3], head[4]);
            size = new Vector3Int(head[5], head[6], head[7]);
            return true;
        }

        // A fixed-length array, `length` elements at `at` (its Value's bytes)
        public static C[] Array<L, C>(PurrPacket packet, PurrRunner runner, byte* at, int length, Func<L, PurrPacket, PurrRunner, C> conv,
            C[] into = null) where L : unmanaged
        {
            var items = into != null && into.Length == length ? into : new C[length];
            for (var i = 0; i < length; i++) items[i] = conv(((L*)at)[i], packet, runner);
            return items;
        }

        // ...each element read into the one the array had there (`had`)
        public static C[] Array<L, C>(PurrPacket packet, PurrRunner runner, byte* at, int length, Func<L, PurrPacket, PurrRunner, C, C> conv,
            C[] into = null) where L : unmanaged
        {
            var items = into != null && into.Length == length ? into : new C[length];
            for (var i = 0; i < length; i++) items[i] = conv(((L*)at)[i], packet, runner, items[i]);
            return items;
        }
    }

    // Whether a struct of the generated package's comes to another of its own through a list or a map it has
    // (`struct Node { List<Node> next; }`), so that one can hold itself
    internal static class PurrHoldsItself<C>
    {
        internal static readonly bool Is = typeof(C).IsValueType && !typeof(C).IsPrimitive && !typeof(C).IsEnum && Reaches(typeof(C), new HashSet<Type>());

        static bool Reaches(Type type, HashSet<Type> seen)
        {
            foreach (var field in type.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic))
                if (Comes(field.FieldType, seen)) return true;
            return false;
        }

        static bool Comes(Type type, HashSet<Type> seen)
        {
            if (type == typeof(C)) return true;
            if (type.IsArray) return Comes(type.GetElementType(), seen);
            if (type.IsPrimitive || type.IsEnum || type.IsPointer || !seen.Add(type)) return false;
            if (type.IsGenericType)
            {
                foreach (var of in type.GetGenericArguments())
                    if (Comes(of, seen)) return true;
                return false;
            }
            return type.IsValueType && Reaches(type, seen);
        }
    }

    // A list and a map of such (PurrAround): one that holds itself is one object, and each is filled after what holds it
    internal sealed unsafe class PurrListAgain<L, C> : IPurrAgain where L : unmanaged
    {
        static readonly PurrListAgain<L, C> one = new PurrListAgain<L, C>();
        static Func<L, PurrPacket, PurrRunner, C> anew;
        static Func<L, PurrPacket, PurrRunner, C, C> over;

        internal static List<C> Read(PurrPacket packet, PurrRunner runner, uint handle, Func<L, PurrPacket, PurrRunner, C> conv,
            Func<L, PurrPacket, PurrRunner, C, C> into, List<C> had)
        {
            var all = PurrAround.Here;
            handle &= ~PurrPacket.Again;
            if (handle != 0 && all.Read.TryGetValue(handle, out var known) && known is List<C> it) return it;
            var items = had == null || all.Given.Contains(had) ? new List<C>() : had;
            anew = conv;
            over = into;
            all.Fill(one, handle, (IntPtr)(long)handle, items, packet, runner);
            return items;
        }

        void IPurrAgain.Is(object made) { }
        bool IPurrAgain.SameAs(object a, object b) => false;

        void IPurrAgain.Fill(object value, byte* at, PurrPacket packet, PurrRunner runner)
        {
            if (over != null) PurrRead.Fill((List<C>)value, packet, runner, (uint)(ulong)at, over);
            else PurrRead.Fill((List<C>)value, packet, runner, (uint)(ulong)at, anew);
        }
    }

    internal sealed unsafe class PurrMapAgain<LK, LV, CK, CV> : IPurrAgain where LK : unmanaged where LV : unmanaged
    {
        static readonly PurrMapAgain<LK, LV, CK, CV> one = new PurrMapAgain<LK, LV, CK, CV>();
        static Func<LK, PurrPacket, PurrRunner, CK> anewKey;
        static Func<LV, PurrPacket, PurrRunner, CV> anew;
        static Func<LK, PurrPacket, PurrRunner, CK, CK> overKey;
        static Func<LV, PurrPacket, PurrRunner, CV, CV> over;

        internal static Dictionary<CK, CV> Read(PurrPacket packet, PurrRunner runner, uint handle, Func<LK, PurrPacket, PurrRunner, CK> key,
            Func<LV, PurrPacket, PurrRunner, CV> conv, Func<LK, PurrPacket, PurrRunner, CK, CK> intoKey, Func<LV, PurrPacket, PurrRunner, CV, CV> into,
            Dictionary<CK, CV> had)
        {
            var all = PurrAround.Here;
            handle &= ~PurrPacket.Again;
            if (handle != 0 && all.Read.TryGetValue(handle, out var known) && known is Dictionary<CK, CV> it) return it;
            var map = had == null || all.Given.Contains(had) ? new Dictionary<CK, CV>() : had;
            anewKey = key;
            anew = conv;
            overKey = intoKey;
            over = into;
            all.Fill(one, handle, (IntPtr)(long)handle, map, packet, runner);
            return map;
        }

        void IPurrAgain.Is(object made) { }
        bool IPurrAgain.SameAs(object a, object b) => false;

        void IPurrAgain.Fill(object value, byte* at, PurrPacket packet, PurrRunner runner)
        {
            if (over != null) PurrRead.Fill((Dictionary<CK, CV>)value, packet, runner, (uint)(ulong)at, overKey, over);
            else PurrRead.Fill((Dictionary<CK, CV>)value, packet, runner, (uint)(ulong)at, anewKey, anew);
        }
    }

    // Purr's Set<T>: its keys in the order they were added. Serializable, so a component's set is authored in Unity.
    [Serializable]
    public sealed class PurrSet<T> : IEnumerable<T>
    {
        [SerializeField] List<T> items = new List<T>();
        [NonSerialized] HashSet<T> lookup;

        public int Count => items.Count;

        internal List<T> Items => items; // In its order, as authored (what a local write takes)

        public bool Contains(T item)
        {
            lookup ??= new HashSet<T>(items);
            return lookup.Contains(item);
        }

        public bool Add(T item)
        {
            if (Contains(item)) return false;
            items.Add(item);
            lookup.Add(item);
            return true;
        }

        public bool Remove(T item)
        {
            if (!Contains(item)) return false;
            items.Remove(item);
            lookup.Remove(item);
            return true;
        }

        public void Clear()
        {
            items.Clear();
            lookup?.Clear();
        }

        public List<T>.Enumerator GetEnumerator() => items.GetEnumerator();
        IEnumerator<T> IEnumerable<T>.GetEnumerator() => items.GetEnumerator();
        IEnumerator IEnumerable.GetEnumerator() => items.GetEnumerator();
    }

    // Purr's Grid2<T> and Grid3<T> as a view packet has them: the chunks it has, a cell anywhere else zero (default).
    public abstract unsafe class PurrGrid<T>
    {
        sealed class Held
        {
            public T[] values;
            public int read; // The read that last had it
        }

        readonly Dictionary<(int, int, int), Held> chunks = new Dictionary<(int, int, int), Held>();
        readonly List<(int, int, int)> gone = new List<(int, int, int)>();
        protected int shiftX, shiftY, shiftZ;
        int reads;

        // Cells along each axis, 0 where it's open
        public Vector3Int Size { get; private set; }

        public int ChunkCount => chunks.Count;

        // A read's start: the packet's entry of `handle`, its header checked. False, the grid empty, for none or one
        // that isn't what it says; else its chunks from `at` + 48, `count` of them of `cells` cells, `each` bytes apart.
        internal bool Begin(PurrPacket packet, uint handle, uint cellSize, out byte* at, out int count, out int cells, out int each)
        {
            if (!PurrRead.GridEntry(packet, handle, cellSize, out at, out count, out cells, out each, out var shift, out var size))
            {
                chunks.Clear();
                return false;
            }
            if (shiftX != shift.x || shiftY != shift.y || shiftZ != shift.z) chunks.Clear(); // Chunks of another size
            shiftX = shift.x;
            shiftY = shift.y;
            shiftZ = shift.z;
            Size = size;
            reads++;
            return true;
        }

        // The cells of the chunk at a position, for this read to fill: the array it had, or a new one.
        internal T[] Chunk(int x, int y, int z, int cells)
        {
            if (!chunks.TryGetValue((x, y, z), out var held) || held.values.Length != cells)
            {
                chunks[(x, y, z)] = held = new Held { values = new T[cells] };
            }
            held.read = reads;
            return held.values;
        }

        // A read's end, having filled `count` chunks: those it didn't have go.
        internal void End(int count)
        {
            if (chunks.Count == count) return;
            gone.Clear();
            foreach (var pair in chunks)
            {
                if (pair.Value.read != reads) gone.Add(pair.Key);
            }
            foreach (var key in gone) chunks.Remove(key);
        }

        protected T At(int x, int y, int z)
        {
            if ((Size.x > 0 && (uint)x >= (uint)Size.x) || (Size.y > 0 && (uint)y >= (uint)Size.y) || (Size.z > 0 && (uint)z >= (uint)Size.z))
            {
                return default;
            }
            if (!chunks.TryGetValue((x >> shiftX, y >> shiftY, z >> shiftZ), out var held)) return default;
            var place = (x & ((1 << shiftX) - 1)) | (y & ((1 << shiftY) - 1)) << shiftX | (z & ((1 << shiftZ) - 1)) << (shiftX + shiftY);
            return held.values[place];
        }
    }

    public sealed class PurrGrid2<T> : PurrGrid<T>
    {
        public T this[int x, int y] => At(x, y, 0);
        public T this[Vector2Int at] => At(at.x, at.y, 0);
    }

    public sealed class PurrGrid3<T> : PurrGrid<T>
    {
        public T this[int x, int y, int z] => At(x, y, z);
        public T this[Vector3Int at] => At(at.x, at.y, at.z);
    }
}
