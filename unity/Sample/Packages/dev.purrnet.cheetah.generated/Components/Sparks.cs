// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
namespace PurrNet.Cheetah.Authoring
{
    // Purr's local singleton Sparks: its fields as authored, which the game's takes as it starts or this one's scene
    // loads, and its values in Play, which an edit there writes again (PurrSingletonComponent)
    /// <summary>
    /// <para>Purr's singleton Sparks, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::UnityEngine.AddComponentMenu("PurrNet Cheetah/Sparks")]
    [global::UnityEngine.DisallowMultipleComponent]
    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]
    public sealed partial class Sparks : global::PurrNet.Cheetah.Unity.PurrSingletonComponent
    {
        /// <summary>Which a script finds the GameObject of (runner.GameObjectOf)</summary>
        public global::UnityEngine.GameObject first;
        public int lit = 0;

        public override string PurrName => "Sparks";

        protected override unsafe void ReadLive(byte* values, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.first = runner.GameObjectOf(v.first);
            this.lit = v.lit;
        }

        protected override unsafe void WriteValue(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            if (this.first != null) *(global::PurrNet.Cheetah.Unity.PurrLocalEntityId*)(into + 0) = writer.LocalEntity(this.first);
            *(int*)(into + 16) = this.lit;
        }

        protected override uint ValueSize => 24u;

        // Purr's struct Sparks, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Sparks")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 24)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::PurrNet.Cheetah.Unity.PurrLocalEntityId first;
            [global::System.Runtime.InteropServices.FieldOffset(16)] public int lit;
        }
    }
}
