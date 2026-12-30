using Unity.Collections.LowLevel.Unsafe;

namespace PurrNet.Cheetah.Unity
{
    // A struct's field by its place in it (UnsafeUtility.GetFieldOffset), for the API's assembly, which has no unsafe code
    // of its own (PurrNet.Cheetah.Packets.Fields.cs). `of` is on the stack, so nothing moves it
    internal static unsafe class PurrFieldAt
    {
        internal static ref F Of<S, F>(ref S of, int offset) where S : struct
        {
            ref var at = ref UnsafeUtility.AsRef<byte>((byte*)UnsafeUtility.AddressOf(ref of) + offset);
            return ref UnsafeUtility.As<byte, F>(ref at);
        }
    }
}
