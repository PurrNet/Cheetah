// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
namespace PurrNet.Cheetah.Authoring
{
    // Purr's component Ball: its fields as authored outside Play, its entity's values in Play (PurrComponent)
    /// <summary>
    /// Each player's ball, which Purr rolls and Unity shows (Roller.prefab)
    /// <para>Purr's component Ball, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::UnityEngine.AddComponentMenu("PurrNet Cheetah/Ball")]
    [global::UnityEngine.DisallowMultipleComponent]
    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]
    public sealed partial class Ball : global::PurrNet.Cheetah.Unity.PurrComponent
    {
        /// <summary>Metres a second</summary>
        public global::UnityEngine.Vector3 velocity = new global::UnityEngine.Vector3(0f, 0f, 0f);
        public global::UnityEngine.Color color = new global::UnityEngine.Color(0f, 0f, 0f, 0f);
        public int seat = 0;
        public int bounces = 0;
        public global::PurrNet.Cheetah.Authoring.Trail trail = new global::PurrNet.Cheetah.Authoring.Trail { length = 0f, tint = new global::UnityEngine.Color(0f, 0f, 0f, 0f) };
        /// <summary>This machine's, as its local handler counts its bounces (Heard)</summary>
        [global::System.NonSerialized] public int heard;
        /// <summary>
        /// Unity's own objects, set on the prefab the same way, which Purr's code hands back to Unity: Emblem draws the
        /// mesh with the material over the ball, and Heard plays the clip through Unity's audio
        /// </summary>
        [global::UnityEngine.Tooltip("One of Unity's own, which the game's code hands back to Unity's: this machine's, never the match's")]
        public global::UnityEngine.Mesh badge;
        [global::System.NonSerialized] global::UnityEngine.Object purrGiven_badge;
        [global::UnityEngine.Tooltip("One of Unity's own, which the game's code hands back to Unity's: this machine's, never the match's")]
        public global::UnityEngine.Material badgeLook;
        [global::System.NonSerialized] global::UnityEngine.Object purrGiven_badgeLook;
        [global::UnityEngine.Tooltip("One of Unity's own, which the game's code hands back to Unity's: this machine's, never the match's")]
        public global::UnityEngine.AudioClip chime;
        [global::System.NonSerialized] global::UnityEngine.Object purrGiven_chime;
        /// <summary>What a script writes of it (WriteTests: PurrEntity.Set), which Noted counts</summary>
        [global::System.NonSerialized] public string note;
        [global::System.NonSerialized] public global::System.Collections.Generic.List<int> steps;
        [global::System.NonSerialized] public int noted;

        public override string PurrName => "Ball";

        protected override unsafe void ReadLive(byte* values, byte* locals, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.velocity = v.velocity;
            this.color = v.color;
            this.seat = v.seat;
            this.bounces = v.bounces;
            this.trail = global::PurrNet.Cheetah.Authoring.Trail.From(v.trail, packet, runner, this.trail);
            if (locals != null)
            {
                var l = *(global::PurrNet.Cheetah.Authoring.BallLocal*)locals;
                this.heard = l.heard;
                this.note = l.note.Read(packet, this.note);
                this.steps = global::PurrNet.Cheetah.Unity.PurrRead.List<int, int>(packet, runner, l.steps.handle, (e0, p0, r0) => e0, this.steps);
                this.noted = l.noted;
            }
        }

        protected override void WriteAssets(global::PurrNet.Cheetah.Unity.PurrAssets assets)
        {
            assets.Object(56u, badge, ref purrGiven_badge);
            assets.Object(64u, badgeLook, ref purrGiven_badgeLook);
            assets.Object(72u, chime, ref purrGiven_chime);
        }

        // Purr's component Ball, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Ball")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 56)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::UnityEngine.Vector3 velocity;
            [global::System.Runtime.InteropServices.FieldOffset(12)] public global::UnityEngine.Color color;
            [global::System.Runtime.InteropServices.FieldOffset(28)] public int seat;
            [global::System.Runtime.InteropServices.FieldOffset(32)] public int bounces;
            [global::System.Runtime.InteropServices.FieldOffset(36)] public global::PurrNet.Cheetah.Authoring.Trail.Value trail;
        }
    }
}
