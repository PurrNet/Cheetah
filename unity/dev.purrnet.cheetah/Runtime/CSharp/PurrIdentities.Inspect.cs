// What Unity's Inspector shows of a simulated object in Play. A frame stores only the fields plain C# reads
// (PurrIdentities.cs), so every other field on the object is what it was made with, and an Inspector would show that
// as if it were the match's. For the objects an Inspector shows, and no other, the editor calls Inspect here
// (Editor/PurrInspected.cs): every field of their simulated classes then holds the frame's value.
//
// What the post-processor's fill stores (numbers, text, vectors, references, lists of those, the game's own structs)
// is stored by it, for the one instance. The rest of what Unity saves and so shows (an array, a list of text or of
// the game's own rows, a Transform, a prefab) is read here by the field's type. A field the running game has no value
// of that C# can hold stays as it is.
//
// The frame's own pass isn't changed by any of this, and a player has none of it.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.InteropServices;
using UnsafeUtility = Unity.Collections.LowLevel.Unsafe.UnsafeUtility;

// This namespace is inside PurrNet.Cheetah, so Unity's Object and GameObject are named in full

namespace PurrNet.Cheetah.Unity
{
    public static unsafe partial class PurrIdentities
    {
        static void Inspect(PurrEntity view)
        {
            var runner = host.Runner;
            if (runner == null || view == null || view.runner != runner || view.Row < 0) return;
            if (!(view.Identities is SimulatedIdentity[] beside)) return;
            foreach (var one in beside)
            {
                if (one == null || !IdentityWeave.Classes.TryGetValue(one.GetType(), out var c)) continue;
                Inspect(runner, view, one, c);
                foreach (var above in c.Above) Inspect(runner, view, one, above);
            }
        }

        static void Inspect(PurrRunner runner, PurrEntity view, SimulatedIdentity one, IdentityClass c)
        {
            if (c.Schema < 0) return;
            // Asking has the match's packet carry the class from here on, as any read of it does
            var at = runner.RowOf(c.Schema, view.Row);
            if (at < 0) return; // Its entity hasn't the component
            var count = runner.packet.Rows((uint)c.Schema, out var stride, out _, out var values);
            if (at >= count || stride != (uint)c.Size) return;
            var row = values + (long)at * stride;
            var around = PurrAround.Open();
            try { c.Inspect(host, one, (IntPtr)row, LocalRow(runner, view, one, c)); }
            finally { around?.Close(); }
            foreach (var field in Unfilled(c)) Inspect(runner, one, c, field, row);
        }

        // Its local fields in the packet: none while what plain C# wrote of them waits to be sent
        static IntPtr LocalRow(PurrRunner runner, PurrEntity view, SimulatedIdentity one, IdentityClass c)
        {
            if (c.Local < 0 || one.wrote != 0) return IntPtr.Zero;
            var count = runner.packet.Rows((uint)c.Local, out var stride, out var entities, out var values, true);
            if (stride != (uint)c.LocalSize) return IntPtr.Zero;
            for (var r = 0; r < count; r++)
            {
                if (entities[r] == (uint)view.Row) return (IntPtr)(values + (long)r * stride);
            }
            return IntPtr.Zero;
        }

        // ---- What an Inspector changed (Editor/PurrInspectedEdits.cs) ----

        static (Type, int, int)[] InspectedClasses(global::UnityEngine.Component one)
        {
            if (!(one is SimulatedIdentity) || !IdentityWeave.Classes.TryGetValue(one.GetType(), out var c)) return null;
            var all = new List<(Type, int, int)> { (c.Type, c.Schema, c.Local) };
            foreach (var above in c.Above) all.Add((above.Type, above.Schema, above.Local));
            return all.ToArray();
        }

        static object InspectedAs(Type type, object value)
        {
            switch (value)
            {
                case PlayerID player: return host.Place(player);
                case Entity entity: return new PurrEntityId { birth = entity.birth, lineage = entity.lineage };
                case global::UnityEngine.ScriptableObject asset:
                    var row = type.IsInstanceOfType(asset) && host.Assets(type) is { } assets ? Array.IndexOf(assets, asset) : -1;
                    return row >= 0 ? (object)row : null;
                default: return value;
            }
        }

        // ---- What the fill doesn't store ----

