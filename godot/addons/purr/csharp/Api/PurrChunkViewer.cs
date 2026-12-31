// Chunk streaming viewer on a Godot C# player node: lowers to Chunks.Viewer.

using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// Loads the chunks around this node for a player, and sends them only those. Put it on the player's node.
    /// </summary>
    [Icon("res://addons/purr/icons/PurrChunkViewer.svg")]
    public partial class PurrChunkViewer : Node3D, IComponent
    {
        /// <summary>The player it loads chunks for. Without one, it loads none.</summary>
        public PlayerID Player;

        /// <summary>The world the player is in. They get only the chunks of the same dimension.</summary>
        public int Dimension;

        /// <summary>How many chunks away the player sees, on each axis.</summary>
        public Vector3I Radius = new Vector3I(2, 1, 2);
    }
}
