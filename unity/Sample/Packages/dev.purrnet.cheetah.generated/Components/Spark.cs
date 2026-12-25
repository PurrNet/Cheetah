// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
namespace PurrNet.Cheetah.Authoring
{
    // Purr's component Spark: its fields as authored outside Play, its entity's values in Play (PurrComponent)
    /// <summary>
    /// This machine's local entities, which a view rule naming Spark shows through GameObjects as the match's entities are
    /// (LocalTests): Lighting lights one as this machine starts, and Sparking copies what a script writes of it (PurrEntity.Set,
    /// all of it this machine's) and puts it out when a script says
    /// <para>Purr's component Spark, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::UnityEngine.AddComponentMenu("PurrNet Cheetah/Spark")]
    [global::UnityEngine.DisallowMultipleComponent]
    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]
    public sealed partial class Spark : global::PurrNet.Cheetah.Unity.PurrComponent
    {
        public float heat = 1f;
        public string label = "spark";
        public global::System.Collections.Generic.List<int> beats = new global::System.Collections.Generic.List<int>();
        /// <summary>What Sparking reads of label and beats</summary>
        public int copied = 0;
        public global::UnityEngine.Vector2Int imageSize = new global::UnityEngine.Vector2Int(0, 0);
        /// <summary>Set by a script: Sparking puts it out</summary>
        public bool done = false;

        public override string PurrName => "Spark";

        protected override unsafe void ReadLive(byte* values, byte* locals, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.heat = v.heat;
            this.label = v.label.Read(packet, this.label);
            this.beats = global::PurrNet.Cheetah.Unity.PurrRead.List<int, int>(packet, runner, v.beats.handle, (e0, p0, r0) => e0, this.beats);
            this.copied = v.copied;
            this.imageSize = v.imageSize;
            this.done = v.done;
        }

        // Purr's component Spark, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Spark")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 88)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public float heat;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public global::PurrNet.Cheetah.Unity.PurrText label;
            [global::System.Runtime.InteropServices.FieldOffset(16)] public global::PurrNet.Cheetah.Unity.PurrList beats;
            [global::System.Runtime.InteropServices.FieldOffset(72)] public int copied;
            [global::System.Runtime.InteropServices.FieldOffset(76)] public global::UnityEngine.Vector2Int imageSize;
            [global::System.Runtime.InteropServices.FieldOffset(84)] public bool done;
        }
    }
}
