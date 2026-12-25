// Chunk streaming viewer on a player's entity: lowers to Chunks.Viewer.

using UnityEngine;

namespace PurrNet.Cheetah
{
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Purr Chunk Viewer")]
    public sealed class PurrChunkViewer : MonoBehaviour, IComponent
    {
        public PlayerID player;
        public int dimension;
        public Vector3Int radius = new Vector3Int(2, 1, 2);
    }
}
