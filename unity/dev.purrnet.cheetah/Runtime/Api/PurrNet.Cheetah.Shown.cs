// Shown lines: what Unity's side runs of a simulated class's lines that only reach Unity's objects, raise a C# event
// or call plain C#. The lowering takes such a line out of the simulation;
// the package's source generator writes it back as plain C#, in a part of the class that implements these
// interfaces. Unity's runner calls them, and nothing else does:
//
//  - a line shown once is a made event in the simulation (`PurrShown_<assembly>_<types>`, sent to the world, with the
//    entity as `self`, the line as `line` and the values it reads as `a0`, `a1`, ...). A machine that hears one hands
//    it to the object showing `self`: IShownOnce.PurrPlay, with the event's bytes read through ShownValues.
//  - a line kept true reads the class's own fields and nothing else. IShownKept.PurrShow runs the ones whose fields
//    changed, after the frame's fields are filled, and all of them the first time the object shows its entity.
//    IShownKept.PurrChanged finds the instances of a class that have something to run, in one call.
//  - a listener the Inspector wires to a UnityEvent of the class that the build compiled into the simulation is the
//    match's to call: IShownWired.PurrQuiet switches Unity's own call of it off as the object is first told its
//    entity, so a raise's shown line calls only what stays Unity's (ShownWired.Quiet).
//
// Public for the generated code and the runner alone: a game calls none of it.

using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
using Unity.Mathematics;

namespace PurrNet.Cheetah
{
    /// <summary>A simulated class with <c>View(() => ...)</c> calls. Implemented by generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public interface IShownOnce
    {
        /// <summary>Runs a view call with the event's values. False if this class doesn't have that line.</summary>
        bool PurrPlay(int line, ref ShownValues values);
    }

    /// <summary>
    /// A simulated class with lines that update when its fields change. Implemented by generated code only.
    /// </summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public interface IShownKept
    {
        /// <summary>Runs the lines whose fields changed, or all of them if <paramref name="first"/>.</summary>
        void PurrShow(bool first);

        /// <summary>
        /// The index of the next object with a changed field, or <paramref name="count"/> if there is none.
        /// </summary>
        int PurrChanged(SimulatedIdentity[] shown, IntPtr[] rows, int from, int count);
    }

    /// <summary>
    /// A simulated class whose UnityEvents call simulated methods. Implemented by generated code only.
    /// </summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public interface IShownWired
    {
        /// <summary>Turns off Unity's own calls to the listeners that the match calls.</summary>
        void PurrQuiet();
    }

    /// <summary>Turns off UnityEvent listeners that the match calls. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public static class ShownWired
    {
        /// <summary>
        /// Turns off <paramref name="e"/>'s Inspector calls to <paramref name="method"/> on objects of class <paramref
        /// name="target"/>.
        /// </summary>
        public static void Quiet(global::UnityEngine.Events.UnityEventBase e, Type target, string method)
        {
            if (ReferenceEquals(e, null))
                return;
            for (int i = 0, count = e.GetPersistentEventCount(); i < count; i++)
            {
                var o = e.GetPersistentTarget(i);
                if (ReferenceEquals(o, null) || o.GetType() != target || e.GetPersistentMethodName(i) != method)
                    continue;
                if (e.GetPersistentListenerState(i) != global::UnityEngine.Events.UnityEventCallState.Off)
                    e.SetPersistentListenerState(i, global::UnityEngine.Events.UnityEventCallState.Off);
            }
        }
    }

