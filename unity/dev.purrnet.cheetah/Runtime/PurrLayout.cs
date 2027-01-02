using System;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.CompilerServices;
using Unity.Collections.LowLevel.Unsafe;
using UnityEngine;
using UnityEngine.Scripting;

namespace PurrNet.Cheetah.Unity
{
    // How a struct of the game's own C# is read from a value as the game's C lays it out. A type the game declares in
    // C# has no class or Value of purr's: PurrEntity.Get<Body>() and
    // PurrRunner.TryGetSingleton<T>() read the project's own struct, which C# laid out as it likes. Its fields are
    // found in the schema's type by name and copied where C# has them; a struct C# lays out as the schema does is
    // copied whole. What holds references (text, lists, sets, maps, Unity's objects, a struct holding any) is read,
    // written and compared by a PurrHeld each, into the references the value read before has.
    internal static class PurrLayout
    {
        // The copies that read `type` from the schema's type `index`: triples of the field's place in C#, its place in
        // the schema's bytes and its size. Null where the whole
        // value is the schema's bytes as they are. With `local`, its local fields' ([Local]) from its local part;
        // `names` gets each triple's field, by its path, and `held` what holds references.
        internal static int[] Plan(Type type, PurrSchema schema, int index, bool local = false, List<string> names = null,
            List<PurrHeld> held = null)
        {
            var laid = schema.Type(index);
            if (laid == null) return Array.Empty<int>();
            var copies = new List<int>();
            var same = Add(type, schema, laid, 0, 0, copies, type.Name, local, names, held, true);
            return same && !local && UnsafeUtility.IsUnmanaged(type) && UnsafeUtility.SizeOf(type) == laid.size ? null : copies.ToArray();
        }

        // Whether each field of `type` is where the schema's `laid` has it, adding the copies that read them: its
        // [Local] fields alone with `local` (a nested struct's, all of them). `top`: the value's own fields, not a
        // nested struct's, which a local part's Unity objects are handed over by.
        static bool Add(Type type, PurrSchema schema, PurrSchemaType laid, int to, int from, List<int> copies, string path, bool local,
            List<string> names, List<PurrHeld> held, bool top)
        {
            var same = true;
            var fields = Fields(type);
            if (fields.Count != laid.fields.Length) same = false;
            foreach (var field in fields)
            {
                var at = PurrObject.Offset(field);
                var name = Named(field);
                if (local && !Local(field))
                {
                    same = false;
                    continue;
                }
                var purr = laid.Field(name);
                if (purr == null)
                {
                    // A local field ([Local]) is the type's local part's, which the match's value hasn't
                    if (!Local(field) || local) Say($"Purr: {path}.{name} isn't a field of the running game's {laid.name}, so it reads as zero. Build the game again.");
                    same = false;
                    continue;
                }
                if (purr.offset != at) same = false;
                var inner = purr.kind == "struct" ? schema.Type(purr.@ref) : null;
                var nested = inner != null && field.FieldType.IsValueType && !field.FieldType.IsPrimitive && !field.FieldType.IsEnum &&
                             field.FieldType.Namespace != "UnityEngine" && !IsNullable(field.FieldType);
                nested &= !PurrCodecs.Own.ContainsKey(field.FieldType);
                // Text, lists and what holds them are handles in the schema's bytes and references in C#: read and
                // written by what they hold, never copied into one. A player the same: the match's place of it in
                // the schema's bytes, PurrNet's PlayerID in C# (PurrPlayerCodec); and a character (PurrCharCodec)
                if ((!UnsafeUtility.IsUnmanaged(field.FieldType) || field.FieldType == typeof(PlayerID) || field.FieldType == typeof(char) || PurrCodecs.Own.ContainsKey(field.FieldType)) && !nested)
                {
                    var made = held != null ? PurrHeld.Make(field.FieldType, schema, purr.shape) : null;
                    if (made == null)
                    {
                        // (which method a delegate holds is a number of the match's: a method is run by the match alone)
                        if (!typeof(Delegate).IsAssignableFrom(field.FieldType))
                            Say($"Purr: {path}.{name} is a {field.FieldType.Name}, which can't be read from the match, so it stays empty.");
                    }
                    else
                    {
                        made.To = to + at;
                        made.From = from + (int)purr.offset;
                        made.Top = top;
                        made.Name = Relative(path + "." + name);
                        held.Add(made);
                    }
                    same = false;
                    continue;
                }
                if (nested)
                {
                    same &= Add(field.FieldType, schema, inner, to + at, from + (int)purr.offset, copies, path + "." + name, false, names, held,
                                false);
                    continue;
                }
                var size = UnsafeUtility.SizeOf(field.FieldType);
                if (size != purr.size)
                {
                    Say($"Purr: {path}.{name} is {size} bytes in C# but {purr.size} in the game ({purr.type}), so it reads as zero.");
                    same = false;
                    continue;
                }
                copies.Add(to + at);
                copies.Add(from + (int)purr.offset);
                copies.Add(size);
                names?.Add(Relative(path + "." + name));
            }
            return same;
        }

        // The fields a value of `type` has: a class's own, then those of each class above it
        internal static List<FieldInfo> Fields(Type type)
        {
            var all = new List<FieldInfo>();
            for (var at = type; at != null && at != typeof(object) && at != typeof(ValueType); at = at.BaseType)
                all.AddRange(at.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly));
            return all;
        }

        // A field's name in the match: a property's, for the field the compiler made of one (`int Max { get; set; }`)
        internal static string Named(FieldInfo field)
        {
            var name = field.Name;
            return name[0] == '<' && name.EndsWith(">k__BackingField", StringComparison.Ordinal) ? name.Substring(1, name.Length - 17) : name;
        }

        // A field's path without the type it's in, as the Console names it after the type (Thrower.tossed)
        static string Relative(string path) => path.Substring(path.IndexOf('.') + 1);

        static bool IsNullable(Type type) => type.IsGenericType && type.GetGenericTypeDefinition() == typeof(Nullable<>);

        static bool Local(FieldInfo field) => Purr(field.GetCustomAttributes(false));

        // Whether a struct is local state as a whole: PurrNet.Cheetah.LocalAttribute on it (a local singleton's data struct, or the
        // game's own C#'s)
        internal static bool LocalType(Type type) => Purr(type.GetCustomAttributes(false));

        // By its name: this assembly references none of the API's, where the attribute is
        static bool Purr(object[] attributes)
        {
            foreach (var attribute in attributes)
            {
                var kind = attribute.GetType();
                if (kind.Name == "LocalAttribute" && kind.Namespace == "PurrNet.Cheetah") return true;
            }
            return false;
        }

        static readonly HashSet<string> said = new HashSet<string>(); // This Play

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void SaidStartOver() => said.Clear();

        internal static void Say(string text)
        {
            if (said.Add(text)) Debug.LogWarning(text);
        }

        // How many bytes the Value of `type` is, where its C# lays out the schema's bytes whole
        internal static int SizeOf(Type type) => UnsafeUtility.SizeOf(type);

        // `bytes` (the schema's value) into `into` by the copies Plan made
        internal static unsafe void Copy(int[] copies, byte* bytes, uint stride, byte* into, PurrRunner runner = null)
        {
            for (var i = 0; i + 2 < copies.Length; i += 3)
            {
                var from = copies[i + 1];
                var size = copies[i + 2];
                if (from < 0 || (uint)(from + size) > stride) continue;
                UnsafeUtility.MemCpy(into + copies[i], bytes + from, size);
            }
        }

        // ...and the other way: C#'s `value` into the schema's value at `into` (`stride` bytes)
        internal static unsafe void Put(int[] copies, byte* value, byte* into, uint stride, PurrLocalWriter writer)
        {
            for (var i = 0; i + 2 < copies.Length; i += 3)
            {
                var from = copies[i + 1];
                var size = copies[i + 2];
                if (from < 0 || (uint)(from + size) > stride) continue;
                UnsafeUtility.MemCpy(into + from, value + copies[i], size);
            }
        }