        // The fields of each class that Unity saves and the fill doesn't store, asked once a class
        static readonly Dictionary<Type, FieldInfo[]> unfilled = new Dictionary<Type, FieldInfo[]>();

        static FieldInfo[] Unfilled(IdentityClass c)
        {
            if (unfilled.TryGetValue(c.Type, out var known)) return known;
            var found = new List<FieldInfo>();
            foreach (var field in Saved(c.Type))
            {
                // A [Local] field the fill leaves out is plain C#'s own (or one it can't be shown): the object has it
                if (field.IsDefined(typeof(LocalAttribute), false)) continue;
                if (field.IsDefined(typeof(IdentityThroughAttribute), false) || !c.Shows(Named(field))) found.Add(field);
            }
            return unfilled[c.Type] = found.ToArray();
        }

        static IEnumerable<FieldInfo> Saved(Type type)
        {
            foreach (var field in type.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
            {
#pragma warning disable SYSLIB0050 // [NonSerialized] is asked for, and nothing is serialized
                if (field.IsNotSerialized || field.IsInitOnly) continue;
#pragma warning restore SYSLIB0050
                if (field.IsPublic || field.IsDefined(typeof(global::UnityEngine.SerializeField), false)) yield return field;
            }
        }

        // A field's name in its component: an auto-property's is the property's
        static string Named(FieldInfo field)
        {
            const string backing = ">k__BackingField";
            var name = field.Name;
            return name.StartsWith("<", StringComparison.Ordinal) && name.EndsWith(backing, StringComparison.Ordinal) ? name.Substring(1, name.Length - 1 - backing.Length) : name;
        }

        static void Inspect(PurrRunner runner, SimulatedIdentity one, IdentityClass c, FieldInfo field, byte* row)
        {
            var had = field.GetValue(one);
            if (field.IsDefined(typeof(IdentityThroughAttribute), false))
            {
                // Unity's saved field of one typed by an interface, which the fill stored: the same objects
                var through = c.Type.GetField(Named(field), BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly)?.GetValue(one);
                if (field.FieldType == typeof(SimulatedIdentity)) field.SetValue(one, through as SimulatedIdentity);
                else if (had is List<SimulatedIdentity> saved && through is IEnumerable all)
                {
                    saved.Clear();
                    foreach (var each in all) saved.Add(each as SimulatedIdentity);
                }
                return;
            }
            var f = runner.schema.Type(c.Schema)?.Field(Named(field));
            met.Clear();
            under = 0;
            if (f == null || f.offset + f.size > c.Size || !Read(runner, field.FieldType, runner.schema.Shape(f.shape), row + f.offset, had, out var value)) return;
            if (!ReferenceEquals(value, had)) field.SetValue(one, value);
        }

        // The lists, maps and objects the field being read had so far: one that is there again is empty, or null. So is what is
        // under more objects than Unity saves of one
        static readonly HashSet<uint> met = new HashSet<uint>();
        static int under;
        const int SavedDeep = 10;

        static bool Met(uint handle) => under >= SavedDeep || (handle != 0 && !met.Add(handle & ~PurrPacket.Again));

        // The value at `at`, which the schema says is `f`, one of its shapes, as C#'s `type`. `had` is what the field
        // holds: a list, an array of the same length and a row of the game's own class are filled where they are. False
        // where C# can't hold what is there.
        static bool Read(PurrRunner runner, Type type, PurrSchemaShape f, byte* at, object had, out object value)
        {
            value = null;
            if (f == null) return false;
            if (PurrCodecs.IsOne(f)) return ReadOne(runner, type, f, at, had, out value);
            if (type.IsArray || (type.IsGenericType && type.GetGenericTypeDefinition() == typeof(List<>))) return ReadList(runner, type, f, at, had as IList, out value);
            if (type == typeof(string))
            {
                value = f.kind == "text" ? host.Text(*(int*)at, had as string) : null;
                return value != null;
            }
            if (f.kind == "entity") return ReadEntity(runner, type, *(Entity*)at, out value);
            if (typeof(global::UnityEngine.Object).IsAssignableFrom(type)) return ReadAsset(runner, type, f, at, out value);
            if (type == typeof(PlayerID))
            {
                if (f.kind != "player") return false;
                value = host.Player(*(uint*)at);
                return true;
            }
            if (type == typeof(bool))
            {
                value = *at != 0;
                return f.size == 1;
            }
            if (type.IsEnum || type.IsPrimitive) return ReadNumber(type, f, at, out value);
            if (f.kind == "struct") return ReadRow(runner, type, f, at, had, out value);
            return ReadPlain(type, f.size, at, out value);
        }

        static bool ReadNumber(Type type, PurrSchemaShape f, byte* at, out object value)
        {
            value = null;
            if (f.kind == "float" || f.kind == "double")
            {
                if (type != typeof(float) && type != typeof(double)) return false;
                var number = f.size == 4 ? *(float*)at : *(double*)at;
                value = type == typeof(float) ? (float)number : (object)number;
                return f.size == 4 || f.size == 8;
            }
            if (type == typeof(float) || type == typeof(double) || (f.size != 1 && f.size != 2 && f.size != 4 && f.size != 8)) return false;
            var whole = IdentityWeave.Integer((IntPtr)at, (int)(f.size << 24));
            if (type.IsEnum)
            {
                value = Enum.ToObject(type, whole);
                return true;
            }
            // As many of its bytes as the C# type has, its sign as C# reads it
            if (type == typeof(int)) value = unchecked((int)whole);
            else if (type == typeof(uint)) value = unchecked((uint)whole);
            else if (type == typeof(long)) value = whole;
            else if (type == typeof(ulong)) value = unchecked((ulong)whole);
            else if (type == typeof(short)) value = unchecked((short)whole);
            else if (type == typeof(ushort)) value = unchecked((ushort)whole);
            else if (type == typeof(byte)) value = unchecked((byte)whole);
            else if (type == typeof(sbyte)) value = unchecked((sbyte)whole);
            else if (type == typeof(char)) value = unchecked((char)whole);
            return value != null;
        }

        // A struct of plain numbers, laid out in the match as C# has it
        static bool ReadPlain(Type type, uint size, byte* at, out object value)
        {
            value = null;
            if (!type.IsValueType || !UnsafeUtility.IsBlittable(type) || UnsafeUtility.SizeOf(type) != size) return false;
            value = Marshal.PtrToStructure((IntPtr)at, type);
            return true;
        }

        // Another entity: the object that shows it, as the field's own type has it. None is null.
        static bool ReadEntity(PurrRunner runner, Type type, Entity entity, out object value)
        {
            value = null;
            if (type == typeof(Entity))
            {
                value = entity;
                return true;
            }
            var any = (entity.birth | entity.lineage) != 0;
            var view = any ? runner.ShownAs(entity.birth, entity.lineage) : null;
            if (type == typeof(global::UnityEngine.GameObject)) value = view != null ? view.gameObject : null;
            else if (typeof(global::UnityEngine.Component).IsAssignableFrom(type))
            {
                var found = view != null ? view.GetComponent(type) : null;
                if (found is SimulatedIdentity { lost: true }) found = null; // Its entity hasn't the component now
                value = found != null ? found : null; // Unity's own null is none
            }
            else return false;
            return true;
        }

        // A prefab, or an asset that is a row of the game's data
        static bool ReadAsset(PurrRunner runner, Type type, PurrSchemaShape f, byte* at, out object value)
        {
            value = null;
            if ((f.kind != "enum" && f.kind != "prefab") || (f.size != 1 && f.size != 2 && f.size != 4)) return false;
            var number = IdentityWeave.Integer((IntPtr)at, (int)(f.size << 24));
            if (typeof(global::UnityEngine.ScriptableObject).IsAssignableFrom(type))
            {
                var assets = host.Assets(type);
                if (assets == null || (ulong)number >= (ulong)assets.Length) return number == 0;
                value = assets[number];
                return true;
            }
            if (f.kind != "prefab") return false;
            if (number == 0) return true;
            var prefab = runner.PrefabNamed(NameOf(runner.schema, f.@ref, number));
            if (prefab == null) return false;
            if (type == typeof(global::UnityEngine.GameObject)) value = prefab;
            else if (typeof(global::UnityEngine.Component).IsAssignableFrom(type) && prefab.TryGetComponent(type, out var part)) value = part;
            return value != null;
        }

        static string NameOf(PurrSchema schema, int of, long number)
        {
            if ((uint)of >= (uint)schema.enums.Length) return null;
            var e = schema.enums[of];
            var i = Array.IndexOf(e.values, (int)number);
            return i >= 0 && i < e.members.Length ? e.members[i] : null;
        }

        // An object of a class with its own kind in it, or null
        static bool ReadOne(PurrRunner runner, Type type, PurrSchemaShape f, byte* at, object had, out object value)
        {
            value = null;
            var one = runner.schema.Shape(f.item);
            if (type.IsValueType || one == null || one.kind != "struct") return false;
            var handle = *(uint*)at;
            var from = Met(handle) ? null : runner.packet.List(handle, one.size, out _);
            return from == null || ReadRow(runner, type, one, from, had, out value);
        }

        // A struct or a [Serializable] class of the game's own: read whole, or not at all
        static bool ReadRow(PurrRunner runner, Type type, PurrSchemaShape f, byte* at, object had, out object value)
        {
            value = null;
            var laid = runner.schema.Type(f.@ref);
            if (laid == null || laid.size != f.size) return false;
            if (!type.IsValueType)
            {
                type = PurrObjects.Class(type, runner.schema, laid, at);
                if (type == null) return true;
                if (had != null && had.GetType() != type) had = null;
            }
            if (type.IsAbstract) return false;
            if (!type.IsValueType && type.GetConstructor(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic, null, Type.EmptyTypes, null) == null) return false;
            var row = had ?? Activator.CreateInstance(type, true);
            var read = new List<(FieldInfo, object)>();
            under++;
            for (var of = type; of != null && of != typeof(object); of = of.BaseType)
            {
                foreach (var field in Saved(of))
                {
                    var inner = laid.Field(Named(field));
                    if (inner == null || inner.offset + inner.size > laid.size) return false;
                    if (!Read(runner, field.FieldType, runner.schema.Shape(inner.shape), at + inner.offset, field.GetValue(row), out var one)) return false;
                    read.Add((field, one));
                }
            }
            under--;
            foreach (var (field, one) in read) field.SetValue(row, one);
            value = row;
            return read.Count > 0;
        }

        static bool ReadList(PurrRunner runner, Type type, PurrSchemaShape f, byte* at, IList had, out object value)
        {
            value = null;
            if (type.IsArray && type.GetArrayRank() != 1) return false;
            var of = type.IsArray ? type.GetElementType() : type.GetGenericArguments()[0];
            var element = runner.schema.Shape(f.item);
            if (element == null || element.size == 0 || (f.kind != "list" && f.kind != "array")) return false;
            // A length said, [Length(4)] int[]: its elements are where the field is
            var count = (int)f.count;
            var from = f.kind == "array" ? at : Met(*(uint*)at) ? null : runner.packet.List(*(uint*)at, element.size, out count);
            if (from == null) count = 0;

            // Numbers laid out as C# has them, taken whole: an array of thousands costs one compare a look
            if (type.IsArray && of != typeof(bool) && of != typeof(char) && element.kind != "struct" && UnsafeUtility.IsBlittable(of) && UnsafeUtility.SizeOf(of) == element.size)
            {
                var array = had is Array own && own.Length == count ? own : Array.CreateInstance(of, count);
                if (count > 0)
                {
                    var pin = GCHandle.Alloc(array, GCHandleType.Pinned);
                    var to = (byte*)pin.AddrOfPinnedObject();
                    var bytes = (long)count * element.size;
                    if (UnsafeUtility.MemCmp(to, from, bytes) != 0) UnsafeUtility.MemCpy(to, from, bytes);
                    pin.Free();
                }
                value = array;
                return true;
            }

            var items = new object[count];
            for (var i = 0; i < count; i++)
            {
                if (!Read(runner, of, element, from + (long)i * element.size, had != null && i < had.Count ? had[i] : null, out items[i])) return false;
            }
            if (type.IsArray)
            {
                var array = had is Array own && own.Length == count ? own : Array.CreateInstance(of, count);
                for (var i = 0; i < count; i++) array.SetValue(items[i], i);
                value = array;
                return true;
            }
            var list = had ?? (IList)Activator.CreateInstance(type);
            list.Clear();
            foreach (var item in items) list.Add(item);
            value = list;
            return true;
        }
    }
}
#endif