    /// <summary>The values a view call copied from simulated code. Read by generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public struct ShownValues
    {
        readonly IntPtr bytes;
        readonly int[] at;
        readonly Func<int, string> texts;
        readonly int[] shapes;

        public ShownValues(IntPtr bytes, int[] at) : this(bytes, at, null) { }

        /// <summary><paramref name="texts"/> reads a text by the place the event has for it in the frame's packet.</summary>
        public ShownValues(IntPtr bytes, int[] at, Func<int, string> texts) : this(bytes, at, texts, null) { }

        internal ShownValues(IntPtr bytes, int[] at, Func<int, string> texts, int[] shapes)
        {
            this.bytes = bytes;
            this.at = at;
            this.texts = texts;
            this.shapes = shapes;
        }

        [StructLayout(LayoutKind.Explicit)]
        struct Bits
        {
            [FieldOffset(0)] public int Whole;
            [FieldOffset(0)] public float Real;
        }

        static float Real(IntPtr bytes, int offset)
        {
            Bits bits = default;
            bits.Whole = Marshal.ReadInt32(bytes, offset);
            return bits.Real;
        }

        // Unity's vectors are filled field by field: the same in Unity as in the stand-ins the lowering's tests run
        // against (compiler/csharp/UnityStubs), whose constructors keep nothing.

        public bool Bool(int value) => Marshal.ReadByte(bytes, at[value]) != 0;
        public char Char(int value) => IdentityWeave.Character(bytes, at[value] | 4 << 24);
        public byte Byte(int value) => Marshal.ReadByte(bytes, at[value]);
        public sbyte SByte(int value) => unchecked((sbyte)Marshal.ReadByte(bytes, at[value]));
        public short Short(int value) => Marshal.ReadInt16(bytes, at[value]);
        public ushort UShort(int value) => unchecked((ushort)Marshal.ReadInt16(bytes, at[value]));
        public int Int(int value) => Marshal.ReadInt32(bytes, at[value]);
        public uint UInt(int value) => unchecked((uint)Marshal.ReadInt32(bytes, at[value]));
        public long Long(int value) => Marshal.ReadInt64(bytes, at[value]);
        public ulong ULong(int value) => unchecked((ulong)Marshal.ReadInt64(bytes, at[value]));
        public float Float(int value) => Real(bytes, at[value]);
        public double Double(int value) => BitConverter.Int64BitsToDouble(Marshal.ReadInt64(bytes, at[value]));

        /// <summary>Reads an enum value.</summary>
        public long Whole(int value) => IdentityWeave.Integer(bytes, at[value]);

        /// <summary>Reads text, as the line that sent it had it. Empty text for none.</summary>
        public string Text(int value) => texts == null ? string.Empty : texts(Marshal.ReadInt32(bytes, at[value])) ?? string.Empty;

        /// <summary>Reads a reference to a simulated object.</summary>
        public T Identity<T>(int value) where T : SimulatedIdentity
        {
            var e = Entity(value);
            if (e == default) return null;
            var beside = IdentityHost.Current?.Beside(e);
            if (beside == null) return null;
            for (var i = 0; i < beside.Length; i++)
                if (beside[i] is T found && !found.lost) return found;
            return null;
        }

        /// <summary>Reads a struct value.</summary>
        public T Value<T>(int value) where T : struct
        {
            var host = IdentityHost.Current;
            return host == null ? default : host.ReadValue<T>(bytes, at[value]);
        }

        /// <summary>Makes an object of a class of the game's from its values, or null for none.</summary>
        public T Held<T>(int value) where T : class
        {
            var host = IdentityHost.Current;
            return host == null || shapes == null ? null : host.ReadHeld<T>(bytes, at[value], shapes[value]);
        }

        /// <summary>Reads a ScriptableObject asset reference, or null for none.</summary>
        public T Row<T>(int value) where T : global::UnityEngine.ScriptableObject => IdentityWeave.Row<T>(bytes, at[value]);

        public global::UnityEngine.Vector2 Vector2(int value)
        {
            int offset = at[value];
            var made = default(global::UnityEngine.Vector2);
            made.x = Real(bytes, offset);
            made.y = Real(bytes, offset + 4);
            return made;
        }

        public global::UnityEngine.Vector3 Vector3(int value)
        {
            int offset = at[value];
            var made = default(global::UnityEngine.Vector3);
            made.x = Real(bytes, offset);
            made.y = Real(bytes, offset + 4);
            made.z = Real(bytes, offset + 8);
            return made;
        }

        public global::UnityEngine.Vector4 Vector4(int value)
        {
            int offset = at[value];
            var made = default(global::UnityEngine.Vector4);
            made.x = Real(bytes, offset);
            made.y = Real(bytes, offset + 4);
            made.z = Real(bytes, offset + 8);
            made.w = Real(bytes, offset + 12);
            return made;
        }

        public global::UnityEngine.Vector2Int Vector2Int(int value)
        {
            int offset = at[value];
            return new global::UnityEngine.Vector2Int(Marshal.ReadInt32(bytes, offset), Marshal.ReadInt32(bytes, offset + 4));
        }

        public global::UnityEngine.Vector3Int Vector3Int(int value)
        {
            int offset = at[value];
            return new global::UnityEngine.Vector3Int(Marshal.ReadInt32(bytes, offset), Marshal.ReadInt32(bytes, offset + 4), Marshal.ReadInt32(bytes, offset + 8));
        }

        public global::UnityEngine.Quaternion Quaternion(int value)
        {
            int offset = at[value];
            var made = default(global::UnityEngine.Quaternion);
            made.x = Real(bytes, offset);
            made.y = Real(bytes, offset + 4);
            made.z = Real(bytes, offset + 8);
            made.w = Real(bytes, offset + 12);
            return made;
        }

        public global::UnityEngine.Color Color(int value)
        {
            int offset = at[value];
            var made = default(global::UnityEngine.Color);
            made.r = Real(bytes, offset);
            made.g = Real(bytes, offset + 4);
            made.b = Real(bytes, offset + 8);
            made.a = Real(bytes, offset + 12);
            return made;
        }

        // Unity.Mathematics' own, for a game written with them
        public float2 Float2(int value)
        {
            int offset = at[value];
            return new float2(Real(bytes, offset), Real(bytes, offset + 4));
        }

        public float3 Float3(int value)
        {
            int offset = at[value];
            return new float3(Real(bytes, offset), Real(bytes, offset + 4), Real(bytes, offset + 8));
        }

        public float4 Float4(int value)
        {
            int offset = at[value];
            return new float4(Real(bytes, offset), Real(bytes, offset + 4), Real(bytes, offset + 8), Real(bytes, offset + 12));
        }

        public int2 Int2(int value)
        {
            int offset = at[value];
            return new int2(Marshal.ReadInt32(bytes, offset), Marshal.ReadInt32(bytes, offset + 4));
        }

        public int3 Int3(int value)
        {
            int offset = at[value];
            return new int3(Marshal.ReadInt32(bytes, offset), Marshal.ReadInt32(bytes, offset + 4), Marshal.ReadInt32(bytes, offset + 8));
        }

        public quaternion Rotation(int value)
        {
            int offset = at[value];
            return new quaternion(Real(bytes, offset), Real(bytes, offset + 4), Real(bytes, offset + 8), Real(bytes, offset + 12));
        }

        public Entity Entity(int value)
        {
            int offset = at[value];
            return new Entity((ulong)Marshal.ReadInt64(bytes, offset), (ulong)Marshal.ReadInt64(bytes, offset + 8));
        }

        /// <summary>Reads the component that shows a simulated object, such as its Tilemap, or null for none.</summary>
        public T Component<T>(int value) where T : global::UnityEngine.Component
        {
            var e = Entity(value);
            var view = e == default ? null : IdentityHost.Current?.ViewObject(e, out _);
            return !ReferenceEquals(view, null) && view.TryGetComponent<T>(out var found) ? found : null;
        }

        /// <summary>Reads a player, or <c>default</c> for none.</summary>
        public PlayerID Player(int value)
        {
            var host = IdentityHost.Current;
            return host == null ? default : host.Player((uint)Marshal.ReadInt32(bytes, at[value]));
        }
    }
}
