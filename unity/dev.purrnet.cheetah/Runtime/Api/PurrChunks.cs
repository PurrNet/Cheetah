// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// Endless worlds & chunk streaming in simulated code: lowers to packages/chunks.

#if GODOT
using Godot;
using Shown = Godot.Node;
using Vector3Int = Godot.Vector3I;
#else
using UnityEngine;
using Shown = PurrNet.Cheetah.SimulatedIdentity;
#endif

namespace PurrNet.Cheetah
{
    public static class Chunks
    {
        /// <summary>
        /// Sent to a chunk on the tick it is created. Spawn its entities here with <c>inChunk: chunk</c>.
        /// </summary>
        public struct Loading : IEvent { }

        /// <summary>Sent to a chunk after no viewer has been near it for <see cref="Linger"/> ticks.</summary>
        public struct Unloading : IEvent { }

        /// <summary>Side length of a chunk in meters. Default: 16.</summary>
        public static float Size
        {
            get => throw PlainCSharp.Simulated("Chunks.Size");
            set => throw PlainCSharp.Simulated("Chunks.Size");
        }

        /// <summary>How many ticks a chunk with no viewer near it stays loaded. Default: 60.</summary>
        public static int Linger
        {
            get => throw PlainCSharp.Simulated("Chunks.Linger");
            set => throw PlainCSharp.Simulated("Chunks.Linger");
        }

        /// <summary>The coordinate of the chunk that contains <paramref name="position"/>.</summary>
        public static Vector3Int ChunkAt(Vector3 position, float size) => throw PlainCSharp.Simulated("Chunks.ChunkAt");

        /// <summary>Sends <paramref name="target"/> only to players who can see <paramref name="chunk"/>.</summary>
        public static void Attach(Entity target, Chunk chunk) => throw PlainCSharp.Simulated("Chunks.Attach");

        /// <summary>Sends <paramref name="target"/> only to players who can see <paramref name="chunk"/>.</summary>
        public static void Attach(Shown target, Chunk chunk) => throw PlainCSharp.Simulated("Chunks.Attach");
    }

    /// <summary>A loaded chunk.</summary>
    public struct Chunk
    {
        public Vector3Int At;
        public int Dimension;
        public VisibilityGroup Group;
        public Audience Audience;
        public int Seen;
        public bool Unloading;

        /// <summary>The chunk's center in world space.</summary>
        public Vector3 Center => throw PlainCSharp.Simulated("Chunk.Center");

        /// <summary>A stable key for saving this chunk, made from its coordinate and dimension.</summary>
        public string Key => throw PlainCSharp.Simulated("Chunk.Key");
    }
}
