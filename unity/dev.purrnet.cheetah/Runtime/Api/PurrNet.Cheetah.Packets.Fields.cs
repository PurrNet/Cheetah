// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// A packet's struct as bytes and back (PurrNet.Cheetah.Packets.cs). Its fields go in the order of their names, which every
// machine agrees on, each as few bytes as it needs with nothing between them. What reads and writes a type is made once,
// by its fields, and then boxes nothing: a voice chat sends 50 a second. The bytes that come are another player's, so
// nothing in them is believed: a length past what is left ends the reading.

using System;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Text;
#if !UNITY_5_3_OR_NEWER
using System.Reflection.Emit;
#endif

namespace PurrNet.Cheetah
{
    internal sealed class PacketWriter
    {
        internal byte[] bytes = new byte[Packets.MostBytes];
        internal int size;
        internal string wrong; // What is in it that no packet holds, after the packet's name: null for nothing

        internal void Clear()
        {
            size = 0;
            wrong = null;
        }

        const string NotFinite = "has a number that is NaN or infinite";

        // Past what a packet holds too, so it can be said how many bytes one takes
        internal int Room(int count)
        {
            if (size + count > bytes.Length) Array.Resize(ref bytes, Math.Max(size + count, bytes.Length * 2));
            var at = size;
            size += count;
            return at;
        }

        internal void Bits(ulong bits, int count)
        {
            var at = Room(count);
            for (var i = 0; i < count; i++) bytes[at + i] = (byte)(bits >> (8 * i));
        }

        internal void Float(float value)
        {
            if (float.IsNaN(value) || float.IsInfinity(value)) wrong ??= NotFinite;
            Bits(unchecked((uint)BitConverter.SingleToInt32Bits(value)), 4);
        }

        internal void Double(double value)
        {
            if (double.IsNaN(value) || double.IsInfinity(value)) wrong ??= NotFinite;
            Bits(unchecked((ulong)BitConverter.DoubleToInt64Bits(value)), 8);
        }

        // A small number in few bytes: 7 bits in each, the last without its top bit
        internal void Count(uint value)
        {
            for (; value >= 0x80u; value >>= 7) Bits(value | 0x80u, 1);
            Bits(value, 1);
        }

        internal void Bytes(byte[] value)
        {
            Count(value == null ? 0u : (uint)value.Length + 1u);
            if (value != null) Buffer.BlockCopy(value, 0, bytes, Room(value.Length), value.Length);
        }

        internal void Text(string value)
        {
            if (value == null)
            {
                Count(0u);
                return;
            }
            var length = Encoding.UTF8.GetByteCount(value);
            Count((uint)length + 1u);
            Encoding.UTF8.GetBytes(value, 0, value.Length, bytes, Room(length));
        }
    }

    internal sealed class PacketReader
    {
        byte[] bytes;
        int at, end;
        bool wrong;

        internal void Start(byte[] from, int size)
        {
            bytes = from;
            at = 0;
            end = size;
            wrong = false;
        }

        // Everything was read as it was written
        internal bool Whole => !wrong && at == end;
        internal int Left => wrong ? 0 : end - at;

        internal void Wrong() => wrong = true;

        internal ulong Bits(int count)
        {
            if (count > Left)
            {
                wrong = true;
                return 0;
            }
            ulong bits = 0;
            for (var i = 0; i < count; i++) bits |= (ulong)bytes[at + i] << (8 * i);
            at += count;
            return bits;
        }

        internal float Float()
        {
            var value = BitConverter.Int32BitsToSingle(unchecked((int)(uint)Bits(4)));
            if (!float.IsNaN(value) && !float.IsInfinity(value)) return value;
            wrong = true;
            return 0f;
        }

        internal double Double()
        {
            var value = BitConverter.Int64BitsToDouble(unchecked((long)Bits(8)));
            if (!double.IsNaN(value) && !double.IsInfinity(value)) return value;
            wrong = true;
            return 0d;
        }

        internal uint Count()
        {
            uint value = 0;
            for (var shift = 0; shift < 32; shift += 7)
            {
                var part = (uint)Bits(1);
                if (shift == 28 && part > 15u) break;
                value |= (part & 0x7fu) << shift;
                if (part < 0x80u) return value;
            }
            wrong = true;
            return 0;
        }

