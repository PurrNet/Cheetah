// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
namespace PurrNet.Cheetah.Authoring
{
    // Purr's local singleton Notes: its fields as authored, which the game's takes as it starts or this one's scene
    // loads, and its values in Play, which an edit there writes again (PurrSingletonComponent)
    /// <summary>
    /// <para>Purr's singleton Notes, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::UnityEngine.AddComponentMenu("PurrNet Cheetah/Notes")]
    [global::UnityEngine.DisallowMultipleComponent]
    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]
    public sealed partial class Notes : global::PurrNet.Cheetah.Unity.PurrSingletonComponent
    {
        public int count = 0;
        public string title = "notes";
        public global::System.Collections.Generic.List<string> lines = new global::System.Collections.Generic.List<string>();
        public global::System.Collections.Generic.List<global::PurrNet.Cheetah.Authoring.Pin> pins = new global::System.Collections.Generic.List<global::PurrNet.Cheetah.Authoring.Pin>();
        [global::System.NonSerialized] public global::System.Collections.Generic.Dictionary<string, int> scores;
        public global::PurrNet.Cheetah.Unity.PurrSet<int> ids = new global::PurrNet.Cheetah.Unity.PurrSet<int>();
        [global::System.NonSerialized] public global::PurrNet.Cheetah.Unity.PurrGrid2<byte> cells;
        public global::UnityEngine.Vector3 at = new global::UnityEngine.Vector3(0f, 0f, 0f);
        public global::PurrNet.Cheetah.Game.Mood mood = (global::PurrNet.Cheetah.Game.Mood)0;
        public global::UnityEngine.GameObject ball;
        public global::PurrNet.Cheetah.Authoring.Pin pinned = new global::PurrNet.Cheetah.Authoring.Pin { at = 0 };
        public int copied = 0;
        public global::UnityEngine.Vector2Int faceSize = new global::UnityEngine.Vector2Int(0, 0);
        public global::PurrNet.Cheetah.Game.Voxel block = (global::PurrNet.Cheetah.Game.Voxel)0;
        [global::System.NonSerialized] public global::PurrNet.Cheetah.Unity.PurrGrid2<global::PurrNet.Cheetah.Game.Voxel> blocks;
        /// <summary>What Noting reads of blocks[2, 3]</summary>
        public int stone = 0;
        public bool lit = false;
        public global::UnityEngine.Vector2Int drawnSize = new global::UnityEngine.Vector2Int(0, 0);
        public int keptSum = 0;
        /// <summary>Set by a script: Noting leaves the match</summary>
        public bool leave = false;

        public override string PurrName => "Notes";

        protected override unsafe void ReadLive(byte* values, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.count = v.count;
            this.title = v.title.Read(packet, this.title);
            this.lines = global::PurrNet.Cheetah.Unity.PurrRead.Texts(packet, v.lines.handle, this.lines);
            this.pins = global::PurrNet.Cheetah.Unity.PurrRead.List<global::PurrNet.Cheetah.Authoring.Pin.Value, global::PurrNet.Cheetah.Authoring.Pin>(packet, runner, v.pins.handle, (e0, p0, r0) => global::PurrNet.Cheetah.Authoring.Pin.From(e0, p0, r0), this.pins);
            this.scores = global::PurrNet.Cheetah.Unity.PurrRead.Map<global::PurrNet.Cheetah.Unity.PurrText, int, string, int>(packet, runner, v.scores.handle, (k0, p0, r0) => k0.Read(p0), (e0, p0, r0) => e0, this.scores);
            this.ids = global::PurrNet.Cheetah.Unity.PurrRead.Set<int, int>(packet, runner, v.ids.handle, (e0, p0, r0) => e0, this.ids);
            this.cells = global::PurrNet.Cheetah.Unity.PurrRead.Grid2<byte, byte>(packet, runner, v.cells.handle, (e0, p0, r0) => e0, this.cells);
            this.at = v.at;
            this.mood = v.mood;
            this.ball = runner.GameObjectOf(v.ball);
            this.pinned = global::PurrNet.Cheetah.Authoring.Pin.From(v.pinned, packet, runner, this.pinned);
            this.copied = v.copied;
            this.faceSize = v.faceSize;
            this.block = v.block;
            this.blocks = global::PurrNet.Cheetah.Unity.PurrRead.Grid2<global::PurrNet.Cheetah.Game.Voxel, global::PurrNet.Cheetah.Game.Voxel>(packet, runner, v.blocks.handle, (e0, p0, r0) => e0, this.blocks);
            this.stone = v.stone;
            this.lit = v.lit;
            this.drawnSize = v.drawnSize;
            this.keptSum = v.keptSum;
            this.leave = v.leave;
        }

        protected override unsafe void WriteValue(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(int*)(into + 0) = this.count;
            *(global::PurrNet.Cheetah.Unity.PurrText*)(into + 8) = writer.Text(this.title);
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 16) = writer.Texts(this.lines);
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 24) = writer.List<global::PurrNet.Cheetah.Authoring.Pin, global::PurrNet.Cheetah.Authoring.Pin.Value>(this.pins, (e0, w0) => e0.PutLocal(w0));
            *(global::PurrNet.Cheetah.Unity.PurrMap*)(into + 64) = writer.Set<int, int>(this.ids, (e0, w0) => e0);
            *(global::UnityEngine.Vector3*)(into + 104) = this.at;
            *(global::PurrNet.Cheetah.Game.Mood*)(into + 116) = this.mood;
            if (this.ball != null) *(global::PurrNet.Cheetah.Unity.PurrEntityId*)(into + 120) = writer.Entity(this.ball);
            this.pinned.PutLocal((into + 136), writer);
            *(int*)(into + 208) = this.copied;
            *(global::UnityEngine.Vector2Int*)(into + 212) = this.faceSize;
            *(global::PurrNet.Cheetah.Game.Voxel*)(into + 220) = this.block;
            *(int*)(into + 232) = this.stone;
            *(bool*)(into + 288) = this.lit;
            *(global::UnityEngine.Vector2Int*)(into + 292) = this.drawnSize;
            *(int*)(into + 316) = this.keptSum;
            *(bool*)(into + 320) = this.leave;
        }

        protected override uint ValueSize => 328u;

        // Purr's struct Notes, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Notes")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 328)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public int count;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public global::PurrNet.Cheetah.Unity.PurrText title;
            [global::System.Runtime.InteropServices.FieldOffset(16)] public global::PurrNet.Cheetah.Unity.PurrList lines;
            [global::System.Runtime.InteropServices.FieldOffset(24)] public global::PurrNet.Cheetah.Unity.PurrList pins;
            [global::System.Runtime.InteropServices.FieldOffset(32)] public global::PurrNet.Cheetah.Unity.PurrMap scores;
            [global::System.Runtime.InteropServices.FieldOffset(64)] public global::PurrNet.Cheetah.Unity.PurrMap ids;
            [global::System.Runtime.InteropServices.FieldOffset(96)] public global::PurrNet.Cheetah.Unity.PurrGrid cells;
            [global::System.Runtime.InteropServices.FieldOffset(104)] public global::UnityEngine.Vector3 at;
            [global::System.Runtime.InteropServices.FieldOffset(116)] public global::PurrNet.Cheetah.Game.Mood mood;
            [global::System.Runtime.InteropServices.FieldOffset(120)] public global::PurrNet.Cheetah.Unity.PurrEntityId ball;
            [global::System.Runtime.InteropServices.FieldOffset(136)] public global::PurrNet.Cheetah.Authoring.Pin.Value pinned;
            [global::System.Runtime.InteropServices.FieldOffset(152)] public fixed byte best[8]; // int?: its bytes
            [global::System.Runtime.InteropServices.FieldOffset(208)] public int copied;
            [global::System.Runtime.InteropServices.FieldOffset(212)] public global::UnityEngine.Vector2Int faceSize;
            [global::System.Runtime.InteropServices.FieldOffset(220)] public global::PurrNet.Cheetah.Game.Voxel block;
            [global::System.Runtime.InteropServices.FieldOffset(224)] public global::PurrNet.Cheetah.Unity.PurrGrid blocks;
            [global::System.Runtime.InteropServices.FieldOffset(232)] public int stone;
            [global::System.Runtime.InteropServices.FieldOffset(288)] public bool lit;
            [global::System.Runtime.InteropServices.FieldOffset(292)] public global::UnityEngine.Vector2Int drawnSize;
            [global::System.Runtime.InteropServices.FieldOffset(300)] public fixed byte kept[16]; // int4: its bytes
            [global::System.Runtime.InteropServices.FieldOffset(316)] public int keptSum;
            [global::System.Runtime.InteropServices.FieldOffset(320)] public bool leave;
        }
    }
}
