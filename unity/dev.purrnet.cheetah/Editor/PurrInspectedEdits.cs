// A value changed in Unity's own Inspector in Play, of an object the match shows: written into the match
// (PurrRunner.SetMatchField and SetLocalField). What was changed alone is written, over the value the
// match has now: one axis of a position leaves the others as they are. A field the match hasn't (plain C#'s own) is the
// object's, as ever. Where this machine can't change the match, PurrInspected has the component greyed instead.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.InteropServices;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using Object = UnityEngine.Object;
using UnsafeUtility = Unity.Collections.LowLevel.Unsafe.UnsafeUtility;

namespace PurrNet.Cheetah.Editor
{
    [InitializeOnLoad]
    static unsafe class PurrInspectedEdits
    {
        const BindingFlags Own = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly;

        // What was written since the frame in hand. The match can't be read again before its next frame, and a change of
        // several fields, or a drag, writes more than once in one: those go on from what is here.
        static readonly Dictionary<(Component, int, uint), PurrValue> written = new Dictionary<(Component, int, uint), PurrValue>();
        static int writtenAt = -1;

        static PurrInspectedEdits()
        {
            if (!AssetDatabase.IsAssetImportWorkerProcess()) Undo.postprocessModifications += Modified;
        }

        // Those the match takes are no step of Unity's undo, which would set the object's field and not the match's
        static UndoPropertyModification[] Modified(UndoPropertyModification[] modifications)
        {
            if (!EditorApplication.isPlaying || PurrRunner.InspectedClasses == null) return modifications;
            List<UndoPropertyModification> kept = null;
            Dictionary<(Component, string), List<string>> changed = null;
            List<(Component, PurrEntity, UndoPropertyModification)> bodies = null;
            void Took(int i)
            {
                if (kept != null) return;
                kept = new List<UndoPropertyModification>();
                for (var k = 0; k < i; k++) kept.Add(modifications[k]);
            }
            for (var i = 0; i < modifications.Length; i++)
            {
                var now = modifications[i].currentValue;
                if (now?.target is Component body && body != null && PurrInspectedBodies.Takes(body, now.propertyPath)
                    && body.TryGetComponent<PurrEntity>(out var of) && of.showing && of.runner == PurrRunner.current)
                {
                    Took(i);
                    (bodies ??= new List<(Component, PurrEntity, UndoPropertyModification)>()).Add((body, of, modifications[i]));
                }
                else if (now?.target is Component one && one != null && Find(one, Top(now.propertyPath, out var rest), out _, out _, out _, out _))
                {
                    Took(i);
                    changed ??= new Dictionary<(Component, string), List<string>>();
                    var key = (one, Top(now.propertyPath, out _));
                    if (!changed.TryGetValue(key, out var paths)) changed[key] = paths = new List<string>();
                    paths.Add(rest);
                }
                else kept?.Add(modifications[i]);
            }
            if (kept == null) return modifications;
            foreach (var (body, of, modification) in bodies ?? new List<(Component, PurrEntity, UndoPropertyModification)>()) PurrInspectedBodies.Write(body, of, modification);
            foreach (var pair in changed ?? new Dictionary<(Component, string), List<string>>())
            {
                var (one, field) = pair.Key;
                if (!Write(one, field, pair.Value, out var why))
                {
                    Debug.LogWarning($"purr: {one.GetType().Name}.{Named(field)} of {one.name} wasn't changed in the match: {why}", one);
                }
            }
            PurrInspected.Edited();
            return kept.ToArray();
        }

        // The match's field behind the field `name` (as Unity saves it) of a component on an object the match shows
        static bool Find(Component one, string name, out PurrEntity view, out FieldInfo field, out int type, out bool local)
        {
            field = null;
            type = -1;
            local = false;
            if (!one.TryGetComponent(out view) || !view.showing || view.runner != PurrRunner.current) return false;
            var classes = PurrRunner.InspectedClasses(one);
            if (classes == null) return false;
            foreach (var c in classes)
            {
                field = c.type.GetField(name, Own);
                if (field == null) continue;
                local = IsLocal(field);
                type = local ? c.local : c.schema;
                return type >= 0 && view.runner.schema.types[type].Field(Named(name)) != null;
            }
            return false;
        }

        static bool IsLocal(FieldInfo field)
        {
            foreach (var attribute in field.CustomAttributes)
            {
                // By name: this assembly is built without the game's API
                if (attribute.AttributeType.FullName == "PurrNet.Cheetah.LocalAttribute") return true;
            }
            return false;
        }