        // How many a list has, -1 for no list: each takes a byte at least, or it's no list anyone wrote
        internal int Length()
        {
            var count = Count();
            if (wrong || count == 0) return -1;
            if (count - 1u <= (uint)Left) return (int)(count - 1u);
            wrong = true;
            return -1;
        }

        internal byte[] Bytes()
        {
            var length = Length();
            if (length < 0) return null;
            var value = length == 0 ? Array.Empty<byte>() : new byte[length];
            Buffer.BlockCopy(bytes, at, value, 0, length);
            at += length;
            return value;
        }

        internal string Text()
        {
            var length = Length();
            if (length < 0) return null;
            var value = Encoding.UTF8.GetString(bytes, at, length);
            at += length;
            return value;
        }
    }

    // What writes a value of one C# type and reads it back. `Shape`: what it is, in the words every machine has for it
    internal abstract class PacketCodec
    {
        internal string Shape;
        internal virtual bool Empty => false; // Takes no byte
        internal abstract void WriteAny(PacketWriter w, object value);
        internal abstract object ReadAny(PacketReader r);
    }

    internal abstract class PacketCodec<F> : PacketCodec
    {
        internal abstract void Write(PacketWriter w, F value);
        internal abstract F Read(PacketReader r);
        internal override void WriteAny(PacketWriter w, object value) => Write(w, (F)value);
        internal override object ReadAny(PacketReader r) => Read(r);
    }

    // One that has its values boxed, as one that doesn't
    internal sealed class PacketUnboxed<F> : PacketCodec<F>
    {
        readonly PacketCodec of;

        public PacketUnboxed(PacketCodec of)
        {
            this.of = of;
            Shape = of.Shape;
        }

        internal override bool Empty => of.Empty;
        internal override void Write(PacketWriter w, F value) => of.WriteAny(w, value);
        internal override F Read(PacketReader r) => (F)of.ReadAny(r);
    }

    internal static class PacketCodecs
    {
        const int Deepest = 16;

        // What writes and reads a field that names an object of the engine's (a simulated class, a Transform), which goes as
        // its entity: null for a type that names none. The engine's runtime says it
        internal static Func<Type, PacketCodec> Reference;

        // A platform where .NET makes no code as it runs (Godot's iOS build) has no generic class it wasn't built with, and a
        // packet's fields are of the game's own types: each is read and written by reflection there (PacketAny...). Unity's
        // IL2CPP shares one class between them
#if UNITY_5_3_OR_NEWER
        internal static bool Boxes;
#else
        internal static bool Boxes = !RuntimeFeature.IsDynamicCodeSupported;
#endif

        static readonly Dictionary<Type, PacketCodec> plain = Plain();

        static Dictionary<Type, PacketCodec> Plain()
        {
            var all = new Dictionary<Type, PacketCodec>();
            void Add<F>(string shape, Action<PacketWriter, F> write, Func<PacketReader, F> read) => all[typeof(F)] = new PacketPlain<F>(shape, write, read);
            Add<bool>("bool", (w, v) => w.Bits(v ? 1u : 0u, 1), r => r.Bits(1) != 0);
            Add<sbyte>("i8", (w, v) => w.Bits(unchecked((byte)v), 1), r => unchecked((sbyte)r.Bits(1)));
            Add<byte>("u8", (w, v) => w.Bits(v, 1), r => (byte)r.Bits(1));
            Add<short>("i16", (w, v) => w.Bits(unchecked((ushort)v), 2), r => unchecked((short)r.Bits(2)));
            Add<ushort>("u16", (w, v) => w.Bits(v, 2), r => (ushort)r.Bits(2));
            Add<char>("char", (w, v) => w.Bits(v, 2), r => (char)r.Bits(2));
            Add<int>("i32", (w, v) => w.Bits(unchecked((uint)v), 4), r => unchecked((int)r.Bits(4)));
            Add<uint>("u32", (w, v) => w.Bits(v, 4), r => (uint)r.Bits(4));
            Add<long>("i64", (w, v) => w.Bits(unchecked((ulong)v), 8), r => unchecked((long)r.Bits(8)));
            Add<ulong>("u64", (w, v) => w.Bits(v, 8), r => r.Bits(8));
            Add<float>("f32", (w, v) => w.Float(v), r => r.Float());
            Add<double>("f64", (w, v) => w.Double(v), r => r.Double());
            Add<string>("text", (w, v) => w.Text(v), r => r.Text());
            Add<byte[]>("[u8]", (w, v) => w.Bytes(v), r => r.Bytes());
            // (.NET names their private fields as each runtime likes, so they go by what they mean)
            Add<DateTime>("date", (w, v) => w.Bits(unchecked((ulong)v.ToBinary()), 8), r => Date(unchecked((long)r.Bits(8))));
            Add<TimeSpan>("span", (w, v) => w.Bits(unchecked((ulong)v.Ticks), 8), r => new TimeSpan(unchecked((long)r.Bits(8))));
            Add<Guid>("guid", (w, v) => w.Bytes(v.ToByteArray()), r => r.Bytes() is { Length: 16 } bytes ? new Guid(bytes) : default);
            // A player goes as their place in the match, and is who has it on the machine that hears
            Add<PlayerID>("player", (w, v) => w.Count(Packets.Carrier.PlaceOf(v)), r => Packets.Carrier.PlayerAt(r.Count()));
            return all;
        }

