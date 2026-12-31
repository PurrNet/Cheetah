// Chunk streaming viewer on a player's entity: lowers to Chunks.Viewer.

using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// Loads the chunks around this object for a player, and sends them only those. Put it on the player's object.
    /// </summary>
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Purr Chunk Viewer")]
    public sealed class PurrChunkViewer : MonoBehaviour, IComponent
    {
        /// <summary>The player it loads chunks for. Without one, it loads none.</summary>
        public PlayerID player;

        /// <summary>The world the player is in. They get only the chunks of the same dimension.</summary>
        public int dimension;

        /// <summary>How many chunks away the player sees, on each axis.</summary>
        public Vector3Int radius = new Vector3Int(2, 1, 2);
    }
}