        static bool Write(Component one, string name, List<string> paths, out string why)
        {
            why = "the match no longer has it";
            if (!Find(one, name, out var view, out var field, out var type, out var local)) return false;
            return Write(one, view, type, view.runner.schema.types[type].Field(Named(name)), local || view.local, value =>
            {
                var put = new Putting { now = PurrInspection.Now() };
                foreach (var path in paths)
                {
                    if (!put.Put(value, field.FieldType, field.GetValue(one), path)) return put.why ?? "the Inspector can't write this kind of field. Set it from a [Simulate] method";
                }
                return null;
            }, out why);
        }

        // Changes the field `f` of the match's `type` (a component's, or its local part's) of the entity `view` shows:
        // `change` puts it in the value the match has now, or says why it can't. `mine`, this machine's own alone. `of`: the
        // entity of the match's that has it, where that isn't the one the object shows
        internal static bool Write(Component one, PurrEntity view, int type, PurrSchemaField f, bool mine, Func<PurrValue, string> change, out string why, PurrEntityId of = default)
        {
            why = "the match hasn't finished its frame. Change it again";
            var now = PurrInspection.Now();
            if (now == null) return false;
            if (!mine && !PurrInspection.MatchEditable(now.runner, out why)) return false;
            if (of.IsNull) of = view.entity.id;
            var place = view.local ? now.PlaceOfLocal(view.entity.localId) : now.PlaceOf(of);
            if (place < 0) return false;
            if (writtenAt != Time.frameCount) written.Clear();
            var key = (one, type, f.offset);
            if (!written.TryGetValue(key, out var value))
            {
                foreach (var part in now.entities[place])
                {
                    if (part.type == type) value = now.Read(part, false, f);
                    else if (part.local == type) value = now.Read(part, true, f);
                }
            }
            if (value == null)
            {
                why = "the build left it out because nothing sets or uses it. Set it outside Play";
                return false;
            }
            if (value.HasAgain())
            {
                why = "something in it holds itself, or goes too deep. Set it in a [Simulate] method";
                return false;
            }
            var had = value.Write();
            why = change(value);
            if (why != null)
            {
                written.Remove(key); // Some of it may be in the value
                return false;
            }
            var bytes = value.Write();
            if (bytes.AsSpan().SequenceEqual(had)) return true;
            var done = mine ? now.runner.SetLocalField(type, f.offset, view.local ? view.entity.localId.birth : view.entity.id.birth, view.local ? view.entity.localId.lineage : view.entity.id.lineage, bytes)
                            : now.runner.SetMatchField(type, f.offset, of, bytes);
            why = done ? null : WithNoPlace(now, value) ?? now.runner.Refused();
            if (done)
            {
                written[key] = value;
                writtenAt = Time.frameCount;
            }
            else written.Remove(key);
            return done;
        }

        // Why the match refused a reference: the build keeps the Transform of the objects the scene and the prefabs name
        // in a field it reads the place of, and the one named here it made without. Null for another reason
        static string WithNoPlace(PurrInspection now, PurrValue value)
        {
            foreach (var item in value.items ?? new List<PurrValue>())
            {
                if (WithNoPlace(now, item) is string said) return said;
            }
            if (value.type.kind != PurrValueType.Kind.Entity || value.type.name != "Entity") return null;
            return WithNoPlace(now, new PurrEntityId { birth = BitConverter.ToUInt64(value.bytes, 0), lineage = BitConverter.ToUInt64(value.bytes, 8) });
        }

        internal static string WithNoPlace(PurrInspection now, PurrEntityId id)
        {
            var place = now.PlaceOf(id);
            var transform = now.runner.schema.TypeIndex("Transform");
            if (place < 0 || now.entities[place].Exists(part => part.type == transform)) return null;
            var shown = now.runner.GameObjectOf(id);
            return $"{(shown != null ? shown.name : "that object")} has no position in this build, because no field named it when the game was built. " +
                   "Set the field outside Play, and the next build gives it one";
        }

        // A path's first name, and what is after it
        static string Top(string path, out string rest)
        {
            var dot = path.IndexOf('.');
            rest = dot < 0 ? "" : path.Substring(dot + 1);
            return dot < 0 ? path : path.Substring(0, dot);
        }

        // A field's name in the match: an auto-property's is the property's
        static string Named(string name)
        {
            const string backing = ">k__BackingField";
            return name.StartsWith("<", StringComparison.Ordinal) && name.EndsWith(backing, StringComparison.Ordinal) ? name.Substring(1, name.Length - 1 - backing.Length) : name;
        }

