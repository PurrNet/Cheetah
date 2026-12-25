// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
namespace PurrNet.Cheetah.Authoring
{
    // Purr's local singleton Tuning: its fields as authored, which the game's takes as it starts or this one's scene
    // loads, and its values in Play, which an edit there writes again (PurrSingletonComponent)
    /// <summary>
    /// This machine's settings, which a designer sets in a scene with no code: PurrNet.Cheetah.Authoring.Tuning on a GameObject of
    /// Bounce.unity (and another in Glade.unity, which is left out with a warning), written as the game starts
    /// (SingletonTests); Tuned reads what it holds
    /// <para>Purr's singleton Tuning, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::UnityEngine.AddComponentMenu("PurrNet Cheetah/Tuning")]
    [global::UnityEngine.DisallowMultipleComponent]
    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]
    public sealed partial class Tuning : global::PurrNet.Cheetah.Unity.PurrSingletonComponent
    {
        public float speed = 2f;
        public string greeting = "hi";
        public global::System.Collections.Generic.List<int> steps = new global::System.Collections.Generic.List<int>();
        public global::UnityEngine.Color tint = new global::UnityEngine.Color(1f, 1f, 1f, 1f);
        public global::PurrNet.Cheetah.Authoring.Pin pin = new global::PurrNet.Cheetah.Authoring.Pin { at = 0 };
        /// <summary>What Tuned reads: the speed by ten, and how many steps</summary>
        public int tuned = 0;
        public global::UnityEngine.Vector2Int badgeSize = new global::UnityEngine.Vector2Int(0, 0);
        public int keptSum = 0;

        public override string PurrName => "Tuning";

        protected override unsafe void ReadLive(byte* values, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.speed = v.speed;
            this.greeting = v.greeting.Read(packet, this.greeting);
            this.steps = global::PurrNet.Cheetah.Unity.PurrRead.List<int, int>(packet, runner, v.steps.handle, (e0, p0, r0) => e0, this.steps);
            this.tint = v.tint;
            this.pin = global::PurrNet.Cheetah.Authoring.Pin.From(v.pin, packet, runner, this.pin);
            this.tuned = v.tuned;
            this.badgeSize = v.badgeSize;
            this.keptSum = v.keptSum;
        }

        protected override unsafe void WriteValue(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(float*)(into + 0) = this.speed;
            *(global::PurrNet.Cheetah.Unity.PurrText*)(into + 8) = writer.Text(this.greeting);
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 16) = writer.List(this.steps);
            *(global::UnityEngine.Color*)(into + 24) = this.tint;
            this.pin.PutLocal((into + 40), writer);
            *(int*)(into + 120) = this.tuned;
            *(global::UnityEngine.Vector2Int*)(into + 124) = this.badgeSize;
            *(int*)(into + 132) = this.keptSum;
        }

        protected override uint ValueSize => 136u;

        // Purr's struct Tuning, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Tuning")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 136)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public float speed;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public global::PurrNet.Cheetah.Unity.PurrText greeting;
            [global::System.Runtime.InteropServices.FieldOffset(16)] public global::PurrNet.Cheetah.Unity.PurrList steps;
            [global::System.Runtime.InteropServices.FieldOffset(24)] public global::UnityEngine.Color tint;
            [global::System.Runtime.InteropServices.FieldOffset(40)] public global::PurrNet.Cheetah.Authoring.Pin.Value pin;
            [global::System.Runtime.InteropServices.FieldOffset(104)] public fixed byte kept[16]; // int4: its bytes
            [global::System.Runtime.InteropServices.FieldOffset(120)] public int tuned;
            [global::System.Runtime.InteropServices.FieldOffset(124)] public global::UnityEngine.Vector2Int badgeSize;
            [global::System.Runtime.InteropServices.FieldOffset(132)] public int keptSum;
        }
    }
}
