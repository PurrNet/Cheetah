// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
namespace PurrNet.Cheetah.Authoring
{
    // Purr's component Spinner: its fields as authored outside Play, its entity's values in Play (PurrComponent)
    /// <summary>
    /// <para>Purr's component Spinner, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::UnityEngine.AddComponentMenu("PurrNet Cheetah/Spinner")]
    [global::UnityEngine.DisallowMultipleComponent]
    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]
    public sealed partial class Spinner : global::PurrNet.Cheetah.Unity.PurrComponent
    {
        public float speed = 1f;
        public int badge = 83;
        /// <summary>A list each pillar holds, which a script reads through its data struct (DataTests)</summary>
        public global::System.Collections.Generic.List<float> steps = new global::System.Collections.Generic.List<float>();

        public override string PurrName => "Spinner";

        protected override unsafe void ReadLive(byte* values, byte* locals, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.speed = v.speed;
            this.badge = v.badge;
            this.steps = global::PurrNet.Cheetah.Unity.PurrRead.List<float, float>(packet, runner, v.steps.handle, (e0, p0, r0) => e0, this.steps);
        }

        // Purr's component Spinner, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Spinner")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 16)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public float speed;
            [global::System.Runtime.InteropServices.FieldOffset(4)] public int badge;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public global::PurrNet.Cheetah.Unity.PurrList steps;
        }
    }
}
