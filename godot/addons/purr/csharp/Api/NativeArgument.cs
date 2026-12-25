#if NET8_0_OR_GREATER
using System;
using System.Buffers;
using System.IO;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;

namespace PurrNet.Cheetah
{
    public partial struct NativeArgument
    {
        // Only the generated interceptor calls these, with its own stack locals and pinned arrays.
        public static unsafe NativeArgument Scalar<T>(ref T value) where T : unmanaged =>
            Value<T>((IntPtr)Unsafe.AsPointer(ref value), -1, (uint)sizeof(T));

        public static unsafe NativeArgument Buffer<T>(MemoryHandle pin, int length) where T : unmanaged =>
            Value<T>((IntPtr)pin.Pointer, length, (uint)sizeof(T));

        static IntPtr entry;
        static readonly object gate = new object();

        static IntPtr Resolve()
        {
            lock (gate)
            {
                if (entry != IntPtr.Zero) return entry;
                try
                {
                    var found = Load();
                    Volatile.Write(ref entry, found);
                    return found;
                }
                catch (Exception e) when (e is EntryPointNotFoundException || e is DllNotFoundException || e is BadImageFormatException)
                {
                    throw new InvalidOperationException("The Cheetah library or its [Native] entry point is missing. Rebuild the game for this platform.", e);
                }
            }
        }

        static IntPtr Load()
        {
            if (OperatingSystem.IsIOS()) return NativeLibrary.GetExport(NativeLibrary.GetMainProgramHandle(), "purr_native_call");
            string suffix = OperatingSystem.IsWindows() ? ".dll" : OperatingSystem.IsMacOS() ? ".dylib" : ".so";
            string beside = Path.GetDirectoryName(global::Godot.OS.GetExecutablePath())!;
            if (OperatingSystem.IsMacOS()) beside = Path.Combine(beside, "..", "Frameworks");
            string path = OperatingSystem.IsAndroid() ? "libpurr_game.so" : Path.Combine(beside, "purr", "game" + suffix);
            if (global::Godot.OS.HasFeature("editor"))
            {
                string folder = global::Godot.ProjectSettings.GlobalizePath("res://.godot/purr");
                int newest = -1;
                if (Directory.Exists(folder))
                    foreach (var file in Directory.EnumerateFiles(folder, "game-*" + suffix))
                        if (int.TryParse(Path.GetFileNameWithoutExtension(file).Substring(5), out int n) && n > newest)
                        {
                            path = file;
                            newest = n;
                        }
                if (newest < 0) throw new InvalidOperationException("Build the Cheetah project before calling a [Native] method.");
            }
            return NativeLibrary.GetExport(NativeLibrary.Load(path), "purr_native_call");
        }

        public static unsafe void Call(uint id, Span<NativeArgument> args, string name)
        {
            IntPtr target = Volatile.Read(ref entry);
            if (target == IntPtr.Zero) target = Resolve();
            int status;
            fixed (NativeArgument* slots = args)
                status = ((delegate* unmanaged[Cdecl]<uint, NativeArgument*, int, int>)target)(id, slots, args.Length);
            if (status != 1) throw new InvalidOperationException($"[Native] {name} is missing or its layout changed. Rebuild Cheetah and restart the game.");
        }
    }
}
#endif