        sealed class Putting
        {
            public PurrInspection now;
            public string why; // What can't be written, where that can be said

            // What C# has at `path` under `from` (a `type`), into the same place of the match's value `v`
            public bool Put(PurrValue v, Type type, object from, string path)
            {
                if (path.Length == 0 || from == null) return Whole(v, type, from);
                if (v.type.one) return v.items.Count == 0 ? Whole(v, type, from) : Put(v.items[0], type, from, path);
                var name = Top(path, out var rest);
                if (from is IList list)
                {
                    const string data = "data[";
                    var entry = Top(rest, out var inner);
                    if (name != "Array" || !entry.StartsWith(data, StringComparison.Ordinal) || v.items == null || v.items.Count != list.Count) return Whole(v, type, from);
                    if (!int.TryParse(entry.Substring(data.Length, entry.Length - data.Length - 1), out var i) || i >= list.Count) return Whole(v, type, from);
                    return Put(v.items[i], Element(type), list[i], inner);
                }
                var field = Field(type.IsValueType ? type : from.GetType(), name);
                if (field == null) return Whole(v, type, from);
                if (v.type.kind == PurrValueType.Kind.Struct)
                {
                    return Child(v, name) is PurrValue child && Put(child, field.FieldType, field.GetValue(from), rest);
                }
                // One axis of a vector, one channel of a color
                if (!Plain(v, type) || !UnsafeUtility.IsBlittable(field.FieldType)) return Whole(v, type, from);
                Bytes(field.GetValue(from)).CopyTo(v.bytes, UnsafeUtility.GetFieldOffset(field));
                return true;
            }

            // (a class's own, or one of a class above it)
            static FieldInfo Field(Type type, string name)
            {
                for (; type != null; type = type.BaseType)
                {
                    if (type.GetField(name, Own) is FieldInfo field) return field;
                }
                return null;
            }

            int depth; // Objects with their own kind in them, one in another: C#'s can go round

            bool Whole(PurrValue v, Type type, object from)
            {
                var t = v.type;
                if (t.one)
                {
                    v.items.Clear();
                    if (from == null) return true;
                    if (depth >= 64)
                    {
                        why = "something in it holds itself, or goes too deep. Set it in a [Simulate] method";
                        return false;
                    }
                    v.items.Add(PurrValue.Zero(now.types, t.element));
                    depth++;
                    var put = Whole(v.items[0], type, from);
                    depth--;
                    return put;
                }
                if (type.IsArray || (type.IsGenericType && type.GetGenericTypeDefinition() == typeof(List<>))) return Items(v, Element(type), from as IList);
                if (t.kind == PurrValueType.Kind.Text)
                {
                    v.text = from as string ?? "";
                    return type == typeof(string);
                }
                if (typeof(Object).IsAssignableFrom(type))
                {
                    var named = from as Object;
                    if (t.kind == PurrValueType.Kind.Entity) return t.name == "Entity" && Reference(v, named);
                    return t.kind == PurrValueType.Kind.Enum && Asset(v, type, named);
                }
                if (from == null) return false;
                // The API's own types, which this assembly doesn't name: a player as its place, an Entity as its handle
                from = PurrRunner.InspectedAs(type, from);
                if (t.kind == PurrValueType.Kind.Entity) return from is PurrEntityId id && Handle(v, id);
                if (t.kind == PurrValueType.Kind.Struct) return Row(v, type, from);
                if (from is Enum || from.GetType().IsPrimitive) return t.dim == 1 && v.bytes != null && Number(v, from);
                if (!Plain(v, type)) return false;
                Bytes(from).CopyTo(v.bytes, 0);
                return true;
            }

            // Laid out in the match as C# has it
            static bool Plain(PurrValue v, Type type) => v.bytes != null && type.IsValueType && UnsafeUtility.IsBlittable(type) && UnsafeUtility.SizeOf(type) == v.bytes.Length;

            static byte[] Bytes(object from)
            {
                var bytes = new byte[UnsafeUtility.SizeOf(from.GetType())];
                var pin = GCHandle.Alloc(from, GCHandleType.Pinned);
                Marshal.Copy(pin.AddrOfPinnedObject(), bytes, 0, bytes.Length);
                pin.Free();
                return bytes;
            }

