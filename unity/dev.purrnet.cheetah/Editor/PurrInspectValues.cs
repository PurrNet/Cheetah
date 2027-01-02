using System;
using System.Collections.Generic;
using System.Text;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Editor
{
    // A value of the game's, read from the inspected packet (PurrRunner.Inspect) as the schema lays it out, and
    // written back as purr_embed_match_field and purr_embed_local_field take one: its bytes,
    // then its text and containers (a u32 count, an {offset, length} each, their bytes), each held as its entry's place
    // + 1, 0 for empty, 0xFFFFFFFF for one left as it is.
    internal sealed class PurrValueType
    {
        internal enum Kind { Int, UInt, Long, Float, Double, Bool, Byte, Char, Enum, Struct, Text, Entity, List, Map, Set, Grid, Array, Plain }

        public Kind kind;
        public string name;   // As the schema names it
        public int dim = 1;   // Numbers: how many
        public int count;     // An array's elements
        public bool one;      // A list of none or one, which is one object of the game's or null
        public uint size;     // Its bytes in a value
        public int @struct = -1; // A struct's type index
        public PurrSchemaEnum @enum;
        public PurrValueType element, key, value; // A list's, an array's, a map's or a set's
    }

    // What the values of one schema are, by its shapes, made as they're first asked for
    internal sealed class PurrValueTypes
    {
        public readonly PurrSchema schema;
        readonly PurrValueType[] made;

        public PurrValueTypes(PurrSchema schema)
        {
            this.schema = schema;
            made = new PurrValueType[schema.shapes.Length];
        }

        // A field's type
        public PurrValueType Of(PurrSchemaField f) => At(f.shape) ?? new PurrValueType { kind = PurrValueType.Kind.Plain, name = f.type, size = f.size };

        // The type of the shape `index`: null for none
        public PurrValueType At(int index)
        {
            var shape = schema.Shape(index);
            if (shape == null) return null;
            return made[index] ??= Make(shape, index);
        }

        PurrValueType Make(PurrSchemaShape shape, int index)
        {
            // "Map<int, Entity>#map-order-2" is a Map<int, Entity>
            var mark = shape.type.IndexOf('#');
            var t = new PurrValueType { kind = PurrValueType.Kind.Plain, name = mark < 0 ? shape.type : shape.type.Substring(0, mark), size = shape.size };
            var dim = Math.Max(1, (int)shape.dim);
            // What it holds is before it in the table, so no table goes round
            var item = shape.item < index ? At(shape.item) : null;
            var value = shape.value < index ? At(shape.value) : null;
            switch (shape.kind)
            {
                case "bool": Numbers(PurrValueType.Kind.Bool, 1); break;
                case "byte": Numbers(PurrValueType.Kind.Byte, 1); break;
                case "char": Numbers(PurrValueType.Kind.Char, 1); break;
                case "int": Numbers(PurrValueType.Kind.Int, dim); break;
                case "player": Numbers(PurrValueType.Kind.UInt, 1); break;
                case "long": Numbers(PurrValueType.Kind.Long, 1); break;
                case "float": Numbers(PurrValueType.Kind.Float, dim); break;
                case "double": Numbers(PurrValueType.Kind.Double, dim); break;
                case "quaternion": case "color": case "rect": Numbers(PurrValueType.Kind.Float, 4); break;
                case "matrix": Numbers(PurrValueType.Kind.Float, dim * dim); break;
                case "doubleMatrix": Numbers(PurrValueType.Kind.Double, dim * dim); break;
                case "enum": case "prefab":
                    if ((uint)shape.@ref >= (uint)schema.enums.Length) break;
                    t.kind = PurrValueType.Kind.Enum;
                    t.@enum = schema.enums[shape.@ref];
                    break;
                case "struct": case "optional":
                    if (schema.Type(shape.@ref) == null) break;
                    t.kind = PurrValueType.Kind.Struct;
                    t.@struct = shape.@ref;
                    break;
                case "text": t.kind = PurrValueType.Kind.Text; break;
                case "entity": case "localEntity": t.kind = PurrValueType.Kind.Entity; break;
                case "list" when item != null:
                    t.kind = PurrValueType.Kind.List;
                    t.element = item;
                    t.one = PurrCodecs.IsOne(shape);
                    break;
                case "array" when item != null && item.size * shape.count == shape.size:
                    t.kind = PurrValueType.Kind.Array;
                    t.element = item;
                    t.count = (int)shape.count;
                    break;
                case "set" when item != null:
                    t.kind = PurrValueType.Kind.Set;
                    t.key = item;
                    break;
                case "map" when item != null && value != null:
                    t.kind = PurrValueType.Kind.Map;
                    t.key = item;
                    t.value = value;
                    break;
                case "grid": t.kind = PurrValueType.Kind.Grid; break;
            }
            return t;

            void Numbers(PurrValueType.Kind kind, int many)
            {
                t.kind = kind;
                t.dim = many;
            }
        }
    }

    // A value read whole, as a tree: what's drawn and changed, and what's written back
    internal sealed class PurrValue
    {
        public PurrValueType type;
        public byte[] bytes;     // Numbers, bools, enums, entities, and what's plain: its bytes; a struct's own (what of it isn't a child)
        public string text;      // Text
        public List<(PurrSchemaField field, PurrValue value)> fields; // A struct's
        public List<PurrValue> items;  // A list's or an array's elements, a set's keys, a map's keys
        public List<PurrValue> values; // A map's values
        public uint kept;        // A grid's handle in the packet, kept as it is
        public int gridChunks;
        public bool again;       // A list, a map or an object that's in this value already, or is too deep in it: not read here

        // Whether something in it isn't read, so what's here isn't the whole of it
        public bool HasAgain()
        {
            return again || (fields?.Exists(f => f.value.HasAgain()) ?? false) || (items?.Exists(v => v.HasAgain()) ?? false) || (values?.Exists(v => v.HasAgain()) ?? false);
        }

        const int Deepest = 64;

        public static unsafe PurrValue Read(PurrValueTypes types, PurrValueType t, byte* at, PurrPacket packet) => Read(types, t, at, packet, new HashSet<uint>(), 0);

        // `met`: the lists, maps and objects the value had so far. `depth`: what it is in
        static unsafe PurrValue Read(PurrValueTypes types, PurrValueType t, byte* at, PurrPacket packet, HashSet<uint> met, int depth)
        {
            bool Again(uint handle) => depth >= Deepest || (handle != 0 && !met.Add(handle & ~PurrPacket.Again));
            var v = new PurrValue { type = t };
            switch (t.kind)
            {
                case PurrValueType.Kind.Text:
                    v.text = packet.Text(*(uint*)at);
                    return v;
                case PurrValueType.Kind.List:
                {
                    v.items = new List<PurrValue>();
                    if (v.again = Again(*(uint*)at)) return v;
                    var each = t.element.size;
                    var bytes = packet.Bytes(*(uint*)at, out var length);
                    if (bytes == null || each == 0) return v;
                    for (uint i = 0; i + each <= length; i += each) v.items.Add(Read(types, t.element, bytes + i, packet, met, depth + 1));
                    return v;
                }
                case PurrValueType.Kind.Array:
                    v.items = new List<PurrValue>(t.count);
                    for (var i = 0; i < t.count; i++) v.items.Add(Read(types, t.element, at + i * t.element.size, packet, met, depth + 1));
                    return v;
                case PurrValueType.Kind.Map:
                case PurrValueType.Kind.Set:
                {
                    v.items = new List<PurrValue>();
                    if (t.kind == PurrValueType.Kind.Map) v.values = new List<PurrValue>();
                    if (v.again = Again(*(uint*)at)) return v;
                    var bytes = packet.Bytes(*(uint*)at, out var length);
                    if (bytes == null || length < 8) return v;
                    var count = *(uint*)bytes;
                    var keySize = t.key.size;
                    var valueSize = t.value?.size ?? 0;
                    var keyBytes = ((ulong)count * keySize + 7) & ~7ul;
                    if (8 + keyBytes + (ulong)count * valueSize > length) return v;
                    for (uint i = 0; i < count; i++)
                    {
                        v.items.Add(Read(types, t.key, bytes + 8 + i * keySize, packet, met, depth + 1));
                        if (v.values != null) v.values.Add(Read(types, t.value, bytes + 8 + (uint)keyBytes + i * valueSize, packet, met, depth + 1));
                    }
                    return v;
                }
                case PurrValueType.Kind.Grid:
                {
                    v.kept = *(uint*)at;
                    var bytes = packet.Bytes(v.kept, out var length);
                    v.gridChunks = bytes != null && length >= 48 ? ((int*)bytes)[8] : 0;
                    return v;
                }
                case PurrValueType.Kind.Struct:
                {
                    v.bytes = Copy(at, t.size);
                    v.fields = new List<(PurrSchemaField, PurrValue)>();
                    foreach (var f in types.schema.types[t.@struct].fields)
                    {
                        if (f.offset + f.size > t.size) continue;
                        v.fields.Add((f, Read(types, types.Of(f), at + f.offset, packet, met, depth + 1)));
                    }
                    return v;
                }
                default:
                    v.bytes = Copy(at, t.size);
                    return v;
            }
        }

        static unsafe byte[] Copy(byte* at, uint size)
        {
            var bytes = new byte[size];
            for (var i = 0; i < bytes.Length; i++) bytes[i] = at[i];
            return bytes;
        }

        // The value written as purr_embed_*_field takes it: its bytes, then the entries of its text and containers
        public byte[] Write()
        {
            var w = new Writer();
            var top = new byte[type.size];
            w.Put(this, top, 0);
            return w.Finish(top);
        }

        sealed class Writer
        {
            readonly List<byte[]> entries = new List<byte[]>();

            int Entry(byte[] bytes)
            {
                if (bytes == null || bytes.Length == 0) return 0;
                entries.Add(bytes);
                return entries.Count;
            }

            // `v` into `into` at `at`
            public void Put(PurrValue v, byte[] into, int at)
            {
                var t = v.type;
                switch (t.kind)
                {
                    case PurrValueType.Kind.Text:
                        Handle(into, at, Entry(string.IsNullOrEmpty(v.text) ? null : Encoding.UTF8.GetBytes(v.text)));
                        return;
                    case PurrValueType.Kind.List:
                    {
                        var each = (int)t.element.size;
                        var bytes = new byte[v.items.Count * each];
                        for (var i = 0; i < v.items.Count; i++) Put(v.items[i], bytes, i * each);
                        Handle(into, at, Entry(bytes));
                        return;
                    }
                    case PurrValueType.Kind.Array:
                        for (var i = 0; i < v.items.Count; i++) Put(v.items[i], into, at + i * (int)t.element.size);
                        return;
                    case PurrValueType.Kind.Map:
                    case PurrValueType.Kind.Set:
                    {
                        if (v.items.Count == 0)
                        {
                            Handle(into, at, 0);
                            return;
                        }
                        var keySize = (int)t.key.size;
                        var valueSize = (int)(t.value?.size ?? 0);
                        var keyBytes = (v.items.Count * keySize + 7) & ~7;
                        var bytes = new byte[8 + keyBytes + v.items.Count * valueSize];
                        BitConverter.GetBytes((uint)v.items.Count).CopyTo(bytes, 0);
                        for (var i = 0; i < v.items.Count; i++)
                        {
                            Put(v.items[i], bytes, 8 + i * keySize);
                            if (v.values != null) Put(v.values[i], bytes, 8 + keyBytes + i * valueSize);
                        }
                        Handle(into, at, Entry(bytes));
                        return;
                    }
                    case PurrValueType.Kind.Grid:
                        // Left as it is: a grid's cells aren't changed here. Inside a container that's no grid at all,
                        // which the drawing says
                        Handle(into, at, unchecked((int)0xFFFFFFFFu));
                        return;
                    case PurrValueType.Kind.Struct:
                        Array.Copy(v.bytes, 0, into, at, Math.Min(v.bytes.Length, into.Length - at));
                        foreach (var (field, value) in v.fields) Put(value, into, at + (int)field.offset);
                        return;
                    default:
                        Array.Copy(v.bytes, 0, into, at, Math.Min(v.bytes.Length, into.Length - at));
                        return;
                }
            }

            // A handle's slot: its first four bytes, the rest zero
            static void Handle(byte[] into, int at, int handle)
            {
                BitConverter.GetBytes(handle).CopyTo(into, at);
            }

            // With no text or container, the value alone: a field of plain bytes is taken as exactly its size
            public byte[] Finish(byte[] top)
            {
                if (entries.Count == 0) return top;
                var head = 4 + entries.Count * 8;
                var total = top.Length + head;
                foreach (var e in entries) total += e.Length;
                var all = new byte[total];
                top.CopyTo(all, 0);
                var at = top.Length;
                BitConverter.GetBytes((uint)entries.Count).CopyTo(all, at);
                var offset = 0u;
                for (var i = 0; i < entries.Count; i++)
                {
                    BitConverter.GetBytes(offset).CopyTo(all, at + 4 + i * 8);
                    BitConverter.GetBytes((uint)entries[i].Length).CopyTo(all, at + 8 + i * 8);
                    offset += (uint)entries[i].Length;
                }
                var into = at + head;
                foreach (var e in entries)
                {
                    e.CopyTo(all, into);
                    into += e.Length;
                }
                return all;
            }
        }

        // A new element for a list, a key for a map or a set: zeros, its text and containers empty
        public static PurrValue Zero(PurrValueTypes types, PurrValueType t)
        {
            var v = new PurrValue { type = t };
            switch (t.kind)
            {
                case PurrValueType.Kind.Text: v.text = ""; break;
                case PurrValueType.Kind.List:
                case PurrValueType.Kind.Set: v.items = new List<PurrValue>(); break;
                case PurrValueType.Kind.Map: v.items = new List<PurrValue>(); v.values = new List<PurrValue>(); break;
                case PurrValueType.Kind.Array:
                    v.items = new List<PurrValue>(t.count);
                    for (var i = 0; i < t.count; i++) v.items.Add(Zero(types, t.element));
                    break;
                case PurrValueType.Kind.Grid: break;
                case PurrValueType.Kind.Struct:
                    v.bytes = new byte[t.size];
                    v.fields = new List<(PurrSchemaField, PurrValue)>();
                    foreach (var f in types.schema.types[t.@struct].fields)
                    {
                        if (f.offset + f.size <= t.size) v.fields.Add((f, Zero(types, types.Of(f))));
                    }
                    break;
                default: v.bytes = new byte[t.size]; break;
            }
            return v;
        }

        // Whether two values are the same: a set's or a map's key added twice is refused
        public bool Same(PurrValue other)
        {
            var a = Write();
            var b = other.Write();
            if (a.Length != b.Length) return false;
            for (var i = 0; i < a.Length; i++)
            {
                if (a[i] != b[i]) return false;
            }
            return true;
        }
    }
}
