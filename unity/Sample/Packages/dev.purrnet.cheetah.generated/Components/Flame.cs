// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
namespace PurrNet.Cheetah.Authoring
{
    // Purr's component Flame: its fields as authored outside Play, its entity's values in Play (PurrComponent)
    /// <summary>
    /// This machine's local entities of Unity's scenes and prefabs, and of a prefab of Purr's (OutdoorTests): Outdoors'
    /// `glade` has local code load Glade.unity's contents (its Lantern and Wick show through the scene's own GameObjects, as a
    /// match scene's do), `lamp` Lamp.prefab (a Spark, authored with one of Unity's textures, which Sparking reads the size
    /// of), and `torch` spawns Torch.tprefab's, which a view rule naming Torch shows
    /// <para>Purr's component Flame, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::UnityEngine.AddComponentMenu("PurrNet Cheetah/Flame")]
    [global::UnityEngine.DisallowMultipleComponent]
    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]
    public sealed partial class Flame : global::PurrNet.Cheetah.Unity.PurrComponent
    {
        /// <summary>
        /// This machine's local entities of Unity's scenes and prefabs, and of a prefab of Purr's (OutdoorTests): Outdoors'
        /// `glade` has local code load Glade.unity's contents (its Lantern and Wick show through the scene's own GameObjects, as a
        /// match scene's do), `lamp` Lamp.prefab (a Spark, authored with one of Unity's textures, which Sparking reads the size
        /// of), and `torch` spawns Torch.tprefab's, which a view rule naming Torch shows
        /// </summary>
        public float size = 1f;

        public override string PurrName => "Flame";

        protected override unsafe void ReadLive(byte* values, byte* locals, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.size = v.size;
        }

        // Purr's component Flame, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Flame")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 4)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public float size;
        }
    }
}