        static DateTime Date(long bits)
        {
            try
            {
                return DateTime.FromBinary(bits);
            }
            catch (ArgumentException)
            {
                return default; // No date anyone wrote
            }
        }

        internal static PacketCodec<T> For<T>() where T : struct
        {
            var made = Make(typeof(T), typeof(T).Name, 0);
            return made as PacketCodec<T> ?? new PacketUnboxed<T>(made);
        }

        // `where`: the field it's for, by its path from the packet
        static PacketCodec Make(Type type, string where, int depth)
        {
            if (depth > Deepest) throw No(where, $"is nested more than {Deepest} levels deep");
            if (plain.TryGetValue(type, out var known)) return known;
            if (type.IsEnum)
            {
                var number = Enum.GetUnderlyingType(type);
                return Of(typeof(PacketEnum<,>), typeof(PacketAnyEnum), type, new[] { type, number }, plain[number].Shape, plain[number]);
            }
            if (type.IsArray && type.GetArrayRank() == 1)
            {
                var item = Item(type.GetElementType(), where, depth);
                return Of(typeof(PacketArray<>), typeof(PacketAnyList), type, new[] { type.GetElementType() }, "[" + item.Shape + "]", item);
            }
            var generic = type.IsGenericType ? type.GetGenericTypeDefinition() : null;
            var of = type.IsGenericType ? type.GetGenericArguments() : null;
            if (generic == typeof(Nullable<>))
            {
                var value = Make(of[0], where, depth + 1);
                return Of(typeof(PacketMaybe<>), typeof(PacketAnyMaybe), type, of, value.Shape + "?", value);
            }
            if (generic == typeof(List<>) || generic == typeof(HashSet<>))
            {
                var item = Item(of[0], where, depth);
                return generic == typeof(List<>)
                    ? Of(typeof(PacketList<>), typeof(PacketAnyList), type, of, "[" + item.Shape + "]", item)
                    : Of(typeof(PacketSet<>), typeof(PacketAnyList), type, of, "set<" + item.Shape + ">", item);
            }
            if (generic == typeof(Dictionary<,>))
            {
                PacketCodec key = Item(of[0], where, depth), value = Make(of[1], where + "'s values", depth + 1);
                return Of(typeof(PacketMap<,>), typeof(PacketAnyMap), type, of, "map<" + key.Shape + "," + value.Shape + ">", key, value);
            }
            if (Reference?.Invoke(type) is PacketCodec reference) return Typed(reference, type);
            if (!type.IsValueType || type.IsPrimitive || type.IsPointer || type.IsByRefLike) throw No(where, $"is a {type.Name}");
            return Struct(type, where, depth);
        }

        // Lists of what takes no bytes could say any length
        static PacketCodec Item(Type item, string where, int depth)
        {
            var made = Make(item, where + "'s items", depth + 1);
            if (made.Empty) throw No(where, $"is a list of {item.Name}, which has no fields");
            return made;
        }