            static bool Number(PurrValue v, object from)
            {
                var b = v.bytes;
                switch (v.type.kind)
                {
                    case PurrValueType.Kind.Float:
                    case PurrValueType.Kind.Double:
                        if (!(from is float) && !(from is double)) return false;
                        var real = Convert.ToDouble(from);
                        (b.Length == 4 ? BitConverter.GetBytes((float)real) : BitConverter.GetBytes(real)).CopyTo(b, 0);
                        return true;
                    case PurrValueType.Kind.Bool:
                        if (!(from is bool on)) return false;
                        b[0] = (byte)(on ? 1 : 0);
                        return true;
                }
                if (from is float || from is double || from is bool) return false;
                if (from is Enum) from = Convert.ChangeType(from, Enum.GetUnderlyingType(from.GetType()));
                var whole = from is ulong large ? unchecked((long)large) : from is char letter ? letter : Convert.ToInt64(from);
                for (var i = 0; i < b.Length; i++) b[i] = i < 8 ? (byte)(whole >> (i * 8)) : (byte)0;
                return true;
            }

            bool Reference(PurrValue v, Object named)
            {
                if (named == null) return Handle(v, default);
                var go = named is Component part ? part.gameObject : named as GameObject;
                var id = now.runner.EntityOf(go);
                if (!id.IsNull) return Handle(v, id);
                why = $"{named.name} isn't an object of the match. Drop a scene object that has a blue S in its Inspector";
                return false;
            }

            static bool Handle(PurrValue v, PurrEntityId id)
            {
                BitConverter.GetBytes(id.birth).CopyTo(v.bytes, 0);
                BitConverter.GetBytes(id.lineage).CopyTo(v.bytes, 8);
                return true;
            }

            // An asset the game was built with, as its number: a row of its data, or a prefab
            bool Asset(PurrValue v, Type type, Object asset)
            {
                if (asset == null) return Number(v, 0);
                if (typeof(ScriptableObject).IsAssignableFrom(type))
                {
                    if (PurrRunner.InspectedAs(type, asset) is int row) return Number(v, row);
                }
                else
                {
                    var go = asset is Component part ? part.gameObject : asset as GameObject;
                    var e = v.type.@enum;
                    for (var i = 0; i < e.members.Length && i < e.values.Length; i++)
                    {
                        if (go != null && now.runner.PrefabNamed(e.members[i]) == go) return Number(v, e.values[i]);
                    }
                }
                why = $"{asset.name} isn't a {type.Name} asset this game was built with. Set it outside Play and press Play again";
                return false;
            }

            bool Row(PurrValue v, Type type, object from)
            {
                var any = false;
                if (!type.IsValueType)
                {
                    // Which class it is, where the match keeps that: of a null the Inspector made an object of too
                    type = from.GetType();
                    foreach (var (field, value) in v.fields)
                    {
                        if (field.kinds < 0) continue;
                        var number = PurrObjects.Number(now.runner.schema.enums[field.kinds], type);
                        if (number == 0) return false;
                        BitConverter.GetBytes(number).CopyTo(value.bytes, 0);
                        any = true;
                    }
                }
                for (var of = type; of != null && of != typeof(object); of = of.BaseType)
                foreach (var field in of.GetFields(Own))
                {
#pragma warning disable SYSLIB0050 // [NonSerialized] is asked for, and nothing is serialized
                    if (field.IsNotSerialized || field.IsInitOnly || (!field.IsPublic && !field.IsDefined(typeof(SerializeField), false))) continue;
#pragma warning restore SYSLIB0050
                    if (!(Child(v, field.Name) is PurrValue child) || !Whole(child, field.FieldType, field.GetValue(from))) return false;
                    any = true;
                }
                return any;
            }

            static PurrValue Child(PurrValue v, string name)
            {
                foreach (var (field, value) in v.fields)
                {
                    if (field.name == Named(name)) return value;
                }
                return null;
            }

            bool Items(PurrValue v, Type element, IList from)
            {
                var count = from?.Count ?? 0;
                if (v.type.kind == PurrValueType.Kind.Array && count != v.type.count)
                {
                    why = $"it has {v.type.count} elements, always ([Length({v.type.count})])"; // A length said, [Length(4)] int[]
                    return false;
                }
                if (v.type.kind != PurrValueType.Kind.Array && v.type.kind != PurrValueType.Kind.List) return false;
                while (v.items.Count > count) v.items.RemoveAt(v.items.Count - 1);
                while (v.items.Count < count) v.items.Add(PurrValue.Zero(now.types, v.type.element));
                for (var i = 0; i < count; i++)
                {
                    if (!Whole(v.items[i], element, from[i])) return false;
                }
                return true;
            }

            static Type Element(Type type) => type.IsArray ? type.GetElementType() : type.GetGenericArguments()[0];
        }
    }
}
