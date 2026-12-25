// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
namespace PurrNet.Cheetah.Authoring
{
    // Purr's local singleton Plates: its fields as authored, which the game's takes as it starts or this one's scene
    // loads, and its values in Play, which an edit there writes again (PurrSingletonComponent)
    /// <summary>
    /// <para>Purr's singleton Plates, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::UnityEngine.AddComponentMenu("PurrNet Cheetah/Plates")]
    [global::UnityEngine.DisallowMultipleComponent]
    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]
    public sealed partial class Plates : global::PurrNet.Cheetah.Unity.PurrSingletonComponent
    {
        public global::System.Collections.Generic.List<global::PurrNet.Cheetah.Authoring.PlateCorner> corners = new global::System.Collections.Generic.List<global::PurrNet.Cheetah.Authoring.PlateCorner>();
        public global::System.Collections.Generic.List<int> faces = new global::System.Collections.Generic.List<int>();

        public override string PurrName => "Plates";

        protected override unsafe void ReadLive(byte* values, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.corners = global::PurrNet.Cheetah.Unity.PurrRead.List<global::PurrNet.Cheetah.Authoring.PlateCorner.Value, global::PurrNet.Cheetah.Authoring.PlateCorner>(packet, runner, v.corners.handle, (e0, p0, r0) => global::PurrNet.Cheetah.Authoring.PlateCorner.From(e0, p0, r0), this.corners);
            this.faces = global::PurrNet.Cheetah.Unity.PurrRead.List<int, int>(packet, runner, v.faces.handle, (e0, p0, r0) => e0, this.faces);
        }

        protected override unsafe void WriteValue(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 0) = writer.List<global::PurrNet.Cheetah.Authoring.PlateCorner, global::PurrNet.Cheetah.Authoring.PlateCorner.Value>(this.corners, (e0, w0) => e0.PutLocal(w0));
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 8) = writer.List(this.faces);
        }

        protected override uint ValueSize => 16u;

        // Purr's struct Plates, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Plates")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 16)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::PurrNet.Cheetah.Unity.PurrList corners;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public global::PurrNet.Cheetah.Unity.PurrList faces;
        }
    }
}