        static PacketCodec Struct(Type type, string where, int depth)
        {
            var found = new List<FieldInfo>();
            // One laid over itself (Color32) has its bytes twice, once behind a private field
            var visible = type.IsExplicitLayout ? BindingFlags.Public : BindingFlags.Public | BindingFlags.NonPublic;
            foreach (var field in type.GetFields(BindingFlags.Instance | visible))
            {
#pragma warning disable SYSLIB0050 // [NonSerialized] is asked for, and nothing is serialized
                if (field.IsNotSerialized) continue;
#pragma warning restore SYSLIB0050
                if (!field.IsPublic && type.Namespace == "System") throw No(where, $"is a {type.Name}");
                found.Add(field);
            }
            found.Sort((a, b) => string.CompareOrdinal(a.Name, b.Name));
            var codecs = new PacketCodec[found.Count];
            var shape = new StringBuilder("{");
            for (var i = 0; i < codecs.Length; i++)
            {
                codecs[i] = Make(found[i].FieldType, where + "." + found[i].Name, depth + 1);
                if (i > 0) shape.Append(',');
                shape.Append(found[i].Name).Append(':').Append(codecs[i].Shape);
            }
            shape.Append('}');
            if (Boxes) return new PacketAnyStruct(type, found.ToArray(), codecs) { Shape = shape.ToString() };
            var fields = Array.CreateInstance(typeof(PacketField<>).MakeGenericType(type), codecs.Length);
            for (var i = 0; i < codecs.Length; i++) fields.SetValue(Activator.CreateInstance(typeof(PacketField<,>).MakeGenericType(type, found[i].FieldType), found[i], codecs[i]), i);
            var made = (PacketCodec)Activator.CreateInstance(typeof(PacketStruct<>).MakeGenericType(type), fields);
            made.Shape = shape.ToString();
            return made;
        }

        // `codec` of the types `of`, or `any` where a platform has none
        static PacketCodec Of(Type codec, Type any, Type type, Type[] of, string shape, params object[] with)
        {
            var made = (PacketCodec)(Boxes ? Activator.CreateInstance(any, Before(type, with)) : Activator.CreateInstance(codec.MakeGenericType(of), with));
            made.Shape = shape;
            return made;
        }

        static PacketCodec Typed(PacketCodec made, Type type)
        {
            if (Boxes) return made;
            return typeof(PacketCodec<>).MakeGenericType(type).IsInstanceOfType(made) ? made
                : (PacketCodec)Activator.CreateInstance(typeof(PacketUnboxed<>).MakeGenericType(type), made);
        }

        static object[] Before(object first, object[] others)
        {
            var all = new object[others.Length + 1];
            all[0] = first;
            others.CopyTo(all, 1);
            return all;
        }

        static Exception No(string where, string what) => new ArgumentException(
            $"{where} {what}, which a packet can't hold. Use numbers, bools, enums, text, players, entities, and arrays, lists and structs of those. A [NonSerialized] field isn't sent.");

        // A type's name in full, the same on every runtime: its own FullName has the version of the assemblies its type
        // arguments are of
        internal static string NameOf(Type type)
        {
            if (type.IsArray) return NameOf(type.GetElementType()) + "[]";
            if (!type.IsGenericType) return type.FullName;
            var definition = type.GetGenericTypeDefinition().FullName;
            var of = new List<string>();
            foreach (var one in type.GetGenericArguments()) of.Add(NameOf(one));
            return definition + "<" + string.Join(",", of) + ">";
        }
    }

    internal sealed class PacketPlain<F> : PacketCodec<F>
    {
        readonly Action<PacketWriter, F> write;
        readonly Func<PacketReader, F> read;

        internal PacketPlain(string shape, Action<PacketWriter, F> write, Func<PacketReader, F> read)
        {
            Shape = shape;
            this.write = write;
            this.read = read;
        }

        internal override void Write(PacketWriter w, F value) => write(w, value);
        internal override F Read(PacketReader r) => read(r);
    }

    // An enum goes as the number it is
    internal sealed class PacketEnum<E, N> : PacketCodec<E> where E : struct where N : struct
    {
        readonly PacketCodec<N> number;

#if UNITY_5_3_OR_NEWER
        [UnityEngine.Scripting.Preserve]
#endif
        public PacketEnum(PacketCodec<N> number) => this.number = number;

