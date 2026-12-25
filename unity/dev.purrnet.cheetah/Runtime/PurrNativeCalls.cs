using System;
using System.IO;
using System.Runtime.InteropServices;
using Unity.Collections;
using Unity.Collections.LowLevel.Unsafe;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // Called by woven [Native] methods. Loading the game library needs neither an embed nor a match.
    public static unsafe class PurrNative
    {
        public static IntPtr Pointer<T>(NativeArray<T> array) where T : unmanaged
        {
            if (!array.IsCreated) throw new ObjectDisposedException(nameof(array), "[Native] requires a live NativeArray.");
            return (IntPtr)NativeArrayUnsafeUtility.GetUnsafePtr(array);
        }

#if UNITY_WEBGL && !UNITY_EDITOR
        [DllImport("__Internal")] static extern int PurrWebNative(uint id, IntPtr args, int count);
        public static int Invoke(uint id, IntPtr args, int count) => PurrWebNative(id, args, count);
#elif (UNITY_IOS || UNITY_TVOS || PURR_LINKED_GAME) && !UNITY_EDITOR
        [DllImport("__Internal")] static extern int purr_native_call(uint id, IntPtr args, int count);
        public static int Invoke(uint id, IntPtr args, int count) => purr_native_call(id, args, count);
#else
        static IntPtr entry, gameLibrary;
        internal static int Build { get; private set; }
        static readonly object gate = new object();

#if UNITY_EDITOR
        // Previously loaded libraries stay alive just as PurrLibrary's do. An in-flight call
        // can finish in its original build while new calls pick up the replacement.
        public static void Built()
        {
            lock (gate)
            {
                Build++;
                gameLibrary = IntPtr.Zero;
                System.Threading.Volatile.Write(ref entry, IntPtr.Zero);
            }
        }
#endif
        internal static IntPtr GameLibrary()
        {
            lock (gate)
            {
                if (gameLibrary != IntPtr.Zero) return gameLibrary;
#if UNITY_ANDROID && !UNITY_EDITOR
                string path = PurrLibrary.AndroidLibrary;
#else
                string folder = PurrLibrary.PlayFolder;
                string suffix = PurrLibrary.LibrarySuffix;
#if UNITY_EDITOR
                int newest = -1;
                string path = null;
                if (Directory.Exists(folder))
                {
                    foreach (string file in Directory.EnumerateFiles(folder, "game-*" + suffix))
                    {
                        if (int.TryParse(Path.GetFileNameWithoutExtension(file).Substring(5), out int n) && n > newest)
                        {
                            newest = n;
                            path = file;
                        }
                    }
                }
                if (path == null) return IntPtr.Zero;
#else
                string path = Path.Combine(folder, "game" + suffix);
#endif
#endif
                var handle = NativeLoader.Load(path, out var error);
                if (handle == IntPtr.Zero)
                    throw new InvalidOperationException($"Can't load compiled methods from {path} ({error}). Rebuild the Cheetah game.");
                var found = NativeLoader.Find(handle, "purr_native_call");
                System.Threading.Volatile.Write(ref entry, found);
                return gameLibrary = handle;
            }
        }

        public static int Invoke(uint id, IntPtr args, int count)
        {
            var address = System.Threading.Volatile.Read(ref entry);
            if (address == IntPtr.Zero)
            {
                GameLibrary();
                address = System.Threading.Volatile.Read(ref entry);
            }
            if (address == IntPtr.Zero) return 0;
            return ((delegate* unmanaged[Cdecl]<uint, IntPtr, int, int>)address)(id, args, count);
        }
#endif
    }
}