        // The first copy whose bytes differ between two of C#'s values, by its name among `names`, then the first of
        // `held` that holds another value; null for none
        internal static unsafe string Changed(int[] copies, List<string> names, PurrHeld[] held, byte* value, byte* now)
        {
            for (var i = 0; copies != null && i + 2 < copies.Length; i += 3)
            {
                if (copies[i + 2] > 0 && UnsafeUtility.MemCmp(value + copies[i], now + copies[i], copies[i + 2]) != 0)
                {
                    return names != null && i / 3 < names.Count ? names[i / 3] : "?";
                }
            }
            for (var i = 0; held != null && i < held.Length; i++)
            {
                if (!held[i].Same(value, now)) return held[i].Name;
            }
            return null;
        }
    }

    // A field of a struct of the game's own C# that holds references (text, a list, a set, a map, one of Unity's objects),
    // read, written and compared by what it holds (PurrLayout.Plan), at its place `To` in C#'s value and `From` in the
    // schema's. Each is made once a type and a schema, and reads into the references the value had, so a value read
    // every frame makes nothing new where nothing changed.
    internal abstract unsafe class PurrHeld
    {
        internal int To, From;
        internal bool Top; // One of the value's own fields, which a local part's Unity object is handed over by
        internal string Name;

        // Its bytes in the schema's value
        internal abstract int Size { get; }
        internal abstract void Read(byte* value, byte* bytes, uint stride, PurrPacket packet, PurrRunner runner);
        internal abstract void Put(byte* value, byte* into, uint stride, PurrLocalWriter writer);
        internal abstract bool Same(byte* a, byte* b);
        // Made one a read may fill (PurrCodec.Mine): `kept` is what the last read stored
        internal abstract void Mine(byte* value, byte* kept);
        // Where nothing reads it: what it holds emptied, a reference kept
        internal abstract void Clear(byte* value);

        // Each of `held`, a value's: an object that is in two of them is one object
        internal static void ReadAll(PurrHeld[] held, byte* value, byte* bytes, uint stride, PurrPacket packet, PurrRunner runner)
        {
            if (held.Length == 0) return;
            var around = PurrAround.Open();
            try
            {
                foreach (var h in held) h.Read(value, bytes, stride, packet, runner);
            }
            finally
            {
                around?.Close();
            }
        }

        // What reads `cs` (a field's C# type) from what the match has there, the schema's shape `shape`, or null for one it
        // can't
        internal static PurrHeld Make(Type cs, PurrSchema schema, int shape)
        {
            var codec = PurrCodecs.Make(cs, schema, shape);
            if (codec == null) return null;
            return (PurrHeld)Activator.CreateInstance(typeof(PurrHeldField<>).MakeGenericType(cs), codec);
        }
    }

    internal sealed unsafe class PurrHeldField<F> : PurrHeld
    {
        readonly PurrCodec<F> codec;

        [Preserve]
        public PurrHeldField(PurrCodec<F> codec)
        {
            this.codec = codec;
        }

        internal override int Size => codec.Size;

        internal override void Read(byte* value, byte* bytes, uint stride, PurrPacket packet, PurrRunner runner)
        {
            ref var field = ref UnsafeUtility.As<byte, F>(ref *(value + To));
            if (From < 0 || (uint)(From + codec.Size) > stride) return;
            field = codec.Read(bytes + From, packet, runner, field);
        }

        internal override void Put(byte* value, byte* into, uint stride, PurrLocalWriter writer)
        {
            if (From < 0 || (uint)(From + codec.Size) > stride) return;
            codec.Write(UnsafeUtility.As<byte, F>(ref *(value + To)), into + From, writer, Top ? From : -1);
            if (writer.Round) writer.RoundIn(Name);
        }

        internal override bool Same(byte* a, byte* b)
        {
            return codec.Same(UnsafeUtility.As<byte, F>(ref *(a + To)), UnsafeUtility.As<byte, F>(ref *(b + To)));
        }

        internal override void Mine(byte* value, byte* kept)
        {
            ref var field = ref UnsafeUtility.As<byte, F>(ref *(value + To));
            field = codec.Mine(field, UnsafeUtility.As<byte, F>(ref *(kept + To)));
        }

        internal override void Clear(byte* value)
        {
            ref var field = ref UnsafeUtility.As<byte, F>(ref *(value + To));
            field = codec.Read(null, null, null, field);
        }
    }

    // A value of `F` as the schema lays it out, `Size` bytes: read from the packet into what was read before (`had`),
    // written for purr_embed_local_value (`offset` its place where it's a local part's own field, -1 inside a value or
    // a container), compared
    internal abstract class PurrCodec
    {
        internal int Size;
        internal bool Direct; // True when C# bytes match the packet representation verbatim (unmanaged, same layout and size)

        // `value`, one of the codec's own type
        internal abstract unsafe void WriteAny(object value, byte* at, PurrLocalWriter writer);
    }

    internal abstract unsafe class PurrCodec<F> : PurrCodec
    {
        // `at` null: nothing there, which empties what `had` holds
        internal abstract F Read(byte* at, PurrPacket packet, PurrRunner runner, F had);
        internal abstract void Write(in F value, byte* at, PurrLocalWriter writer, int offset);
        internal abstract bool Same(in F a, in F b);
        // `had`, what a field has, as one Read may write over. Where it is `kept`, what the last read stored there, as it is.
        // Of what the game's own code put there since, a list, a map, a set, a queue and a stack are emptied, since who has
        // kept one is to see the match in it. An array and an object are left alone, and Read makes others: another object
        // may have them too (`static readonly Calm Rest`)
        internal virtual F Mine(F had, F kept) => had;
        // What Read gives back for what's at `at`, before it's filled: `had`, or another where it can't be that
        internal virtual F Begin(byte* at, PurrPacket packet, F had) => had;
        internal override void WriteAny(object value, byte* at, PurrLocalWriter writer) => Write((F)value, at, writer, -1);
    }

    internal static class PurrCodecs
    {
        // What reads a value of `cs` that the match has as the schema's shape `index` (PurrSchema.shapes), or null for one
        // nothing does
        internal static object Make(Type cs, PurrSchema schema, int index)
        {
            var shape = schema?.Shape(index);
            if (shape == null) return null;
            var place = Holds(cs, schema, shape);
            if (place < 0) return Sized(Made(cs, schema, shape), shape);
            making ??= new List<(Type, int, PurrCodec)>();
            for (var i = 0; i < making.Count; i++)
            {
                if (making[i].Item1 != cs || making[i].Item2 != index) continue;
                // One that can hold itself (the class Node's list of Nodes), met in what it holds: itself, which is still being made
                var again = making[i].Item3 ?? (PurrCodec)Activator.CreateInstance(typeof(PurrAgainCodec<>).MakeGenericType(cs), place, (int)shape.size);
                making[i] = (cs, index, again);
                return again;
            }
            // (an object with its own kind in it is kept by what it holds itself through: it can be in two places of a value)
            making.Add((cs, index, IsOne(shape) ? (PurrCodec)Activator.CreateInstance(typeof(PurrAgainCodec<>).MakeGenericType(cs), place, (int)shape.size) : null));
            try
            {
                var made = Sized(Made(cs, schema, shape), shape);
                var again = making[making.Count - 1].Item3;
                if (made == null || again == null) return made;
                ((IPurrAgain)again).Is(made);
                return again;
            }
            finally
            {
                making.RemoveAt(making.Count - 1);
            }
        }

        // What is being made, each by its type and the schema's shape, and itself where that was asked for meanwhile
        [ThreadStatic] static List<(Type, int, PurrCodec)> making;

        // One object of a class with its own kind in it, or null: a list of none or one in the match's bytes
        internal static bool IsOne(PurrSchemaShape shape) => shape.kind == "list" && shape.count == 1;

        static object Sized(object made, PurrSchemaShape shape) => made != null && SizeOf(made) == shape.size ? made : null;

        // Where the packet's handle is in what's kept of a list, a map, or one of .NET's whose items the match has as a list:
        // whatever holds itself does through one of these. -1 for anything else
        static int Holds(Type cs, PurrSchema schema, PurrSchemaShape shape)
        {
            if (cs.IsValueType) return -1;
            if (shape.kind == "list" || shape.kind == "map") return 0;
            if (shape.kind != "struct" || !PurrObjects.HasItems(cs)) return -1;
            return schema.Type(shape.@ref)?.Field("items") is PurrSchemaField items ? (int)items.offset : -1;
        }

        // What reads a field of a C# type that Purr keeps as an entity: the object showing it (PurrReferences, whose
        // assembly has the API's types). Null with none, and for a type that names no entity
        internal static Func<Type, object> Reference;

        // ...and what reads one that Purr keeps as the number of a baked row, of so many bytes: a ScriptableObject
        internal static Func<Type, int, object> Row;

        // Structs of the API that C# keeps otherwise than the match does, each with what reads it by its members
        // (PurrNavigationValues). Null from one where the running game has it laid out otherwise
        internal static readonly Dictionary<Type, Func<PurrSchema, PurrSchemaType, object>> Own = new Dictionary<Type, Func<PurrSchema, PurrSchemaType, object>>();

        static object Made(Type cs, PurrSchema schema, PurrSchemaShape shape)
        {
            if (Own.TryGetValue(cs, out var own)) return shape.kind == "struct" ? own(schema, schema.Type(shape.@ref)) : null;
            var generic = cs.IsGenericType ? cs.GetGenericTypeDefinition() : null;
            switch (shape.kind)
            {
                case "optional":
                {
                    // A value that may be none (`int?`, a `string` or a list that may be null): Purr stores its value and
                    // whether there is one, a type of the schema's
                    var stored = schema.Type(shape.@ref);
                    var value = stored?.Field("value");
                    var ok = stored?.Field("ok");
                    var under = Nullable.GetUnderlyingType(cs);
                    if (value == null || ok == null || (under == null && cs.IsValueType)) return null;
                    var inner = Make(under ?? cs, schema, shape.item);
                    if (inner == null) return null;
                    return Activator.CreateInstance((under != null ? typeof(PurrMaybeCodec<>) : typeof(PurrMaybeHeldCodec<>)).MakeGenericType(under ?? cs),
                                                    inner, (int)value.offset, (int)ok.offset, (int)stored.size);
                }
                case "text": return cs == typeof(string) ? new PurrTextCodec() : null;
                case "player": return cs == typeof(PlayerID) ? new PurrPlayerCodec() : Plain(cs, shape);
                case "char": return cs == typeof(char) ? new PurrCharCodec() : Plain(cs, shape);
                case "list" when IsOne(shape):
                {
                    var inner = cs.IsValueType ? null : Make(cs, schema, shape.item);
                    return inner != null ? Of(typeof(PurrOneCodec<>), cs, inner) : null;
                }
                case "list":
                {
                    // An array is one too, copied whole where its elements' bytes are the match's as they are
                    var array = cs.IsArray && cs.GetArrayRank() == 1;
                    if (!array && generic != typeof(List<>)) return null;
                    var e = array ? cs.GetElementType() : cs.GetGenericArguments()[0];
                    var inner = Make(e, schema, shape.item);
                    if (inner == null) return null;
                    var direct = array && inner is PurrCodec c && c.Direct && UnsafeUtility.IsUnmanaged(e) && c.Size == UnsafeUtility.SizeOf(e);
                    return Of(direct ? typeof(PurrDirectArrayCodec<>) : array ? typeof(PurrArrayCodec<>) : typeof(PurrListCodec<>), e, inner);
                }
                case "array":
                {
                    // A length said, [Length(4)] int[]: its elements are where the value is
                    if (!cs.IsArray || cs.GetArrayRank() != 1) return null;
                    var inner = Make(cs.GetElementType(), schema, shape.item);
                    return inner != null ? Activator.CreateInstance(typeof(PurrFixedArrayCodec<>).MakeGenericType(cs.GetElementType()), inner, (int)shape.count) : null;
                }
                case "set":
                {
                    if (generic != typeof(HashSet<>)) return null;
                    var e = cs.GetGenericArguments()[0];
                    var inner = Make(e, schema, shape.item);
                    return inner != null ? Of(typeof(PurrSetCodec<>), e, inner) : null;
                }
                case "map":
                {
                    if (generic != typeof(Dictionary<,>)) return null;
                    var kv = cs.GetGenericArguments();
                    var key = Make(kv[0], schema, shape.item);
                    var value = Make(kv[1], schema, shape.value);
                    return key != null && value != null ? Activator.CreateInstance(typeof(PurrMapCodec<,>).MakeGenericType(kv[0], kv[1]), key, value) : null;
                }
                case "entity" when !cs.IsValueType:
                    return Reference?.Invoke(cs); // Another object: a simulated class, a body, a Transform
                case "object":
                    return typeof(UnityEngine.Object).IsAssignableFrom(cs) ? Activator.CreateInstance(typeof(PurrObjectCodec<>).MakeGenericType(cs)) : null;
                case "struct" when cs.IsValueType && !cs.IsPrimitive && !cs.IsEnum && cs.Namespace != "UnityEngine":
                {
                    // A struct of the game's, by its fields
                    var held = new List<PurrHeld>();
                    var plan = PurrLayout.Plan(cs, schema, shape.@ref, false, new List<string>(), held);
                    return Activator.CreateInstance(typeof(PurrStructCodec<>).MakeGenericType(cs), plan, held.ToArray(), (int)shape.size,
                                                    UnsafeUtility.SizeOf(cs));
                }
                case "struct" when cs.IsValueType:
                    return cs.Namespace == "UnityEngine" ? Plain(cs, shape) : null; // A Ray
                case "struct":
                    return PurrObjects.Codec(cs, schema, shape); // A class of the game's, a queue, a stack, a T[,]
                case "enum" when !cs.IsValueType:
                    return Row?.Invoke(cs, (int)shape.size);
                case "prefab" when typeof(UnityEngine.Object).IsAssignableFrom(cs):
                    return (uint)shape.@ref < (uint)schema.enums.Length
                        ? Activator.CreateInstance(typeof(PurrPrefabCodec<>).MakeGenericType(cs), schema.enums[shape.@ref], (int)shape.size) : null;
                case "enum":
                case "prefab":
                    return cs.IsEnum ? Plain(cs, shape) : null;
                case "bool": case "byte": case "int": case "long": case "float": case "double": case "quaternion": case "color": case "rect":
                case "matrix": case "doubleMatrix": case "entity": case "localEntity":
                    return Plain(cs, shape);
                default:
                    return null;
            }
        }

        // A number, a vector, an entity, an enum: its bytes, where they're as many as the match's and a number is of its kind
        static object Plain(Type cs, PurrSchemaShape shape)
        {
            if (!cs.IsValueType || !UnsafeUtility.IsUnmanaged(cs) || UnsafeUtility.SizeOf(cs) != shape.size) return null;
            var whole = shape.kind == "byte" || shape.kind == "int" || shape.kind == "long" || shape.kind == "player" || shape.kind == "char";
            var fits = !cs.IsPrimitive || (cs == typeof(bool) ? shape.kind == "bool" : cs == typeof(float) ? shape.kind == "float"
                : cs == typeof(double) ? shape.kind == "double" : whole);
            return fits ? Activator.CreateInstance(typeof(PurrPlainCodec<>).MakeGenericType(cs)) : null;
        }

        static object Of(Type codec, Type element, object inner)
        {
            return Activator.CreateInstance(codec.MakeGenericType(element), inner);
        }

        // A codec's Size, whatever it reads
        internal static int SizeOf(object codec) => codec is PurrCodec c ? c.Size : -1;
    }

    // A character: the match keeps one as a Unicode code point, 4 bytes, C# as UTF-16, 2. One past those is C#'s '\uFFFD'
    internal sealed unsafe class PurrCharCodec : PurrCodec<char>
    {
        [Preserve]
        public PurrCharCodec()
        {
            Size = 4;
        }

        internal override char Read(byte* at, PurrPacket packet, PurrRunner runner, char had)
        {
            return at == null ? default : *(uint*)at <= 0xFFFFu ? (char)*(uint*)at : '\uFFFD';
        }

        internal override void Write(in char value, byte* at, PurrLocalWriter writer, int offset)
        {
            *(uint*)at = value;
        }

        internal override bool Same(in char a, in char b) => a == b;
    }

    internal sealed unsafe class PurrTextCodec : PurrCodec<string>
    {
        [Preserve]
        public PurrTextCodec()
        {
            Size = 8;
        }

        internal override string Read(byte* at, PurrPacket packet, PurrRunner runner, string had)
        {
            if (at == null) return null;
            return ((PurrText*)at)->Read(packet, had);
        }

        internal override void Write(in string value, byte* at, PurrLocalWriter writer, int offset)
        {
            *(PurrText*)at = writer.Text(value);
        }

        internal override bool Same(in string a, in string b) => PurrSame.Text(a, b);
    }

    // A player: the match's place of it (Purr's PlayerID, 4 bytes) read as the player PurrNet has there, and
    // PurrNet's written as its place (PurrRunner.Players.cs)
    internal sealed unsafe class PurrPlayerCodec : PurrCodec<PlayerID>
    {
        [Preserve]
        public PurrPlayerCodec()
        {
            Size = 4;
        }

        internal override PlayerID Read(byte* at, PurrPacket packet, PurrRunner runner, PlayerID had)
        {
            if (at == null) return default;
            return runner != null ? runner.PlayerOf(*(uint*)at) : PurrRunner.PlayerAt(*(uint*)at);
        }

        internal override void Write(in PlayerID value, byte* at, PurrLocalWriter writer, int offset)
        {
            *(uint*)at = PurrRunner.PlaceAt(value);
        }

        internal override bool Same(in PlayerID a, in PlayerID b) => a == b;
    }

    // A value whose bytes are Purr's as they are (a number, a vector, an entity, an enum)
    internal sealed unsafe class PurrPlainCodec<E> : PurrCodec<E> where E : struct
    {
        [Preserve]
        public PurrPlainCodec()
        {
            Size = UnsafeUtility.SizeOf<E>();
            Direct = true;
        }

        internal override E Read(byte* at, PurrPacket packet, PurrRunner runner, E had)
        {
            return at != null ? UnsafeUtility.As<byte, E>(ref *at) : default;
        }

        internal override void Write(in E value, byte* at, PurrLocalWriter writer, int offset)
        {
            UnsafeUtility.As<byte, E>(ref *at) = value;
        }

        internal override bool Same(in E a, in E b)
        {
            var x = a;
            var y = b;
            return UnsafeUtility.MemCmp(UnsafeUtility.AddressOf(ref x), UnsafeUtility.AddressOf(ref y), Size) == 0;
        }
    }

    // A struct of the game's own C# inside another value or a container: its plain fields by the copies PurrLayout.Plan
    // made of it, and what holds references by theirs
    internal sealed unsafe class PurrStructCodec<E> : PurrCodec<E> where E : struct
    {
        readonly int[] copies; // Null: its bytes are Purr's as they are
        readonly PurrHeld[] held;
        readonly int csSize;

        [Preserve]
        public PurrStructCodec(int[] copies, PurrHeld[] held, int size, int csSize)
        {
            this.copies = copies;
            this.held = held;
            this.csSize = csSize;
            Size = size;
            Direct = copies == null && held.Length == 0 && size == csSize && UnsafeUtility.IsUnmanaged(typeof(E));
        }

        internal override E Read(byte* at, PurrPacket packet, PurrRunner runner, E had)
        {
            var value = held.Length > 0 ? had : default;
            ref var start = ref UnsafeUtility.As<E, byte>(ref value);
            fixed (byte* into = &start)
            {
                if (at == null)
                {
                    foreach (var h in held) h.Clear(into);
                    return held.Length > 0 ? value : default;
                }
                if (copies != null) PurrLayout.Copy(copies, at, (uint)Size, into, runner);
                else if (Size == csSize) UnsafeUtility.MemCpy(into, at, Size);
                PurrHeld.ReadAll(held, into, at, (uint)Size, packet, runner);
            }
            return value;
        }

        internal override E Mine(E had, E kept)
        {
            if (held.Length == 0) return had;
            ref var start = ref UnsafeUtility.As<E, byte>(ref had);
            ref var last = ref UnsafeUtility.As<E, byte>(ref kept);
            fixed (byte* value = &start)
            fixed (byte* before = &last)
            {
                foreach (var h in held) h.Mine(value, before);
            }
            return had;
        }

        internal override void Write(in E value, byte* at, PurrLocalWriter writer, int offset)
        {
            var copy = value;
            ref var start = ref UnsafeUtility.As<E, byte>(ref copy);
            fixed (byte* from = &start)
            {
                if (copies != null)
                {
                    // Its plain fields (a Texture inside a value is the game's to make: left zero)
                    for (var i = 0; i + 2 < copies.Length; i += 3)
                    {
                        if (copies[i + 2] > 0 && copies[i + 1] >= 0 && copies[i + 1] + copies[i + 2] <= Size)
                        {
                            UnsafeUtility.MemCpy(at + copies[i + 1], from + copies[i], copies[i + 2]);
                        }
                    }
                }
                else if (Size == csSize)
                {
                    UnsafeUtility.MemCpy(at, from, Size);
                }
                foreach (var h in held) h.Put(from, at, (uint)Size, writer);
            }
        }

        internal override bool Same(in E a, in E b)
        {
            var x = a;
            var y = b;
            ref var p = ref UnsafeUtility.As<E, byte>(ref x);
            ref var q = ref UnsafeUtility.As<E, byte>(ref y);
            fixed (byte* one = &p)
            fixed (byte* two = &q)
            {
                if (copies == null) return held.Length > 0 ? PurrLayout.Changed(null, null, held, one, two) == null : UnsafeUtility.MemCmp(one, two, csSize) == 0;
                return PurrLayout.Changed(copies, null, held, one, two) == null;
            }
        }
    }

    // What can hold itself: the class Node's List<Node>, or a Dictionary, an array or a Queue of what has one again, and a Node
    // with a Node in it. The match says each such once in a value and names its place from then on, so that is one object here
    // too, and each is filled after the one that holds it, however far they go
    internal interface IPurrAgain
    {
        void Is(object made);
        unsafe void Fill(object value, byte* at, PurrPacket packet, PurrRunner runner);
        bool SameAs(object a, object b);
    }

    internal sealed unsafe class PurrAgainCodec<F> : PurrCodec<F>, IPurrAgain where F : class
    {
        PurrCodec<F> inner; // What reads one, and this again for those in it
        readonly int place; // Where the packet's handle is

        [Preserve]
        public PurrAgainCodec(int place, int size)
        {
            this.place = place;
            Size = size;
        }

        void IPurrAgain.Is(object made) => inner = (PurrCodec<F>)made;
        void IPurrAgain.Fill(object value, byte* at, PurrPacket packet, PurrRunner runner) => inner.Read(at, packet, runner, (F)value);
        bool IPurrAgain.SameAs(object a, object b) => inner.Same((F)a, (F)b);

        internal override F Read(byte* at, PurrPacket packet, PurrRunner runner, F had)
        {
            if (at == null || packet == null) return inner.Read(at, packet, runner, had);
            var all = PurrAround.Here;
            var handle = *(uint*)(at + place) & ~PurrPacket.Again;
            if (handle != 0 && all.Read.TryGetValue(handle, out var known) && known is F it) return it;
            // (what had it by another name was given it in this read already, and isn't emptied)
            var value = inner.Begin(at, packet, had != null && all.Given.Contains(had) ? null : had);
            if (value == null) return null;
            all.Fill(this, handle, (IntPtr)at, value, packet, runner);
            return value;
        }

        internal override F Mine(F had, F kept) => inner.Mine(had, kept);

        internal override void Write(in F value, byte* at, PurrLocalWriter writer, int offset)
        {
            if (value != null && !writer.Into(value))
            {
                UnsafeUtility.MemClear(at, Size);
                return;
            }
            try
            {
                inner.Write(value, at, writer, offset);
            }
            finally
            {
                if (value != null) PurrAround.Here.Written.Remove(value);
            }
        }

        // Two that are being compared already are the same, as far as they are compared there
        internal override bool Same(in F a, in F b)
        {
            if (ReferenceEquals(a, b)) return true;
            if (a == null || b == null) return inner.Same(a, b);
            var all = PurrAround.Here;
            if (!all.Compared.Add((a, b))) return true;
            all.ToCompare.Add((this, a, b));
            if (all.ToCompare.Count > 1) return true;
            try
            {
                for (var i = 0; i < all.ToCompare.Count; i++)
                {
                    var (by, one, two) = all.ToCompare[i];
                    if (!by.SameAs(one, two)) return false;
                }
                return true;
            }
            finally
            {
                all.ToCompare.Clear();
                all.Compared.Clear();
            }
        }
    }

    // What one read, write or compare of such has come by so far, each object by itself and not by what it holds
    internal sealed class PurrAround : IEqualityComparer<object>, IEqualityComparer<(object, object)>
    {
        [ThreadStatic] static PurrAround here;
        internal static PurrAround Here => here ??= new PurrAround();

        internal readonly Dictionary<uint, object> Read = new Dictionary<uint, object>(); // By its place in the packet
        internal readonly HashSet<object> Given, Written;
        internal readonly List<(IPurrAgain, IntPtr, object)> Next = new List<(IPurrAgain, IntPtr, object)>(); // Still to be filled
        internal readonly HashSet<(object, object)> Compared;
        internal readonly List<(IPurrAgain, object, object)> ToCompare = new List<(IPurrAgain, object, object)>();

        // Whether a game read here has a class with its own kind in it: the match says each such object once in all its
        // component has, and not in each field
        internal static bool Wide;
        int open;

        // Until Close, what was read stays known: around the fields of one component. Null where there's nothing to keep
        internal static PurrAround Open()
        {
            if (!Wide) return null;
            Here.open++;
            return here;
        }

        internal void Close()
        {
            if (--open == 0) Forget();
        }

        void Forget()
        {
            Read.Clear();
            Given.Clear();
        }

        // `value`, what the packet has at `handle`, filled by `by` after what holds it is
        internal unsafe void Fill(IPurrAgain by, uint handle, IntPtr at, object value, PurrPacket packet, PurrRunner runner)
        {
            Given.Add(value);
            if (handle != 0) Read[handle] = value;
            Next.Add((by, at, value));
            if (Next.Count > 1) return;
            try
            {
                for (var i = 0; i < Next.Count; i++)
                {
                    var (next, from, one) = Next[i];
                    next.Fill(one, (byte*)from, packet, runner);
                }
            }
            finally
            {
                Next.Clear();
                if (open == 0) Forget();
            }
        }

        PurrAround()
        {
            Given = new HashSet<object>(this);
            Written = new HashSet<object>(this);
            Compared = new HashSet<(object, object)>(this);
        }

        bool IEqualityComparer<object>.Equals(object a, object b) => ReferenceEquals(a, b);
        int IEqualityComparer<object>.GetHashCode(object one) => RuntimeHelpers.GetHashCode(one);
        bool IEqualityComparer<(object, object)>.Equals((object, object) a, (object, object) b) => ReferenceEquals(a.Item1, b.Item1) && ReferenceEquals(a.Item2, b.Item2);
        int IEqualityComparer<(object, object)>.GetHashCode((object, object) two) => unchecked(RuntimeHelpers.GetHashCode(two.Item1) * 31 + RuntimeHelpers.GetHashCode(two.Item2));
    }

    // An object of a class with its own kind in it, or null: a list of none or one in the match's bytes (PurrCodecs.IsOne)
    internal sealed unsafe class PurrOneCodec<F> : PurrCodec<F> where F : class
    {
        readonly PurrCodec<F> inner;

        [Preserve]
        public PurrOneCodec(PurrCodec<F> inner)
        {
            this.inner = inner;
            Size = 8;
        }

        byte* At(byte* at, PurrPacket packet)
        {
            var count = 0;
            var one = packet != null && at != null ? (byte*)packet.List(*(uint*)at, (uint)inner.Size, out count) : null;
            return count > 0 ? one : null;
        }

        internal override F Read(byte* at, PurrPacket packet, PurrRunner runner, F had) => inner.Read(At(at, packet), packet, runner, had);

        internal override F Begin(byte* at, PurrPacket packet, F had)
        {
            var one = At(at, packet);
            return one != null ? inner.Begin(one, packet, had) : null;
        }

        internal override F Mine(F had, F kept) => inner.Mine(had, kept);

        internal override void Write(in F value, byte* at, PurrLocalWriter writer, int offset)
        {
            *(ulong*)at = 0;
            var each = inner.Size;
            if (value == null || each > 4096) return; // An element bigger than any Purr makes a list of
            var handle = writer.Reserve(each, out var place);
            var one = stackalloc byte[each];
            for (var b = 0; b < each; b++) one[b] = 0;
            inner.Write(value, one, writer, -1);
            UnsafeUtility.MemCpy(writer.HeldAt(place), one, each);
            *(uint*)at = handle;
        }

        internal override bool Same(in F a, in F b) => inner.Same(a, b);
    }

    // A list: its elements side by side, each `inner.Size` bytes
    internal sealed unsafe class PurrListCodec<E> : PurrCodec<List<E>>
    {
        readonly PurrCodec<E> inner;

        [Preserve]
        public PurrListCodec(PurrCodec<E> inner)
        {
            this.inner = inner;
            Size = 8;
        }

        internal override List<E> Read(byte* at, PurrPacket packet, PurrRunner runner, List<E> had)
        {
            var count = 0;
            var items = packet != null && at != null ? (byte*)packet.List(((PurrText*)at)->handle, (uint)inner.Size, out count) : null;
            if (items == null) count = 0;
            var list = had ?? new List<E>(count);
            for (var i = 0; i < count; i++)
            {
                if (i < list.Count) list[i] = inner.Read(items + (long)i * inner.Size, packet, runner, list[i]);
                else list.Add(inner.Read(items + (long)i * inner.Size, packet, runner, default));
            }
            if (list.Count > count) list.RemoveRange(count, list.Count - count);
            return list;
        }

        internal override List<E> Begin(byte* at, PurrPacket packet, List<E> had) => had ?? new List<E>();

        internal override List<E> Mine(List<E> had, List<E> kept)
        {
            if (!ReferenceEquals(had, kept)) had?.Clear();
            return had;
        }

        internal override void Write(in List<E> value, byte* at, PurrLocalWriter writer, int offset)
        {
            *(ulong*)at = 0;
            if (value == null || value.Count == 0) return;
            if (inner.Size > 4096) return; // An element bigger than any Purr makes a list of
            var each = inner.Size;
            var handle = writer.Reserve(value.Count * each, out var place);
            var one = stackalloc byte[each];
            for (var i = 0; i < value.Count; i++)
            {
                for (var b = 0; b < each; b++) one[b] = 0;
                inner.Write(value[i], one, writer, -1);
                // Where the list's bytes are once the element's own text and containers are written
                UnsafeUtility.MemCpy(writer.HeldAt(place + i * each), one, each);
            }
            *(uint*)at = handle;
        }

        internal override bool Same(in List<E> a, in List<E> b)
        {
            var count = a?.Count ?? 0;
            if (count != (b?.Count ?? 0)) return false;
            for (var i = 0; i < count; i++)
            {
                if (!inner.Same(a[i], b[i])) return false;
            }
            return true;
        }
    }

    // An array, which Purr has as a list: read into the array read before where that is as long
    internal sealed unsafe class PurrArrayCodec<E> : PurrCodec<E[]>
    {
        readonly PurrCodec<E> inner;

        [Preserve]
        public PurrArrayCodec(PurrCodec<E> inner)
        {
            this.inner = inner;
            Size = 8;
        }

        internal override E[] Begin(byte* at, PurrPacket packet, E[] had)
        {
            packet.List(((PurrText*)at)->handle, (uint)inner.Size, out var count);
            return had != null && had.Length == count ? had : new E[count];
        }

        internal override E[] Read(byte* at, PurrPacket packet, PurrRunner runner, E[] had)
        {
            var count = 0;
            var items = packet != null && at != null ? (byte*)packet.List(((PurrText*)at)->handle, (uint)inner.Size, out count) : null;
            if (items == null) count = 0;
            var array = had != null && had.Length == count ? had : count == 0 ? Array.Empty<E>() : new E[count];
            for (var i = 0; i < count; i++) array[i] = inner.Read(items + (long)i * inner.Size, packet, runner, array[i]);
            return array;
        }

        internal override E[] Mine(E[] had, E[] kept) => ReferenceEquals(had, kept) ? had : null;

        internal override void Write(in E[] value, byte* at, PurrLocalWriter writer, int offset)
        {
            *(ulong*)at = 0;
            if (value == null || value.Length == 0) return;
            if (inner.Size > 4096) return; // An element bigger than any Purr makes a list of
            var each = inner.Size;
            var handle = writer.Reserve(value.Length * each, out var place);
            var one = stackalloc byte[each];
            for (var i = 0; i < value.Length; i++)
            {
                for (var b = 0; b < each; b++) one[b] = 0;
                inner.Write(value[i], one, writer, -1);
                // Where the list's bytes are once the element's own text and containers are written
                UnsafeUtility.MemCpy(writer.HeldAt(place + i * each), one, each);
            }
            *(uint*)at = handle;
        }

        internal override bool Same(in E[] a, in E[] b)
        {
            var count = a?.Length ?? 0;
            if (count != (b?.Length ?? 0)) return false;
            for (var i = 0; i < count; i++)
            {
                if (!inner.Same(a[i], b[i])) return false;
            }
            return true;
        }
    }

    // A one-dimensional array whose element bytes match the packet's as they are: copied whole, keeping every bit
    internal sealed unsafe class PurrDirectArrayCodec<E> : PurrCodec<E[]> where E : unmanaged
    {
        [Preserve]
        public PurrDirectArrayCodec(PurrCodec<E> inner)
        {
            Size = 8;
        }

        internal override E[] Read(byte* at, PurrPacket packet, PurrRunner runner, E[] had)
        {
            var count = 0;
            var items = packet != null && at != null ? (byte*)packet.List(((PurrText*)at)->handle, (uint)sizeof(E), out count) : null;
            if (items == null) count = 0;
            var array = had != null && had.Length == count ? had : count == 0 ? Array.Empty<E>() : new E[count];
            if (count > 0)
            {
                fixed (E* dst = array) UnsafeUtility.MemCpy(dst, items, (long)count * sizeof(E));
            }
            return array;
        }

        internal override E[] Mine(E[] had, E[] kept) => ReferenceEquals(had, kept) ? had : null;

        internal override void Write(in E[] value, byte* at, PurrLocalWriter writer, int offset)
        {
            *(ulong*)at = 0;
            if (value == null || value.Length == 0) return;
            if (sizeof(E) > 4096) return;
            var bytes = (long)value.Length * sizeof(E);
            var handle = writer.ReserveRaw(bytes, out var place);
            fixed (E* src = value) UnsafeUtility.MemCpy(writer.HeldAt(place), src, bytes);
            *(uint*)at = handle;
        }

        internal override bool Same(in E[] a, in E[] b)
        {
            var count = a?.Length ?? 0;
            if (count != (b?.Length ?? 0)) return false;
            if (count == 0) return true;
            fixed (E* p = a)
            fixed (E* q = b)
            {
                return UnsafeUtility.MemCmp(p, q, (long)count * sizeof(E)) == 0;
            }
        }
    }

    // An array of a length said ([Length(4)] int[]): its elements side by side, where the value is
    internal sealed unsafe class PurrFixedArrayCodec<E> : PurrCodec<E[]>
    {
        readonly PurrCodec<E> inner;
        readonly int count;

        [Preserve]
        public PurrFixedArrayCodec(PurrCodec<E> inner, int count)
        {
            this.inner = inner;
            this.count = count;
            Size = inner.Size * count;
        }

        internal override E[] Read(byte* at, PurrPacket packet, PurrRunner runner, E[] had)
        {
            var array = had != null && had.Length == count ? had : new E[count];
            for (var i = 0; i < count; i++) array[i] = inner.Read(at != null ? at + i * inner.Size : null, packet, runner, array[i]);
            return array;
        }

        internal override E[] Mine(E[] had, E[] kept) => ReferenceEquals(had, kept) ? had : null;

        // Zeros past what is given, as where nothing is
        internal override void Write(in E[] value, byte* at, PurrLocalWriter writer, int offset)
        {
            if (value != null && value.Length != count)
            {
                PurrLayout.Say($"Purr: an array of {value.Length} {typeof(E).Name} was given where the game keeps {count} ([Length({count})]): it has the first {Math.Min(count, value.Length)} and zeros after them. " +
                               $"Give it an array of {count}.");
            }
            for (var i = 0; i < Size; i++) at[i] = 0;
            for (var i = 0; value != null && i < value.Length && i < count; i++) inner.Write(value[i], at + i * inner.Size, writer, -1);
        }

        internal override bool Same(in E[] a, in E[] b)
        {
            for (var i = 0; i < count; i++)
            {
                if (!inner.Same(a != null && i < a.Length ? a[i] : default, b != null && i < b.Length ? b[i] : default)) return false;
            }
            return true;
        }
    }

    // A value that may be none (`int?`): Purr's `T?` as it is stored, its value at `value` and whether there is one
    // at `ok`
    internal sealed unsafe class PurrMaybeCodec<E> : PurrCodec<E?> where E : struct
    {
        readonly PurrCodec<E> inner;
        readonly int value, ok;

        [Preserve]
        public PurrMaybeCodec(PurrCodec<E> inner, int value, int ok, int size)
        {
            this.inner = inner;
            this.value = value;
            this.ok = ok;
            Size = size;
        }

        internal override E? Read(byte* at, PurrPacket packet, PurrRunner runner, E? had)
        {
            if (at == null || at[ok] == 0) return null;
            return inner.Read(at + value, packet, runner, had ?? default);
        }

        internal override E? Mine(E? had, E? kept) => had.HasValue ? inner.Mine(had.Value, kept ?? default) : had;

        internal override void Write(in E? given, byte* at, PurrLocalWriter writer, int offset)
        {
            for (var i = 0; i < inner.Size; i++) at[value + i] = 0;
            at[ok] = given.HasValue ? (byte)1 : (byte)0;
            if (given.HasValue) inner.Write(given.Value, at + value, writer, -1);
        }

        internal override bool Same(in E? a, in E? b) => a.HasValue == b.HasValue && (!a.HasValue || inner.Same(a.Value, b.Value));
    }

    // ...and one C# has as a reference that may be null (text, a list, an array)
    internal sealed unsafe class PurrMaybeHeldCodec<F> : PurrCodec<F> where F : class
    {
        readonly PurrCodec<F> inner;
        readonly int value, ok;

        [Preserve]
        public PurrMaybeHeldCodec(PurrCodec<F> inner, int value, int ok, int size)
        {
            this.inner = inner;
            this.value = value;
            this.ok = ok;
            Size = size;
        }

        internal override F Read(byte* at, PurrPacket packet, PurrRunner runner, F had)
        {
            if (at == null || at[ok] == 0) return null;
            return inner.Read(at + value, packet, runner, had);
        }

        internal override F Mine(F had, F kept) => had != null ? inner.Mine(had, kept) : null;

        internal override void Write(in F given, byte* at, PurrLocalWriter writer, int offset)
        {
            for (var i = 0; i < inner.Size; i++) at[value + i] = 0;
            at[ok] = given != null ? (byte)1 : (byte)0;
            if (given != null) inner.Write(given, at + value, writer, -1);
        }

        internal override bool Same(in F a, in F b) => (a == null) == (b == null) && (a == null || inner.Same(a, b));
    }

    // A set: its count, 0, then its keys (to 8 bytes)
    internal sealed unsafe class PurrSetCodec<E> : PurrCodec<HashSet<E>>
    {
        readonly PurrCodec<E> inner;
        readonly List<E> before = new List<E>(); // What the set had, while a read makes it again

        [Preserve]
        public PurrSetCodec(PurrCodec<E> inner)
        {
            this.inner = inner;
            Size = 32;
        }

        internal override HashSet<E> Read(byte* at, PurrPacket packet, PurrRunner runner, HashSet<E> had)
        {
            byte* keys = null;
            var count = at != null ? Counted(packet, *(uint*)at, (uint)inner.Size, 0, out keys, out _) : 0;
            var set = had ?? new HashSet<E>();
            var start = before.Count;
            foreach (var item in set) before.Add(item);
            set.Clear();
            for (var i = 0; i < count; i++)
            {
                set.Add(inner.Read(keys + (long)i * inner.Size, packet, runner, start + i < before.Count ? before[start + i] : default));
            }
            before.RemoveRange(start, before.Count - start);
            return set;
        }

        internal override HashSet<E> Mine(HashSet<E> had, HashSet<E> kept)
        {
            if (!ReferenceEquals(had, kept)) had?.Clear();
            return had;
        }

        internal override void Write(in HashSet<E> value, byte* at, PurrLocalWriter writer, int offset)
        {
            for (var b = 0; b < Size; b++) at[b] = 0;
            if (value == null || value.Count == 0 || inner.Size > 4096) return;
            var each = inner.Size;
            var keys = (value.Count * each + 7) & ~7;
            var handle = writer.Reserve(8 + keys, out var place);
            *(uint*)writer.HeldAt(place) = (uint)value.Count;
            var one = stackalloc byte[each];
            var i = 0;
            foreach (var item in value)
            {
                for (var b = 0; b < each; b++) one[b] = 0;
                inner.Write(item, one, writer, -1);
                UnsafeUtility.MemCpy(writer.HeldAt(place + 8 + i++ * each), one, each);
            }
            *(uint*)at = handle;
        }

        internal override bool Same(in HashSet<E> a, in HashSet<E> b) => PurrSame.Set(a, b);

        // A map's or set's entry: its count, its keys after 8 bytes, its values after them (to 8 bytes); 0 where it
        // doesn't hold what it says
        internal static int Counted(PurrPacket packet, uint handle, uint keySize, uint valueSize, out byte* keys, out byte* values)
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
    }

    // A map: its count, 0, its keys (to 8 bytes), then its values
    internal sealed unsafe class PurrMapCodec<K, V> : PurrCodec<Dictionary<K, V>>
    {
        readonly PurrCodec<K> key;
        readonly PurrCodec<V> value;
        readonly List<K> keysBefore = new List<K>();
        readonly List<V> valuesBefore = new List<V>();
        // Asked first: an unoptimized build boxes a number to compare it with null, for each key of each frame
        static readonly bool Nullable = default(K) == null;

        [Preserve]
        public PurrMapCodec(PurrCodec<K> key, PurrCodec<V> value)
        {
            this.key = key;
            this.value = value;
            Size = 32;
        }

        internal override Dictionary<K, V> Read(byte* at, PurrPacket packet, PurrRunner runner, Dictionary<K, V> had)
        {
            byte* keys = null, values = null;
            var count = at != null ? PurrSetCodec<K>.Counted(packet, *(uint*)at, (uint)key.Size, (uint)value.Size, out keys, out values) : 0;
            var map = had ?? new Dictionary<K, V>();
            var keyStart = keysBefore.Count;
            var valueStart = valuesBefore.Count;
            foreach (var pair in map)
            {
                keysBefore.Add(pair.Key);
                valuesBefore.Add(pair.Value);
            }
            var was = keysBefore.Count - keyStart;
            map.Clear();
            for (var i = 0; i < count; i++)
            {
                var k = key.Read(keys + (long)i * key.Size, packet, runner, i < was ? keysBefore[keyStart + i] : default);
                if (Nullable && k == null) continue;
                map[k] = value.Read(values + (long)i * value.Size, packet, runner, i < was ? valuesBefore[valueStart + i] : default);
            }
            keysBefore.RemoveRange(keyStart, keysBefore.Count - keyStart);
            valuesBefore.RemoveRange(valueStart, valuesBefore.Count - valueStart);
            return map;
        }

        internal override Dictionary<K, V> Begin(byte* at, PurrPacket packet, Dictionary<K, V> had) => had ?? new Dictionary<K, V>();

        internal override Dictionary<K, V> Mine(Dictionary<K, V> had, Dictionary<K, V> kept)
        {
            if (!ReferenceEquals(had, kept)) had?.Clear();
            return had;
        }

        internal override void Write(in Dictionary<K, V> items, byte* at, PurrLocalWriter writer, int offset)
        {
            for (var b = 0; b < Size; b++) at[b] = 0;
            if (items == null || items.Count == 0 || key.Size > 4096 || value.Size > 4096) return;
            var keys = (items.Count * key.Size + 7) & ~7;
            var handle = writer.Reserve(8 + keys + items.Count * value.Size, out var place);
            *(uint*)writer.HeldAt(place) = (uint)items.Count;
            var k = stackalloc byte[key.Size];
            var v = stackalloc byte[value.Size];
            var i = 0;
            foreach (var pair in items)
            {
                for (var b = 0; b < key.Size; b++) k[b] = 0;
                for (var b = 0; b < value.Size; b++) v[b] = 0;
                key.Write(pair.Key, k, writer, -1);
                value.Write(pair.Value, v, writer, -1);
                UnsafeUtility.MemCpy(writer.HeldAt(place + 8 + i * key.Size), k, key.Size);
                UnsafeUtility.MemCpy(writer.HeldAt(place + 8 + keys + i * value.Size), v, value.Size);
                i++;
            }
            *(uint*)at = handle;
        }

        internal override bool Same(in Dictionary<K, V> a, in Dictionary<K, V> b)
        {
            var count = a?.Count ?? 0;
            if (count != (b?.Count ?? 0)) return false;
            if (count == 0) return true;
            foreach (var pair in a)
            {
                if (!b.TryGetValue(pair.Key, out var other) || !value.Same(pair.Value, other)) return false;
            }
            return true;
        }
    }

    // One of Unity's objects (a Mesh, a Material, an AudioClip): the number the runner holds it by
    internal sealed unsafe class PurrObjectCodec<O> : PurrCodec<O> where O : UnityEngine.Object
    {
        [Preserve]
        public PurrObjectCodec()
        {
            Size = 8;
        }

        internal override O Read(byte* at, PurrPacket packet, PurrRunner runner, O had)
        {
            return at != null ? PurrRunner.UnityObject<O>(runner, *(ulong*)at) : null;
        }

        internal override void Write(in O value, byte* at, PurrLocalWriter writer, int offset)
        {
            // A local part's own is handed over by its place too, as an Inspector's is
            *(ulong*)at = offset >= 0 ? writer.Object((uint)offset, value) : writer.Object(value);
        }

        internal override bool Same(in O a, in O b) => PurrSame.Object(a, b);
    }

    // A prefab, which the match has by its number in the build: the project's own, as the Inspector's field names it, its
    // GameObject or the component `P` on its root. Null for none, and for an effect, which the match makes nothing from
    internal sealed unsafe class PurrPrefabCodec<P> : PurrCodec<P> where P : UnityEngine.Object
    {
        readonly PurrSchemaEnum names;
        readonly Dictionary<int, P> found = new Dictionary<int, P>(); // Each looked for once in a build's `map`
        PurrUnityMap map;

        [Preserve]
        public PurrPrefabCodec(PurrSchemaEnum names, int size)
        {
            this.names = names;
            Size = size;
        }

        internal override P Read(byte* at, PurrPacket packet, PurrRunner runner, P had)
        {
            return at == null ? null : Of(runner, Size == 1 ? *at : Size == 2 ? *(ushort*)at : *(int*)at);
        }

        P Of(PurrRunner runner, int number)
        {
            if (number == 0 || runner == null) return null;
            if (!ReferenceEquals(map, runner.map))
            {
                map = runner.map;
                found.Clear();
            }
            if (found.TryGetValue(number, out var known)) return known;
            var place = Array.IndexOf(names.values, number);
            var prefab = place >= 0 && place < names.members.Length ? runner.PrefabNamed(names.members[place]) : null;
            if (prefab != null && !(prefab is P)) return found[number] = prefab.TryGetComponent<P>(out var part) ? part : null;
            return found[number] = prefab as P;
        }

        internal override void Write(in P value, byte* at, PurrLocalWriter writer, int offset)
        {
            var number = 0;
            for (var i = 0; value != null && i < names.values.Length && number == 0; i++)
            {
                if (ReferenceEquals(Of(PurrRunner.current, names.values[i]), value)) number = names.values[i];
            }
            if (Size == 1) *at = (byte)number;
            else if (Size == 2) *(ushort*)at = (ushort)number;
            else *(int*)at = number;
        }

        internal override bool Same(in P a, in P b) => PurrSame.Object(a, b);
    }

    // A command's payload values given as objects (PurrRunner.SendCommand), each into its field of the command's value as
    // the schema lays it out
    internal static unsafe class PurrCommandValues
    {
        // Null once `value` is at `at`, `field`'s place; else what's wrong, said after the field's name
        internal static string Pack(byte* at, PurrSchema schema, PurrSchemaField field, object value, PurrLocalWriter writer)
        {
            return Pack(at, schema, field.type, field.shape, value, writer);
        }

        // ...of the Purr type `named`, whose shape is the schema's `index`
        static string Pack(byte* at, PurrSchema schema, string named, int index, object value, PurrLocalWriter writer)
        {
            var shape = schema.Shape(index);
            if (shape == null) return $"is a {named}, which can't be sent from here";
            if (value != null && shape.kind == "optional" && schema.Type(shape.@ref) is PurrSchemaType stored)
            {
                var no = Pack(at + stored.Field("value").offset, schema, named, shape.item, value, writer);
                if (no == null) at[stored.Field("ok").offset] = 1;
                return no;
            }
            if (value is IConvertible number && !(value is string)) return Number(at, shape, number);
            if (value == null)
            {
                switch (shape.kind)
                {
                    // None: an empty text or list, no entity, a value that isn't there
                    case "text": case "list": case "entity": case "localEntity": case "optional":
                        UnsafeUtility.MemClear(at, shape.size);
                        return null;
                    default: return "needs a value";
                }
            }
            var type = value.GetType();
            var codec = schema.Given(type, index, out var why);
            if (codec == null) return why ?? $"is a {named}, but got {Named(type)}";
            codec.WriteAny(value, at, writer);
            return null;
        }

        // A number, a bool, a character or an enum's member
        static string Number(byte* at, PurrSchemaShape shape, IConvertible value)
        {
            var few = shape.size < 4;
            try
            {
                if (shape.dim <= 1)
                {
                    switch (shape.kind)
                    {
                        case "float": *(float*)at = Convert.ToSingle(value); return null;
                        case "double": *(double*)at = Convert.ToDouble(value); return null;
                        case "bool": *at = Convert.ToBoolean(value) ? (byte)1 : (byte)0; return null;
                        case "long": return Whole(at, shape, value, long.MinValue, long.MaxValue);
                        case "byte": return Whole(at, shape, value, 0, byte.MaxValue);
                        case "char": return Whole(at, shape, value, 0, 0x10FFFF);
                        // A uint is its bits; an enum kept in a byte or two has no negative numbers
                        case "int": return Whole(at, shape, value, int.MinValue, value is uint ? uint.MaxValue : int.MaxValue);
                        case "enum": return Whole(at, shape, value, few ? 0 : int.MinValue, few ? (1L << (int)(shape.size * 8)) - 1 : uint.MaxValue);
                    }
                }
            }
            catch (Exception e) when (e is InvalidCastException || e is OverflowException || e is FormatException)
            {
                return $"is a {shape.type}, but got {value}";
            }
            return $"is a {shape.type}, but got {Named(value.GetType())}";
        }

        static string Whole(byte* at, PurrSchemaShape shape, IConvertible value, long least, long most)
        {
            var n = Convert.ToInt64(value); // Which rounds 2.5: a whole number is one
            if (n < least || n > most || (value is float || value is double || value is decimal) && Convert.ToDouble(value) != n)
            {
                return shape.kind == "enum" || shape.kind == "long" ? $"is a {shape.type}, but got {value}"
                    : $"is a {shape.type}, a whole number from {least} to {most}, but got {value}";
            }
            if (shape.size == 1) *at = (byte)n;
            else if (shape.size == 2) *(ushort*)at = (ushort)n;
            else if (shape.size == 4) *(int*)at = unchecked((int)n);
            else *(long*)at = n;
            return null;
        }

        static string Named(Type type)
        {
            var item = type.IsArray ? type.GetElementType()
                : type.IsGenericType && type.GetGenericTypeDefinition() == typeof(List<>) ? type.GetGenericArguments()[0] : null;
            return item != null ? $"a list of {item.Name}" : $"a {type.Name}";
        }

        // Why a value of `cs` isn't the shape `index`: a struct has each of the game's fields and no other, by their names.
        // Null where it is, and for a type the codecs refuse
        internal static string Unlike(Type cs, PurrSchema schema, int index, int depth = 0)
        {
            var shape = schema.Shape(index);
            if (shape == null || depth > 16) return null;
            if (shape.kind == "optional") return Unlike(Nullable.GetUnderlyingType(cs) ?? cs, schema, shape.item, depth + 1);
            if (shape.kind == "list")
            {
                return PurrCodecs.IsOne(shape) ? null : cs.IsArray ? Unlike(cs.GetElementType(), schema, shape.item, depth + 1)
                    : cs.IsGenericType ? Unlike(cs.GetGenericArguments()[0], schema, shape.item, depth + 1) : null;
            }
            if (shape.kind != "struct" || !cs.IsValueType || cs.IsPrimitive || cs.IsEnum || PurrCodecs.Own.ContainsKey(cs)) return null;
            var laid = schema.Type(shape.@ref);
            var fields = cs.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic);
            foreach (var field in fields)
            {
                var has = laid.Field(field.Name);
                if (has == null) return $"is a {shape.type}, which has no `{field.Name}` as the {cs.Name} given has";
                if (PurrCodecs.Make(field.FieldType, schema, has.shape) == null) return $"is a {shape.type}, whose `{field.Name}` is {has.type}, but got one with a {field.FieldType.Name}";
                var inside = Unlike(field.FieldType, schema, has.shape, depth + 1);
                if (inside != null) return inside;
            }
            foreach (var has in laid.fields)
            {
                if (!Array.Exists(fields, field => field.Name == has.name)) return $"is a {shape.type}, whose `{has.name}` the {cs.Name} given hasn't";
            }
            return null;
        }
    }

    // The last value of `T` read by something that reads it again (an entity's Get<T>, the runner's Get<T>), whose
    // lists, maps, sets, grids and text the next read fills where they are: held in a class, so keeping it boxes
    // nothing
    internal sealed class PurrKept<T>
    {
        internal T Value;
    }

    // What a singleton's struct has that the match doesn't hold, put into the value just read: a Session's room and region
    // (PurrCSharpRuntime, which knows the type). Null for any other
    internal static class PurrTold<T>
    {
        internal static Func<PurrRunner, T, T> Tell;
    }

    // What reads a data struct of dev.purrnet.cheetah.generated's (PurrNet.Cheetah.Game.Ball) from the schema's bytes, as purr writes it
    public unsafe delegate T PurrDataReader<T>(byte* bytes, PurrPacket packet, PurrRunner runner, T had);

    internal static class PurrData<T>
    {
        internal static string Name;
        internal static PurrDataReader<T> Read;
        internal static PurrDataReader<T> ReadLocal; // Its local fields, from its type's local part
        internal static PurrDataWriter<T> Write;      // All of it, into its type's layout (a local singleton's)
        internal static PurrDataWriter<T> WriteLocal; // Its local fields, into its type's local part
        internal static PurrDataChanged<T> Changed;   // Which of its match fields two values differ in
    }

    // What dev.purrnet.cheetah.generated's readers call
    public static unsafe class PurrConvert
    {
        // A value as another type of its size, bit for bit: a layout's Vector2 as Unity.Mathematics' float2
        public static To Bits<From, To>(From value) where From : unmanaged where To : unmanaged
        {
            return sizeof(From) == sizeof(To) ? *(To*)&value : default;
        }

        // A player's place in the match as the player PurrNet has there, and back (PurrRunner.Players.cs)
        public static PlayerID Player(uint place, PurrRunner runner) => runner != null ? runner.PlayerOf(place) : PurrRunner.PlayerAt(place);

        public static uint Place(PlayerID player) => PurrRunner.PlaceAt(player);

        // A value of any type of the schema's (Purr's own built-in structs, as PurrNet.Cheetah.Api has them) from its bytes
        public static T Value<T>(byte* bytes, uint size, PurrPacket packet, PurrRunner runner)
        {
            return PurrValue<T>.Read(runner != null ? runner.schema : null, bytes, size, packet, runner, default);
        }
    }

    // A struct's value read from the schema's bytes, for what takes any type (PurrRunner.Get<T>, On<T>): a Value of
    // purr's (PurrTypeAttribute names its type) whole, a struct of the game's own C# by PurrLayout.
    internal static unsafe class PurrValue<T>
    {
        static PurrSchema seen;
        static int index = -1;
        static int[] copies;
        static PurrHeld[] held = Array.Empty<PurrHeld>(); // What holds references, of a struct of the game's own C#
        static readonly bool Own;
        internal static readonly bool Local;
        internal static readonly string Name, Qualified;
        static readonly int Size;
        static readonly bool Struct = typeof(T).IsValueType; // (Asked of the type once: a player asks by reflection)
        static readonly bool Unmanaged;
        // Whether a value of it holds references (text, lists, maps, sets, grids, Unity's objects), which a read fills
        // where the value read before has them: what reads one again keeps that value (PurrKept)
        internal static readonly bool Holds;

        static PurrValue()
        {
            Unmanaged = typeof(T).IsValueType && UnsafeUtility.IsUnmanaged(typeof(T));
            Holds = typeof(T).IsValueType && !Unmanaged;
            var attribute = (PurrTypeAttribute)Attribute.GetCustomAttribute(typeof(T), typeof(PurrTypeAttribute));
            Name = attribute?.Name ?? typeof(T).Name;
            Local = attribute?.Local ?? false;
            Own = attribute == null;
            Qualified = typeof(T).Namespace != null ? typeof(T).Namespace + "." + typeof(T).Name : typeof(T).Name;
            Size = typeof(T).IsValueType ? PurrLayout.SizeOf(typeof(T)) : 0;
        }

        // Its Purr name: a data struct's of dev.purrnet.cheetah.generated as registered (PurrTypes.Data), a Value's by its attribute, else
        // a C# struct's own name
        internal static string PurrName => PurrData<T>.Name ?? Name;

        // The schema's type of `T`, or -1
        internal static int Index(PurrSchema schema)
        {
            if (schema == null || !Struct) return -1;
            if (schema != seen || registered != PurrData<T>.Read)
            {
                seen = schema;
                registered = PurrData<T>.Read;
                var i = schema.TypeIndex(PurrName);
                if (i < 0 && Own && registered == null) i = schema.TypeIndex(Qualified);
                index = Local && i >= 0 ? schema.types[i].local : i;
                var own = Own && registered == null && index >= 0;
                names = own ? new List<string>() : null;
                var holding = own ? new List<PurrHeld>() : null;
                copies = own ? PurrLayout.Plan(typeof(T), schema, index, false, names, holding) : null;
                held = holding != null ? holding.ToArray() : Array.Empty<PurrHeld>();
                // A struct of the game's own C# reads and writes its [Local] fields from its local part, by name
                var part = !Local && index >= 0 ? schema.types[index].local : -1;
                var localHolding = own && part >= 0 ? new List<PurrHeld>() : null;
                localCopies = own && part >= 0 ? PurrLayout.Plan(typeof(T), schema, part, true, null, localHolding) : null;
                localHeld = localHolding != null ? localHolding.ToArray() : Array.Empty<PurrHeld>();
                local = part >= 0 && (PurrData<T>.ReadLocal != null || (localCopies != null && localCopies.Length > 0) || localHeld.Length > 0)
                    ? part
                    : -1;
            }
            return index;
        }

        static PurrDataReader<T> registered;
        static int local = -1;
        static int[] localCopies; // A struct of the game's own C#'s [Local] fields, from its local part (PurrLayout.Plan)
        static PurrHeld[] localHeld = Array.Empty<PurrHeld>(); // ...and those of them that hold references
        static List<string> names; // ...and the fields of `copies`, by name

        // Whether a read fills the references the value read before has (a struct of the game's own C# holding text,
        // lists, maps, sets or Unity's objects), rather than starting from zero
        static bool Fills => held.Length > 0 || localHeld.Length > 0;

        // Whether the struct is local state as a whole ([Local] on it): a local singleton of the game's
        internal static readonly bool WhollyLocal = typeof(T).IsValueType && PurrLayout.LocalType(typeof(T));

        // The schema's type of `T`'s local fields, for a data struct of dev.purrnet.cheetah.generated's with any, or a struct of the
        // game's own C# with [Local] fields; else -1
        internal static int LocalIndex(PurrSchema schema)
        {
            return Index(schema) >= 0 ? local : -1;
        }

        // Plan returns null only for an exact match. Generated codecs and split local rows
        // still need decoding, even when their storage happens to have the same size.
        internal static bool Direct(uint stride) =>
            Unmanaged && registered == null && copies == null && local < 0 && Size > 0 && stride == Size;

        // `had` with its local fields read from the local part's value at `bytes` (`stride` bytes): none, for a struct of
        // the game's own C#, where there are none
        internal static T ReadLocal(byte* bytes, uint stride, PurrPacket packet, PurrRunner runner, T had)
        {
            if (runner == null) return ReadLocalHeld(bytes, stride, packet, runner, had);
            runner.Reading++; // A reader: the packet isn't written again under it (PurrRunner.Reading)
            try { return ReadLocalHeld(bytes, stride, packet, runner, had); }
            finally { runner.Reading--; }
        }

        static T ReadLocalHeld(byte* bytes, uint stride, PurrPacket packet, PurrRunner runner, T had)
        {
            var read = PurrData<T>.ReadLocal;
            if (read != null) return bytes != null ? read(bytes, packet, runner, had) : had;
            if (localCopies == null) return had;
            var value = had;
            ref var start = ref UnsafeUtility.As<T, byte>(ref value);
            fixed (byte* into = &start)
            {
                if (bytes == null)
                {
                    for (var i = 0; i + 2 < localCopies.Length; i += 3) UnsafeUtility.MemClear(into + localCopies[i], localCopies[i + 2] < 0 ? 4 : localCopies[i + 2]);
                    foreach (var h in localHeld) h.Clear(into);
                    return value;
                }
                PurrLayout.Copy(localCopies, bytes, stride, into, runner);
                PurrHeld.ReadAll(localHeld, into, bytes, stride, packet, runner);
            }
            return value;
        }

        // Whether `T`'s values can be written into the local state: a data struct of dev.purrnet.cheetah.generated's, or a struct of the
        // game's own C#
        internal static bool Writes(bool whole)
        {
            if (registered != null) return whole ? PurrData<T>.Write != null : PurrData<T>.WriteLocal != null;
            if (!typeof(T).IsValueType) return false;
            return whole ? copies != null || (Unmanaged && Size > 0) : localCopies != null;
        }

        // `value` into the local state's value at `into` (`stride` bytes, holding what the local state has now): all of
        // it (`whole`, a local singleton's), or its local fields
        internal static void Write(in T value, byte* into, uint stride, PurrLocalWriter writer, bool whole)
        {
            if (registered != null)
            {
                (whole ? PurrData<T>.Write : PurrData<T>.WriteLocal)?.Invoke(value, into, writer);
                return;
            }
            if (!typeof(T).IsValueType) return;
            var plan = whole ? copies : localCopies;
            var holding = whole ? held : localHeld;
            var copy = value;
            ref var start = ref UnsafeUtility.As<T, byte>(ref copy);
            fixed (byte* from = &start)
            {
                if (plan != null) PurrLayout.Put(plan, from, into, stride, writer);
                else if (whole && Unmanaged && stride == (uint)Size) UnsafeUtility.MemCpy(into, from, Size);
                foreach (var h in holding) h.Put(from, into, stride, writer);
            }
        }

        // The first of the match fields `value` and `now` differ in, by its name; null where they're the same
        internal static string Changed(in T value, in T now)
        {
            if (registered != null) return PurrData<T>.Changed?.Invoke(value, now);
            if (!typeof(T).IsValueType || (!Unmanaged && copies == null)) return null;
            var a = value;
            var b = now;
            ref var x = ref UnsafeUtility.As<T, byte>(ref a);
            ref var y = ref UnsafeUtility.As<T, byte>(ref b);
            fixed (byte* p = &x)
            fixed (byte* q = &y)
            {
                if (copies != null) return PurrLayout.Changed(copies, names, held, p, q);
                return UnsafeUtility.MemCmp(p, q, Size) != 0 ? Name : null;
            }
        }

        // The schema's value of `T`, `stride` bytes; zero for none, or a Value of another size. A data struct of
        // dev.purrnet.cheetah.generated's reads its text and containers from `packet`, filling `had`'s, and so does a struct of the
        // game's own C# that holds any.
        internal static T Read(PurrSchema schema, byte* bytes, uint stride, PurrPacket packet, PurrRunner runner, T had)
        {
            if (bytes == null || Index(schema) < 0) return default;
            if (runner == null) return ReadHeld(bytes, stride, packet, runner, had);
            runner.Reading++; // A reader: the packet isn't written again under it (PurrRunner.Reading)
            try { return ReadHeld(bytes, stride, packet, runner, had); }
            finally { runner.Reading--; }
        }

        static T ReadHeld(byte* bytes, uint stride, PurrPacket packet, PurrRunner runner, T had)
        {
            T value = default;
            if (registered != null)
            {
                var around = PurrAround.Open();
                try { return registered(bytes, packet, runner, had); }
                finally { around?.Close(); }
            }
            if (copies == null && !Unmanaged) return value;
            if (Fills) value = had;
            ref var start = ref UnsafeUtility.As<T, byte>(ref value);
            fixed (byte* into = &start)
            {
                if (copies != null) PurrLayout.Copy(copies, bytes, stride, into, runner);
                else if (stride == (uint)Size) UnsafeUtility.MemCpy(into, bytes, Size);
                PurrHeld.ReadAll(held, into, bytes, stride, packet, runner);
            }
            return value;
        }
    }
}