        internal override void Write(PacketWriter w, E value) => number.Write(w, PacketBits.As<E, N>(ref value));

        internal override E Read(PacketReader r)
        {
            var value = number.Read(r);
            return PacketBits.As<N, E>(ref value);
        }
    }

    internal sealed class PacketMaybe<F> : PacketCodec<F?> where F : struct
    {
        readonly PacketCodec<F> of;

#if UNITY_5_3_OR_NEWER
        [UnityEngine.Scripting.Preserve]
#endif
        public PacketMaybe(PacketCodec<F> of) => this.of = of;

        internal override void Write(PacketWriter w, F? value)
        {
            w.Bits(value.HasValue ? 1u : 0u, 1);
            if (value.HasValue) of.Write(w, value.Value);
        }

        internal override F? Read(PacketReader r) => r.Bits(1) != 0 ? of.Read(r) : (F?)null;
    }

    internal sealed class PacketArray<F> : PacketCodec<F[]>
    {
        readonly PacketCodec<F> of;

#if UNITY_5_3_OR_NEWER
        [UnityEngine.Scripting.Preserve]
#endif
        public PacketArray(PacketCodec<F> of) => this.of = of;

        internal override void Write(PacketWriter w, F[] value)
        {
            w.Count(value == null ? 0u : (uint)value.Length + 1u);
            for (var i = 0; value != null && i < value.Length; i++) of.Write(w, value[i]);
        }

        internal override F[] Read(PacketReader r)
        {
            var length = r.Length();
            if (length < 0) return null;
            var value = length == 0 ? Array.Empty<F>() : new F[length];
            for (var i = 0; i < length; i++) value[i] = of.Read(r);
            return value;
        }
    }

    internal sealed class PacketList<F> : PacketCodec<List<F>>
    {
        readonly PacketCodec<F> of;

#if UNITY_5_3_OR_NEWER
        [UnityEngine.Scripting.Preserve]
#endif
        public PacketList(PacketCodec<F> of) => this.of = of;

        internal override void Write(PacketWriter w, List<F> value)
        {
            w.Count(value == null ? 0u : (uint)value.Count + 1u);
            for (var i = 0; value != null && i < value.Count; i++) of.Write(w, value[i]);
        }

        internal override List<F> Read(PacketReader r)
        {
            var length = r.Length();
            if (length < 0) return null;
            var value = new List<F>(length);
            for (var i = 0; i < length; i++) value.Add(of.Read(r));
            return value;
        }
    }

    internal sealed class PacketSet<F> : PacketCodec<HashSet<F>>
    {
        readonly PacketCodec<F> of;

#if UNITY_5_3_OR_NEWER
        [UnityEngine.Scripting.Preserve]
#endif
        public PacketSet(PacketCodec<F> of) => this.of = of;

        internal override void Write(PacketWriter w, HashSet<F> value)
        {
            w.Count(value == null ? 0u : (uint)value.Count + 1u);
            if (value == null) return;
            foreach (var one in value) of.Write(w, one);
        }

        internal override HashSet<F> Read(PacketReader r)
        {
            var length = r.Length();
            if (length < 0) return null;
            var value = new HashSet<F>();
            for (var i = 0; i < length; i++)
            {
                var one = of.Read(r);
                if (one != null) value.Add(one);
            }
            return value;
        }
    }

    internal sealed class PacketMap<K, V> : PacketCodec<Dictionary<K, V>>
    {
        readonly PacketCodec<K> key;
        readonly PacketCodec<V> of;

#if UNITY_5_3_OR_NEWER
        [UnityEngine.Scripting.Preserve]
#endif
        public PacketMap(PacketCodec<K> key, PacketCodec<V> of)
        {
            this.key = key;
            this.of = of;
        }

        internal override void Write(PacketWriter w, Dictionary<K, V> value)
        {
            w.Count(value == null ? 0u : (uint)value.Count + 1u);
            if (value == null) return;
            foreach (var one in value)
            {
                key.Write(w, one.Key);
                of.Write(w, one.Value);
            }
        }

