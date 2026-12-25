// A field that is a list of numbers, vectors, colors or enums, written from the match's bytes. Any change of a component
// brings its lists, which are seldom what changed, so one the node holds already is left alone.
using System;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using Godot;

namespace PurrNet.Cheetah
{
    internal static partial class PurrGodotBridge
    {
        delegate void ListSetter(Node node, ReadOnlySpan<byte> values, Presentation presentation);

        // `kind` is the elements' (godot/extension/purr_godot.c, `plain`)
        static void SetList(NodeDispatchInfo info, Node node, string name, int kind, ReadOnlySpan<byte> values, Presentation presentation)
        {
            if (!info.ListSetters.TryGetValue((name, kind), out var setter))
                info.ListSetters[(name, kind)] = setter = BindList(info, name, kind);
            setter(node, values, presentation);
        }

        static ListSetter BindList(NodeDispatchInfo info, string name, int kind)
        {
            if (info.Fields.TryGetValue(name, out var field) && !field.IsInitOnly)
            {
                var type = field.FieldType;
                var element = type.IsArray ? type.GetElementType()
                    : type.IsGenericType && type.GetGenericTypeDefinition() == typeof(List<>) ? type.GetGenericArguments()[0] : null;
                var setter = kind switch
                {
                    0 => PlainSetter<float>(field, element),
                    1 => PlainSetter<double>(field, element),
                    2 => PlainSetter<int>(field, element),
                    3 => PlainSetter<long>(field, element),
                    4 => PlainSetter<byte>(field, element),
                    5 => PlainSetter<bool>(field, element),
                    6 => PlainSetter<Vector2>(field, element, 8),
                    7 => PlainSetter<Vector3>(field, element, 12),
                    8 => PlainSetter<Vector4>(field, element, 16),
                    9 => PlainSetter<Color>(field, element),
                    _ => null,
                } ?? EnumSetter(field, element, kind);
                if (setter != null) return setter;
            }
            // A property, whose own code is run each time, or a field of another type
            return (node, values, presentation) =>
            {
                using var value = PackedList(kind, values);
                SetField(info, node, name, value, presentation);
            };
        }

        // Null for a field of other elements, or whose elements take other bytes than the match's (Godot built with doubles)
        static ListSetter PlainSetter<T>(FieldInfo field, Type element, int size = 0) where T : unmanaged
        {
            if (element != typeof(T) || (size != 0 && MemoryMarshal.AsBytes(new T[1].AsSpan()).Length != size)) return null;
            if (field.FieldType.IsArray)
                return (node, values, presentation) =>
                {
                    if (field.GetValue(node) is T[] held && MemoryMarshal.AsBytes(held.AsSpan()).SequenceEqual(values)) return;
                    field.SetValue(node, MemoryMarshal.Cast<byte, T>(values).ToArray());
                };
            return (node, values, presentation) =>
            {
#if NET8_0_OR_GREATER
                if (field.GetValue(node) is List<T> held && MemoryMarshal.AsBytes(CollectionsMarshal.AsSpan(held)).SequenceEqual(values)) return;
                var said = MemoryMarshal.Cast<byte, T>(values);
                var made = new List<T>(said.Length);
                CollectionsMarshal.SetCount(made, said.Length);
                said.CopyTo(CollectionsMarshal.AsSpan(made));
                field.SetValue(node, made);
#else
                if (field.GetValue(node) is List<T> held && MemoryMarshal.AsBytes(held.ToArray().AsSpan()).SequenceEqual(values)) return;
                field.SetValue(node, new List<T>(MemoryMarshal.Cast<byte, T>(values).ToArray()));
#endif
            };
        }

        static ListSetter EnumSetter(FieldInfo field, Type element, int kind)
        {
            if (element == null || !element.IsEnum || !RuntimeFeature.IsDynamicCodeSupported) return null;
            if (Enum.GetUnderlyingType(element) != (kind == 2 ? typeof(int) : kind == 4 ? typeof(byte) : null)) return null;
            var made = typeof(PurrGodotBridge).GetMethod(nameof(PlainSetter), BindingFlags.Static | BindingFlags.NonPublic);
            return (ListSetter)made.MakeGenericMethod(element).Invoke(null, new object[] { field, element, 0 });
        }

        // The list as the extension gives a worker's
        static Variant PackedList(int kind, ReadOnlySpan<byte> values)
        {
            switch (kind)
            {
                case 0: return MemoryMarshal.Cast<byte, float>(values).ToArray();
                case 1: return MemoryMarshal.Cast<byte, double>(values).ToArray();
                case 2: return MemoryMarshal.Cast<byte, int>(values).ToArray();
                case 3: return MemoryMarshal.Cast<byte, long>(values).ToArray();
                case 6:
                {
                    var from = MemoryMarshal.Cast<byte, float>(values);
                    var made = new Vector2[from.Length / 2];
                    for (int i = 0; i < made.Length; i++) made[i] = new Vector2(from[2 * i], from[2 * i + 1]);
                    return made;
                }
                case 7:
                {
                    var from = MemoryMarshal.Cast<byte, float>(values);
                    var made = new Vector3[from.Length / 3];
                    for (int i = 0; i < made.Length; i++) made[i] = new Vector3(from[3 * i], from[3 * i + 1], from[3 * i + 2]);
                    return made;
                }
                case 8:
                {
                    var from = MemoryMarshal.Cast<byte, float>(values);
                    var made = new Vector4[from.Length / 4];
                    for (int i = 0; i < made.Length; i++) made[i] = new Vector4(from[4 * i], from[4 * i + 1], from[4 * i + 2], from[4 * i + 3]);
                    return made;
                }
                case 9: return MemoryMarshal.Cast<byte, Color>(values).ToArray();
                default: return values.ToArray();
            }
        }
    }
}
