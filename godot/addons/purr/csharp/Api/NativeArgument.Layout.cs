using System;
using System.ComponentModel;
using System.Reflection;
using System.Runtime.InteropServices;

namespace PurrNet.Cheetah
{
    // The slot shared by generated C# calls. Copied to the Godot addon by Analyzer/build.mjs.
    [EditorBrowsable(EditorBrowsableState.Never)]
    [StructLayout(LayoutKind.Sequential, Size = 24)]
    public partial struct NativeArgument
    {
        public ulong address;
        public int count;
        public uint stride, shape;

        static class Layout<T> where T : unmanaged
        {
            public static readonly uint Shape = Describe(typeof(T));
        }

        static uint Describe(Type t)
        {
            if (t.IsEnum) return Describe(Enum.GetUnderlyingType(t));
            if (t == typeof(bool)) return 1;
            if (t == typeof(byte)) return 2;
            if (t == typeof(int)) return 3;
            if (t == typeof(long)) return 4;
            if (t == typeof(float)) return 5;
            if (t == typeof(double)) return 6;
            if (t == typeof(ushort)) return 7;
            if (!t.IsLayoutSequential || t.IsPrimitive || !t.IsValueType)
                throw new ArgumentException($"[Native] needs a sequential plain struct, got {t}.");
            uint h = 2166136261;
            foreach (var f in t.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic))
            {
#if UNITY_5_3_OR_NEWER
                int offset = global::Unity.Collections.LowLevel.Unsafe.UnsafeUtility.GetFieldOffset(f);
#else
                int offset = (int)Marshal.OffsetOf(t, f.Name);
#endif
                h = unchecked(((h ^ (uint)offset) * 16777619 ^ Describe(f.FieldType)) * 16777619);
            }
            return h;
        }

        public static NativeArgument Value<T>(IntPtr pointer, int length, uint size) where T : unmanaged =>
            new NativeArgument { address = unchecked((ulong)pointer.ToInt64()), count = length, stride = size, shape = Layout<T>.Shape };

    }
}