        internal override Dictionary<K, V> Read(PacketReader r)
        {
            var length = r.Length();
            if (length < 0) return null;
            var value = new Dictionary<K, V>();
            for (var i = 0; i < length; i++)
            {
                var name = key.Read(r);
                var one = of.Read(r);
                if (name != null) value[name] = one; // (No dictionary has a null for a key)
                else r.Wrong();
            }
            return value;
        }
    }

    internal sealed class PacketStruct<S> : PacketCodec<S> where S : struct
    {
        readonly PacketField<S>[] fields;

#if UNITY_5_3_OR_NEWER
        [UnityEngine.Scripting.Preserve]
#endif
        public PacketStruct(PacketField<S>[] fields) => this.fields = fields;

        internal override bool Empty
        {
            get
            {
                foreach (var one in fields) if (!one.Empty) return false;
                return true;
            }
        }

        internal override void Write(PacketWriter w, S value)
        {
            foreach (var field in fields) field.Write(w, ref value);
        }

        internal override S Read(PacketReader r)
        {
            var value = default(S);
            foreach (var field in fields) field.Read(r, ref value);
            return value;
        }
    }

    internal abstract class PacketField<S> where S : struct
    {
        internal abstract bool Empty { get; }
        internal abstract void Write(PacketWriter w, ref S of);
        internal abstract void Read(PacketReader r, ref S into);
    }

    internal sealed class PacketField<S, F> : PacketField<S> where S : struct
    {
        readonly PacketCodec<F> codec;

#if UNITY_5_3_OR_NEWER
        readonly int offset;

        [UnityEngine.Scripting.Preserve]
        public PacketField(FieldInfo field, PacketCodec<F> codec)
        {
            this.codec = codec;
            offset = global::Unity.Collections.LowLevel.Unsafe.UnsafeUtility.GetFieldOffset(field);
        }

        internal override void Write(PacketWriter w, ref S of) => codec.Write(w, global::PurrNet.Cheetah.Unity.PurrFieldAt.Of<S, F>(ref of, offset));
        internal override void Read(PacketReader r, ref S into) => global::PurrNet.Cheetah.Unity.PurrFieldAt.Of<S, F>(ref into, offset) = codec.Read(r);
#else
        // .NET has no field's place in a struct that holds references: a method of the field's own reads and writes it
        delegate F Getter(ref S of);
        delegate void Setter(ref S of, F value);
        readonly Getter get;
        readonly Setter set;

        public PacketField(FieldInfo field, PacketCodec<F> codec)
        {
            this.codec = codec;
            var reads = new DynamicMethod("get " + field.Name, typeof(F), new[] { typeof(S).MakeByRefType() }, typeof(S), true);
            var il = reads.GetILGenerator();
            il.Emit(OpCodes.Ldarg_0);
            il.Emit(OpCodes.Ldfld, field);
            il.Emit(OpCodes.Ret);
            get = (Getter)reads.CreateDelegate(typeof(Getter));
            var writes = new DynamicMethod("set " + field.Name, typeof(void), new[] { typeof(S).MakeByRefType(), typeof(F) }, typeof(S), true);
            il = writes.GetILGenerator();
            il.Emit(OpCodes.Ldarg_0);
            il.Emit(OpCodes.Ldarg_1);
            il.Emit(OpCodes.Stfld, field);
            il.Emit(OpCodes.Ret);
            set = (Setter)writes.CreateDelegate(typeof(Setter));
        }

        internal override void Write(PacketWriter w, ref S of) => codec.Write(w, get(ref of));
        internal override void Read(PacketReader r, ref S into) => set(ref into, codec.Read(r));
#endif

        internal override bool Empty => codec.Empty;
    }

    // The same bytes with no class made for the types (PacketCodecs.Boxes)
    internal sealed class PacketAnyEnum : PacketCodec
    {
        readonly Type type;
        readonly PacketCodec number;

        public PacketAnyEnum(Type type, PacketCodec number)
        {
            this.type = type;
            this.number = number;
        }

        internal override void WriteAny(PacketWriter w, object value) => number.WriteAny(w, Convert.ChangeType(value, Enum.GetUnderlyingType(type)));
        internal override object ReadAny(PacketReader r) => Enum.ToObject(type, number.ReadAny(r));
    }

    internal sealed class PacketAnyMaybe : PacketCodec
    {
        readonly PacketCodec of;

