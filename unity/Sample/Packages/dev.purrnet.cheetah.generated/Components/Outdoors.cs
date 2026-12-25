// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
namespace PurrNet.Cheetah.Authoring
{
    // Purr's local singleton Outdoors: its fields as authored, which the game's takes as it starts or this one's scene
    // loads, and its values in Play, which an edit there writes again (PurrSingletonComponent)
    /// <summary>
    /// <para>Purr's singleton Outdoors, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::UnityEngine.AddComponentMenu("PurrNet Cheetah/Outdoors")]
    [global::UnityEngine.DisallowMultipleComponent]
    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]
    public sealed partial class Outdoors : global::PurrNet.Cheetah.Unity.PurrSingletonComponent
    {
        public bool glade = false;
        public global::UnityEngine.GameObject gladeRoot;
        public bool lamp = false;
        public global::UnityEngine.GameObject lampRoot;
        public bool torch = false;
        public global::UnityEngine.GameObject torchRoot;

        public override string PurrName => "Outdoors";

        protected override unsafe void ReadLive(byte* values, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.glade = v.glade;
            this.gladeRoot = runner.GameObjectOf(v.gladeRoot);
            this.lamp = v.lamp;
            this.lampRoot = runner.GameObjectOf(v.lampRoot);
            this.torch = v.torch;
            this.torchRoot = runner.GameObjectOf(v.torchRoot);
        }

        protected override unsafe void WriteValue(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(bool*)(into + 0) = this.glade;
            if (this.gladeRoot != null) *(global::PurrNet.Cheetah.Unity.PurrLocalEntityId*)(into + 8) = writer.LocalEntity(this.gladeRoot);
            *(bool*)(into + 24) = this.lamp;
            if (this.lampRoot != null) *(global::PurrNet.Cheetah.Unity.PurrLocalEntityId*)(into + 32) = writer.LocalEntity(this.lampRoot);
            *(bool*)(into + 48) = this.torch;
            if (this.torchRoot != null) *(global::PurrNet.Cheetah.Unity.PurrLocalEntityId*)(into + 56) = writer.LocalEntity(this.torchRoot);
        }

        protected override uint ValueSize => 72u;

        // Purr's struct Outdoors, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Outdoors")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 72)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public bool glade;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public global::PurrNet.Cheetah.Unity.PurrLocalEntityId gladeRoot;
            [global::System.Runtime.InteropServices.FieldOffset(24)] public bool lamp;
            [global::System.Runtime.InteropServices.FieldOffset(32)] public global::PurrNet.Cheetah.Unity.PurrLocalEntityId lampRoot;
            [global::System.Runtime.InteropServices.FieldOffset(48)] public bool torch;
            [global::System.Runtime.InteropServices.FieldOffset(56)] public global::PurrNet.Cheetah.Unity.PurrLocalEntityId torchRoot;
        }
    }
}
