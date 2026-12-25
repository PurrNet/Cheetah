// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
namespace PurrNet.Cheetah.Authoring
{
    // Purr's local singleton Depths: its fields as authored, which the game's takes as it starts or this one's scene
    // loads, and its values in Play, which an edit there writes again (PurrSingletonComponent)
    /// <summary>
    /// A multisampled target's depth, which Unity resolves to one sample a pixel for a frag to read: a cube drawn into it,
    /// its depth shown at the bottom left, darker where the cube is nearer than the far limit
    /// <para>Purr's singleton Depths, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::UnityEngine.AddComponentMenu("PurrNet Cheetah/Depths")]
    [global::UnityEngine.DisallowMultipleComponent]
    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]
    public sealed partial class Depths : global::PurrNet.Cheetah.Unity.PurrSingletonComponent
    {
        public bool made = false;

        public override string PurrName => "Depths";

        protected override unsafe void ReadLive(byte* values, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.made = v.made;
        }

        protected override unsafe void WriteValue(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(bool*)(into + 48) = this.made;
        }

        protected override uint ValueSize => 56u;

        // Purr's struct Depths, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Depths")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 56)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(48)] public bool made;
        }
    }
}