        public PacketAnyMaybe(Type type, PacketCodec of) => this.of = of;

        internal override void WriteAny(PacketWriter w, object value)
        {
            w.Bits(value != null ? 1u : 0u, 1);
            if (value != null) of.WriteAny(w, value);
        }

        internal override object ReadAny(PacketReader r) => r.Bits(1) != 0 ? of.ReadAny(r) : null;
    }

    // An array, a List or a HashSet
    internal sealed class PacketAnyList : PacketCodec
    {
        readonly Type type;
        readonly PacketCodec of;
        readonly MethodInfo add;
        readonly object[] one = new object[1];

        public PacketAnyList(Type type, PacketCodec of)
        {
            this.type = type;
            this.of = of;
            add = type.GetMethod("Add");
        }

        internal override void WriteAny(PacketWriter w, object value)
        {
            var all = (System.Collections.IEnumerable)value;
            var count = 0u;
            if (all != null) foreach (var _ in all) count++;
            w.Count(all == null ? 0u : count + 1u);
            if (all != null) foreach (var item in all) of.WriteAny(w, item);
        }

        internal override object ReadAny(PacketReader r)
        {
            var length = r.Length();
            if (length < 0) return null;
            var items = type.IsArray ? Array.CreateInstance(type.GetElementType(), length) : null;
            var value = items ?? Activator.CreateInstance(type);
            for (var i = 0; i < length; i++)
            {
                var item = of.ReadAny(r);
                if (items != null) items.SetValue(item, i);
                else if (value is System.Collections.IList list) list.Add(item);
                else if (item != null)
                {
                    one[0] = item;
                    add.Invoke(value, one);
                }
            }
            return value;
        }
    }

    internal sealed class PacketAnyMap : PacketCodec
    {
        readonly Type type;
        readonly PacketCodec key, of;

        public PacketAnyMap(Type type, PacketCodec key, PacketCodec of)
        {
            this.type = type;
            this.key = key;
            this.of = of;
        }

        internal override void WriteAny(PacketWriter w, object value)
        {
            var all = (System.Collections.IDictionary)value;
            w.Count(all == null ? 0u : (uint)all.Count + 1u);
            if (all == null) return;
            foreach (System.Collections.DictionaryEntry one in all)
            {
                key.WriteAny(w, one.Key);
                of.WriteAny(w, one.Value);
            }
        }

        internal override object ReadAny(PacketReader r)
        {
            var length = r.Length();
            if (length < 0) return null;
            var value = (System.Collections.IDictionary)Activator.CreateInstance(type);
            for (var i = 0; i < length; i++)
            {
                var name = key.ReadAny(r);
                var one = of.ReadAny(r);
                if (name != null) value[name] = one;
                else r.Wrong();
            }
            return value;
        }
    }

    internal sealed class PacketAnyStruct : PacketCodec
    {
        readonly Type type;
        readonly FieldInfo[] fields;
        readonly PacketCodec[] codecs;

        internal PacketAnyStruct(Type type, FieldInfo[] fields, PacketCodec[] codecs)
        {
            this.type = type;
            this.fields = fields;
            this.codecs = codecs;
        }

        internal override bool Empty => Array.TrueForAll(codecs, one => one.Empty);

        internal override void WriteAny(PacketWriter w, object value)
        {
            for (var i = 0; i < fields.Length; i++) codecs[i].WriteAny(w, fields[i].GetValue(value));
        }

        internal override object ReadAny(PacketReader r)
        {
            var value = RuntimeHelpers.GetUninitializedObject(type);
            for (var i = 0; i < fields.Length; i++) fields[i].SetValue(value, codecs[i].ReadAny(r));
            return value;
        }
    }

    internal static class PacketBits
    {
        // One value's bits as another type of the same size
#if UNITY_5_3_OR_NEWER
        internal static B As<A, B>(ref A value) => global::Unity.Collections.LowLevel.Unsafe.UnsafeUtility.As<A, B>(ref value);
#else
        internal static B As<A, B>(ref A value) where A : struct where B : struct => System.Runtime.InteropServices.MemoryMarshal.Cast<A, B>(System.Runtime.InteropServices.MemoryMarshal.CreateSpan(ref value, 1))[0];
#endif
    }
}
