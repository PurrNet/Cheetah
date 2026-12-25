// Chunk streaming viewer on a Godot C# player node: lowers to Chunks.Viewer.

using Godot;

namespace PurrNet.Cheetah
{
    [Icon("res://addons/purr/icons/PurrChunkViewer.svg")]
    public partial class PurrChunkViewer : Node3D, IComponent
    {
        public PlayerID Player;
        public int Dimension;
        public Vector3I Radius = new Vector3I(2, 1, 2);
    }
}
