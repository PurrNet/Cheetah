// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// A ball's trail, which a prefab sets in Unity's inspector as any struct field
    /// <para>Purr's struct Trail, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Trail
    {
        public float length;
        public global::UnityEngine.Color tint;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// <para>Purr's struct Pin, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Pin
    {
        public string label;
        public int at;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// <para>Purr's struct PlateCorner, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct PlateCorner
    {
        public global::Unity.Mathematics.float3 position;
        public global::Unity.Mathematics.float2 uv;
    }
}
namespace PurrNet.Cheetah.Game
{
    public partial struct Main : global::PurrNet.Cheetah.IScene
    {
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// <para>Purr's component Spinner, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Spinner : global::PurrNet.Cheetah.IComponent
    {
        [global::PurrNet.Cheetah.Default(1f)] public float speed;
        public char badge;
        /// <summary>A list each pillar holds, which a script reads through its data struct (DataTests)</summary>
        public global::System.Collections.Generic.List<float> steps;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// Each player's ball, which Purr rolls and Unity shows (Roller.prefab)
    /// <para>Purr's component Ball, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Ball : global::PurrNet.Cheetah.IComponent
    {
        /// <summary>Metres a second</summary>
        public global::Unity.Mathematics.float3 velocity;
        public global::UnityEngine.Color color;
        public int seat;
        public int bounces;
        public global::PurrNet.Cheetah.Game.Trail trail;
        [global::PurrNet.Cheetah.Local] public int heard;
        [global::PurrNet.Cheetah.Local] public global::UnityEngine.Mesh badge;
        [global::PurrNet.Cheetah.Local] public global::UnityEngine.Material badgeLook;
        [global::PurrNet.Cheetah.Local] public global::UnityEngine.AudioClip chime;
        [global::PurrNet.Cheetah.Local] public string note;
        [global::PurrNet.Cheetah.Local] public global::System.Collections.Generic.List<int> steps;
        [global::PurrNet.Cheetah.Local] public int? best;
        [global::PurrNet.Cheetah.Local] public int noted;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// This machine's local entities, which a view rule naming Spark shows through GameObjects as the match's entities are
    /// (LocalTests): Lighting lights one as this machine starts, and Sparking copies what a script writes of it (PurrEntity.Set,
    /// all of it this machine's) and puts it out when a script says
    /// <para>Purr's component Spark, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Spark : global::PurrNet.Cheetah.IComponent
    {
        [global::PurrNet.Cheetah.Default(1f)] public float heat;
        public string label;
        public global::System.Collections.Generic.List<int> beats;
        /// <summary>What Sparking reads of label and beats</summary>
        public int copied;
        public global::Unity.Mathematics.int2 imageSize;
        /// <summary>Set by a script: Sparking puts it out</summary>
        public bool done;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// This machine's local entities of Unity's scenes and prefabs, and of a prefab of Purr's (OutdoorTests): Outdoors'
    /// `glade` has local code load Glade.unity's contents (its Lantern and Wick show through the scene's own GameObjects, as a
    /// match scene's do), `lamp` Lamp.prefab (a Spark, authored with one of Unity's textures, which Sparking reads the size
    /// of), and `torch` spawns Torch.tprefab's, which a view rule naming Torch shows
    /// <para>Purr's component Flame, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Flame : global::PurrNet.Cheetah.IComponent
    {
        /// <summary>
        /// This machine's local entities of Unity's scenes and prefabs, and of a prefab of Purr's (OutdoorTests): Outdoors'
        /// `glade` has local code load Glade.unity's contents (its Lantern and Wick show through the scene's own GameObjects, as a
        /// match scene's do), `lamp` Lamp.prefab (a Spark, authored with one of Unity's textures, which Sparking reads the size
        /// of), and `torch` spawns Torch.tprefab's, which a view rule naming Torch shows
        /// </summary>
        [global::PurrNet.Cheetah.Default(1f)] public float size;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// <para>Purr's singleton Extras, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Extras : global::PurrNet.Cheetah.ISingleton
    {
        public global::PurrNet.Cheetah.Entity bonus;
        /// <summary>Bonus, twice</summary>
        public global::PurrNet.Cheetah.Entity again;
        public global::PurrNet.Cheetah.Entity tossed;
        public string said;
        /// <summary>Who's said something</summary>
        public global::System.Collections.Generic.HashSet<global::PurrNet.PlayerID> speakers;
        /// <summary>A cell for each line said</summary>
        public global::PurrNet.Cheetah.Grid2<byte> board;
        /// <summary>Crowd's balls</summary>
        public global::System.Collections.Generic.List<global::PurrNet.Cheetah.Entity> crowd;
        /// <summary>Every line said, in order</summary>
        public global::System.Collections.Generic.List<string> lines;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// <para>Purr's singleton Notes, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::PurrNet.Cheetah.Local]
    public partial struct Notes : global::PurrNet.Cheetah.ISingleton
    {
        public int count;
        public string title;
        public global::System.Collections.Generic.List<string> lines;
        public global::System.Collections.Generic.List<global::PurrNet.Cheetah.Game.Pin> pins;
        public global::System.Collections.Generic.Dictionary<string, int> scores;
        public global::System.Collections.Generic.HashSet<int> ids;
        public global::PurrNet.Cheetah.Grid2<byte> cells;
        public global::Unity.Mathematics.float3 at;
        public global::PurrNet.Cheetah.Game.Mood mood;
        public global::PurrNet.Cheetah.Entity ball;
        public global::PurrNet.Cheetah.Game.Pin pinned;
        public int? best;
        public int copied;
        public global::Unity.Mathematics.int2 faceSize;
        public global::PurrNet.Cheetah.Game.Voxel block;
        public global::PurrNet.Cheetah.Grid2<global::PurrNet.Cheetah.Game.Voxel> blocks;
        /// <summary>What Noting reads of blocks[2, 3]</summary>
        public int stone;
        public bool lit;
        public global::Unity.Mathematics.int2 drawnSize;
        public int keptSum;
        /// <summary>Set by a script: Noting leaves the match</summary>
        public bool leave;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// <para>Purr's singleton Sparks, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::PurrNet.Cheetah.Local]
    public partial struct Sparks : global::PurrNet.Cheetah.ISingleton
    {
        /// <summary>Which a script finds the GameObject of (runner.GameObjectOf)</summary>
        public global::PurrNet.Cheetah.LocalEntity first;
        public int lit;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// <para>Purr's singleton Outdoors, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::PurrNet.Cheetah.Local]
    public partial struct Outdoors : global::PurrNet.Cheetah.ISingleton
    {
        public bool glade;
        public global::PurrNet.Cheetah.LocalEntity gladeRoot;
        public bool lamp;
        public global::PurrNet.Cheetah.LocalEntity lampRoot;
        public bool torch;
        public global::PurrNet.Cheetah.LocalEntity torchRoot;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// This machine's settings, which a designer sets in a scene with no code: PurrNet.Cheetah.Authoring.Tuning on a GameObject of
    /// Bounce.unity (and another in Glade.unity, which is left out with a warning), written as the game starts
    /// (SingletonTests); Tuned reads what it holds
    /// <para>Purr's singleton Tuning, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::PurrNet.Cheetah.Local]
    public partial struct Tuning : global::PurrNet.Cheetah.ISingleton
    {
        [global::PurrNet.Cheetah.Default(2f)] public float speed;
        public string greeting;
        public global::System.Collections.Generic.List<int> steps;
        [global::PurrNet.Cheetah.Default(1f, 1f, 1f, 1f)] public global::UnityEngine.Color tint;
        public global::PurrNet.Cheetah.Game.Pin pin;
        /// <summary>What Tuned reads: the speed by ten, and how many steps</summary>
        public int tuned;
        public global::Unity.Mathematics.int2 badgeSize;
        public int keptSum;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// <para>Purr's singleton Room, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Room : global::PurrNet.Cheetah.ISingleton
    {
        public int arrivals;
        public global::System.Collections.Generic.Dictionary<global::PurrNet.PlayerID, global::PurrNet.Cheetah.Entity> balls;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// <para>Purr's singleton Plates, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::PurrNet.Cheetah.Local]
    public partial struct Plates : global::PurrNet.Cheetah.ISingleton
    {
        public global::System.Collections.Generic.List<global::PurrNet.Cheetah.Game.PlateCorner> corners;
        public global::System.Collections.Generic.List<int> faces;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// A render target Purr draws into, shown at the top right (yellow over its top left, green elsewhere), and stencil:
    /// a circle storing 1 where it is, and a cyan square drawn only there
    /// <para>Purr's singleton Badge, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::PurrNet.Cheetah.Local]
    public partial struct Badge : global::PurrNet.Cheetah.ISingleton
    {
        public bool made;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// A multisampled target's depth, which Unity resolves to one sample a pixel for a frag to read: a cube drawn into it,
    /// its depth shown at the bottom left, darker where the cube is nearer than the far limit
    /// <para>Purr's singleton Depths, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::PurrNet.Cheetah.Local]
    public partial struct Depths : global::PurrNet.Cheetah.ISingleton
    {
        public bool made;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// <para>Purr's input Roll, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Roll : global::PurrNet.Cheetah.IInput
    {
        public global::Unity.Mathematics.float2 move;
        public bool jump;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// A line from Unity's UI, which the match keeps for everyone: PurrRunner.Get&lt;Extras&gt;().said in C#
    /// <para>Purr's command Say, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Say
    {
        /// <summary>A line from Unity's UI, which the match keeps for everyone: PurrRunner.Get&lt;Extras&gt;().said in C#</summary>
        public string text;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// Balls nobody rolls, as many as asked for: what a busy match costs Unity each frame (ScaleTests)
    /// <para>Purr's command Crowd, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Crowd
    {
        /// <summary>Balls nobody rolls, as many as asked for: what a busy match costs Unity each frame (ScaleTests)</summary>
        public int count;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// A ball nobody rolls, in and out of the box: a GameObject made and let go of as its entity comes and goes, which
    /// PurrRunner's pool keeps for the next
    /// <para>Purr's command Toss, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Toss
    {
        /// <summary>
        /// A ball nobody rolls, in and out of the box: a GameObject made and let go of as its entity comes and goes, which
        /// PurrRunner's pool keeps for the next
        /// </summary>
        public bool on;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// Bonus.unity's entities, while a player has them: the match loads the scene, and Unity loads it with them. Twice:
    /// the scene again beside it, which Unity loads another of
    /// <para>Purr's command ShowBonus, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct ShowBonus
    {
        /// <summary>
        /// Bonus.unity's entities, while a player has them: the match loads the scene, and Unity loads it with them. Twice:
        /// the scene again beside it, which Unity loads another of
        /// </summary>
        public bool on;
        /// <summary>
        /// Bonus.unity's entities, while a player has them: the match loads the scene, and Unity loads it with them. Twice:
        /// the scene again beside it, which Unity loads another of
        /// </summary>
        public bool twice;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// Sent to a ball: PurrRunner.Send(new Paint { ... }, ballGameObject) in C#
    /// <para>Purr's command Paint, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Paint
    {
        /// <summary>Sent to a ball: PurrRunner.Send(new Paint { ... }, ballGameObject) in C#</summary>
        public global::UnityEngine.Color color;
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// A ball hitting the floor: C# hears it as local handlers do (PurrRunner.On, OnVerified, the ball's PurrEntity.On)
    /// <para>Purr's event Bounced, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public partial struct Bounced : global::PurrNet.Cheetah.IEvent
    {
        public float speed;
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // What reads each data struct from the schema's bytes (PurrTypes.Data)
    static unsafe class PurrGameData
    {
        internal static global::PurrNet.Cheetah.Game.Trail Read0(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Trail had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Trail.Value*)bytes;
            var into = had;
            into.length = v->length;
            into.tint = v->tint;
            return into;
        }

        internal static void Put0(in global::PurrNet.Cheetah.Game.Trail value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(float*)(into + 0) = value.length;
            *(global::UnityEngine.Color*)(into + 4) = value.tint;
        }

        internal static bool Same0(in global::PurrNet.Cheetah.Game.Trail a, in global::PurrNet.Cheetah.Game.Trail b)
        {
            if (!(a.length.Equals(b.length))) return false;
            if (!(a.tint.Equals(b.tint))) return false;
            return true;
        }

        internal static global::PurrNet.Cheetah.Game.Pin Read1(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Pin had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Pin.Value*)bytes;
            var into = had;
            into.label = v->label.Read(packet, into.label);
            into.at = v->at;
            return into;
        }

        internal static void Put1(in global::PurrNet.Cheetah.Game.Pin value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::PurrNet.Cheetah.Unity.PurrText*)(into + 0) = writer.Text(value.label);
            *(int*)(into + 8) = value.at;
        }

        internal static bool Same1(in global::PurrNet.Cheetah.Game.Pin a, in global::PurrNet.Cheetah.Game.Pin b)
        {
            if (!(global::PurrNet.Cheetah.Unity.PurrSame.Text(a.label, b.label))) return false;
            if (!(a.at.Equals(b.at))) return false;
            return true;
        }

        internal static global::PurrNet.Cheetah.Game.PlateCorner Read2(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.PlateCorner had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.PlateCorner.Value*)bytes;
            var into = had;
            into.position = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::UnityEngine.Vector3, global::Unity.Mathematics.float3>(v->position);
            into.uv = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::UnityEngine.Vector2, global::Unity.Mathematics.float2>(v->uv);
            return into;
        }

        internal static void Put2(in global::PurrNet.Cheetah.Game.PlateCorner value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::UnityEngine.Vector3*)(into + 0) = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::Unity.Mathematics.float3, global::UnityEngine.Vector3>(value.position);
            *(global::UnityEngine.Vector2*)(into + 12) = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::Unity.Mathematics.float2, global::UnityEngine.Vector2>(value.uv);
        }

        internal static bool Same2(in global::PurrNet.Cheetah.Game.PlateCorner a, in global::PurrNet.Cheetah.Game.PlateCorner b)
        {
            if (!(a.position.Equals(b.position))) return false;
            if (!(a.uv.Equals(b.uv))) return false;
            return true;
        }

        internal static global::PurrNet.Cheetah.Game.Main Read3(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Main had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Main*)bytes;
            var into = had;
            return into;
        }

        internal static global::PurrNet.Cheetah.Game.Spinner Read4(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Spinner had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Spinner.Value*)bytes;
            var into = had;
            into.speed = v->speed;
            into.badge = (char)v->badge;
            into.steps = global::PurrNet.Cheetah.Unity.PurrRead.List<float, float>(packet, runner, v->steps.handle, (e0, p0, r0) => e0, into.steps);
            return into;
        }

        internal static global::PurrNet.Cheetah.Game.Ball Read5(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Ball had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Ball.Value*)bytes;
            var into = had;
            into.velocity = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::UnityEngine.Vector3, global::Unity.Mathematics.float3>(v->velocity);
            into.color = v->color;
            into.seat = v->seat;
            into.bounces = v->bounces;
            into.trail = global::PurrNet.Cheetah.Authoring.PurrGameData.Read0((byte*)&v->trail, packet, runner, into.trail);
            return into;
        }

        internal static global::PurrNet.Cheetah.Game.Ball ReadLocal5(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Ball had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.BallLocal*)bytes;
            var into = had;
            into.heard = v->heard;
            into.badge = global::PurrNet.Cheetah.Unity.PurrRunner.UnityObject<global::UnityEngine.Mesh>(runner, *(ulong*)v->badge);
            into.badgeLook = global::PurrNet.Cheetah.Unity.PurrRunner.UnityObject<global::UnityEngine.Material>(runner, *(ulong*)v->badgeLook);
            into.chime = global::PurrNet.Cheetah.Unity.PurrRunner.UnityObject<global::UnityEngine.AudioClip>(runner, *(ulong*)v->chime);
            into.note = v->note.Read(packet, into.note);
            into.steps = global::PurrNet.Cheetah.Unity.PurrRead.List<int, int>(packet, runner, v->steps.handle, (e0, p0, r0) => e0, into.steps);
            into.best = (v->best[4] != 0 ? (int?)(*(int*)v->best) : null);
            into.noted = v->noted;
            return into;
        }

        internal static void PutLocal5(in global::PurrNet.Cheetah.Game.Ball value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(int*)(into + 0) = value.heard;
            *(ulong*)(into + 56) = writer.Object(56u, value.badge);
            *(ulong*)(into + 64) = writer.Object(64u, value.badgeLook);
            *(ulong*)(into + 72) = writer.Object(72u, value.chime);
            *(global::PurrNet.Cheetah.Unity.PurrText*)(into + 80) = writer.Text(value.note);
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 88) = writer.List<int>(value.steps);
            { if (value.best is int s0) { *(int*)(into + 96) = s0; (into + 96)[4] = 1; } else { for (var z0 = 0; z0 < 8; z0++) (into + 96)[z0] = 0; } }
            *(int*)(into + 104) = value.noted;
        }

        internal static string Changed5(in global::PurrNet.Cheetah.Game.Ball value, in global::PurrNet.Cheetah.Game.Ball now)
        {
            if (!(value.velocity.Equals(now.velocity))) return "velocity";
            if (!(value.color.Equals(now.color))) return "color";
            if (!(value.seat.Equals(now.seat))) return "seat";
            if (!(value.bounces.Equals(now.bounces))) return "bounces";
            if (!(global::PurrNet.Cheetah.Authoring.PurrGameData.Same0(value.trail, now.trail))) return "trail";
            return null;
        }

        internal static global::PurrNet.Cheetah.Game.Spark Read6(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Spark had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Spark.Value*)bytes;
            var into = had;
            into.heat = v->heat;
            into.label = v->label.Read(packet, into.label);
            into.beats = global::PurrNet.Cheetah.Unity.PurrRead.List<int, int>(packet, runner, v->beats.handle, (e0, p0, r0) => e0, into.beats);
            into.copied = v->copied;
            into.imageSize = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::UnityEngine.Vector2Int, global::Unity.Mathematics.int2>(v->imageSize);
            into.done = v->done;
            return into;
        }

        internal static void Put6(in global::PurrNet.Cheetah.Game.Spark value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(float*)(into + 0) = value.heat;
            *(global::PurrNet.Cheetah.Unity.PurrText*)(into + 8) = writer.Text(value.label);
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 16) = writer.List<int>(value.beats);
            *(int*)(into + 72) = value.copied;
            *(global::UnityEngine.Vector2Int*)(into + 76) = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::Unity.Mathematics.int2, global::UnityEngine.Vector2Int>(value.imageSize);
            *(bool*)(into + 84) = value.done;
        }

        internal static global::PurrNet.Cheetah.Game.Flame Read7(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Flame had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Flame.Value*)bytes;
            var into = had;
            into.size = v->size;
            return into;
        }

        internal static void Put7(in global::PurrNet.Cheetah.Game.Flame value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(float*)(into + 0) = value.size;
        }

        internal static global::PurrNet.Cheetah.Game.Extras Read8(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Extras had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Extras.Value*)bytes;
            var into = had;
            into.bonus = new global::PurrNet.Cheetah.Entity(v->bonus.birth, v->bonus.lineage);
            into.again = new global::PurrNet.Cheetah.Entity(v->again.birth, v->again.lineage);
            into.tossed = new global::PurrNet.Cheetah.Entity(v->tossed.birth, v->tossed.lineage);
            into.said = v->said.Read(packet, into.said);
            into.speakers = global::PurrNet.Cheetah.Unity.PurrRead.HashSet<uint, global::PurrNet.PlayerID>(packet, runner, v->speakers.handle, (e0, p0, r0) => global::PurrNet.Cheetah.Unity.PurrConvert.Player(e0, r0), into.speakers);
            into.board = global::PurrNet.Cheetah.Unity.PurrGameRead.Grid2<byte, byte>(packet, runner, v->board.handle, (e0, p0, r0) => e0, into.board);
            into.crowd = global::PurrNet.Cheetah.Unity.PurrRead.List<global::PurrNet.Cheetah.Unity.PurrEntityId, global::PurrNet.Cheetah.Entity>(packet, runner, v->crowd.handle, (e0, p0, r0) => new global::PurrNet.Cheetah.Entity(e0.birth, e0.lineage), into.crowd);
            into.lines = global::PurrNet.Cheetah.Unity.PurrRead.Texts(packet, v->lines.handle, into.lines);
            return into;
        }

        internal static global::PurrNet.Cheetah.Game.Notes Read9(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Notes had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Notes.Value*)bytes;
            var into = had;
            into.count = v->count;
            into.title = v->title.Read(packet, into.title);
            into.lines = global::PurrNet.Cheetah.Unity.PurrRead.Texts(packet, v->lines.handle, into.lines);
            into.pins = global::PurrNet.Cheetah.Unity.PurrRead.List<global::PurrNet.Cheetah.Authoring.Pin.Value, global::PurrNet.Cheetah.Game.Pin>(packet, runner, v->pins.handle, (e0, p0, r0, h0) => global::PurrNet.Cheetah.Authoring.PurrGameData.Read1((byte*)&e0, p0, r0, h0), into.pins);
            into.scores = global::PurrNet.Cheetah.Unity.PurrRead.Map<global::PurrNet.Cheetah.Unity.PurrText, int, string, int>(packet, runner, v->scores.handle, (k0, p0, r0, hk0) => k0.Read(p0, hk0), (e0, p0, r0, h0) => e0, into.scores);
            into.ids = global::PurrNet.Cheetah.Unity.PurrRead.HashSet<int, int>(packet, runner, v->ids.handle, (e0, p0, r0) => e0, into.ids);
            into.cells = global::PurrNet.Cheetah.Unity.PurrGameRead.Grid2<byte, byte>(packet, runner, v->cells.handle, (e0, p0, r0) => e0, into.cells);
            into.at = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::UnityEngine.Vector3, global::Unity.Mathematics.float3>(v->at);
            into.mood = v->mood;
            into.ball = new global::PurrNet.Cheetah.Entity(v->ball.birth, v->ball.lineage);
            into.pinned = global::PurrNet.Cheetah.Authoring.PurrGameData.Read1((byte*)&v->pinned, packet, runner, into.pinned);
            into.best = (v->best[4] != 0 ? (int?)(*(int*)v->best) : null);
            into.copied = v->copied;
            into.faceSize = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::UnityEngine.Vector2Int, global::Unity.Mathematics.int2>(v->faceSize);
            into.block = v->block;
            into.blocks = global::PurrNet.Cheetah.Unity.PurrGameRead.Grid2<global::PurrNet.Cheetah.Game.Voxel, global::PurrNet.Cheetah.Game.Voxel>(packet, runner, v->blocks.handle, (e0, p0, r0) => e0, into.blocks);
            into.stone = v->stone;
            into.lit = v->lit;
            into.drawnSize = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::UnityEngine.Vector2Int, global::Unity.Mathematics.int2>(v->drawnSize);
            into.keptSum = v->keptSum;
            into.leave = v->leave;
            return into;
        }

        internal static void Put9(in global::PurrNet.Cheetah.Game.Notes value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(int*)(into + 0) = value.count;
            *(global::PurrNet.Cheetah.Unity.PurrText*)(into + 8) = writer.Text(value.title);
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 16) = writer.Texts(value.lines);
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 24) = writer.List<global::PurrNet.Cheetah.Game.Pin, global::PurrNet.Cheetah.Authoring.Pin.Value>(value.pins, (e0, w0) => { var x0 = default(global::PurrNet.Cheetah.Authoring.Pin.Value); global::PurrNet.Cheetah.Authoring.PurrGameData.Put1(e0, (byte*)&x0, w0); return x0; });
            *(global::PurrNet.Cheetah.Unity.PurrMap*)(into + 32) = writer.Map<string, int, global::PurrNet.Cheetah.Unity.PurrText, int>(value.scores, (e0, w0) => { var x0 = default(global::PurrNet.Cheetah.Unity.PurrText); *(global::PurrNet.Cheetah.Unity.PurrText*)(byte*)&x0 = w0.Text(e0); return x0; }, (e0, w0) => { var x0 = default(int); *(int*)(byte*)&x0 = e0; return x0; });
            *(global::PurrNet.Cheetah.Unity.PurrMap*)(into + 64) = writer.Set<int, int>(value.ids, (e0, w0) => { var x0 = default(int); *(int*)(byte*)&x0 = e0; return x0; });
            *(global::PurrNet.Cheetah.Unity.PurrGrid*)(into + 96) = global::PurrNet.Cheetah.Unity.PurrGameWrite.Grid2<byte, byte>(writer, value.cells, (e0, w0) => { var x0 = default(byte); *(byte*)(byte*)&x0 = e0; return x0; });
            *(global::UnityEngine.Vector3*)(into + 104) = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::Unity.Mathematics.float3, global::UnityEngine.Vector3>(value.at);
            *(global::PurrNet.Cheetah.Game.Mood*)(into + 116) = (global::PurrNet.Cheetah.Game.Mood)value.mood;
            *(global::PurrNet.Cheetah.Unity.PurrEntityId*)(into + 120) = new global::PurrNet.Cheetah.Unity.PurrEntityId { birth = value.ball.birth, lineage = value.ball.lineage };
            global::PurrNet.Cheetah.Authoring.PurrGameData.Put1(value.pinned, (into + 136), writer);
            { if (value.best is int s0) { *(int*)(into + 152) = s0; (into + 152)[4] = 1; } else { for (var z0 = 0; z0 < 8; z0++) (into + 152)[z0] = 0; } }
            *(int*)(into + 208) = value.copied;
            *(global::UnityEngine.Vector2Int*)(into + 212) = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::Unity.Mathematics.int2, global::UnityEngine.Vector2Int>(value.faceSize);
            *(global::PurrNet.Cheetah.Game.Voxel*)(into + 220) = (global::PurrNet.Cheetah.Game.Voxel)value.block;
            *(global::PurrNet.Cheetah.Unity.PurrGrid*)(into + 224) = global::PurrNet.Cheetah.Unity.PurrGameWrite.Grid2<global::PurrNet.Cheetah.Game.Voxel, global::PurrNet.Cheetah.Game.Voxel>(writer, value.blocks, (e0, w0) => { var x0 = default(global::PurrNet.Cheetah.Game.Voxel); *(global::PurrNet.Cheetah.Game.Voxel*)(byte*)&x0 = (global::PurrNet.Cheetah.Game.Voxel)e0; return x0; });
            *(int*)(into + 232) = value.stone;
            *(bool*)(into + 288) = value.lit;
            *(global::UnityEngine.Vector2Int*)(into + 292) = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::Unity.Mathematics.int2, global::UnityEngine.Vector2Int>(value.drawnSize);
            *(int*)(into + 316) = value.keptSum;
            *(bool*)(into + 320) = value.leave;
        }

        internal static global::PurrNet.Cheetah.Game.Sparks Read10(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Sparks had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Sparks.Value*)bytes;
            var into = had;
            into.first = new global::PurrNet.Cheetah.LocalEntity(v->first.birth, v->first.lineage);
            into.lit = v->lit;
            return into;
        }

        internal static void Put10(in global::PurrNet.Cheetah.Game.Sparks value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::PurrNet.Cheetah.Unity.PurrLocalEntityId*)(into + 0) = new global::PurrNet.Cheetah.Unity.PurrLocalEntityId { birth = value.first.birth, lineage = value.first.lineage };
            *(int*)(into + 16) = value.lit;
        }

        internal static global::PurrNet.Cheetah.Game.Outdoors Read11(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Outdoors had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Outdoors.Value*)bytes;
            var into = had;
            into.glade = v->glade;
            into.gladeRoot = new global::PurrNet.Cheetah.LocalEntity(v->gladeRoot.birth, v->gladeRoot.lineage);
            into.lamp = v->lamp;
            into.lampRoot = new global::PurrNet.Cheetah.LocalEntity(v->lampRoot.birth, v->lampRoot.lineage);
            into.torch = v->torch;
            into.torchRoot = new global::PurrNet.Cheetah.LocalEntity(v->torchRoot.birth, v->torchRoot.lineage);
            return into;
        }

        internal static void Put11(in global::PurrNet.Cheetah.Game.Outdoors value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(bool*)(into + 0) = value.glade;
            *(global::PurrNet.Cheetah.Unity.PurrLocalEntityId*)(into + 8) = new global::PurrNet.Cheetah.Unity.PurrLocalEntityId { birth = value.gladeRoot.birth, lineage = value.gladeRoot.lineage };
            *(bool*)(into + 24) = value.lamp;
            *(global::PurrNet.Cheetah.Unity.PurrLocalEntityId*)(into + 32) = new global::PurrNet.Cheetah.Unity.PurrLocalEntityId { birth = value.lampRoot.birth, lineage = value.lampRoot.lineage };
            *(bool*)(into + 48) = value.torch;
            *(global::PurrNet.Cheetah.Unity.PurrLocalEntityId*)(into + 56) = new global::PurrNet.Cheetah.Unity.PurrLocalEntityId { birth = value.torchRoot.birth, lineage = value.torchRoot.lineage };
        }

        internal static global::PurrNet.Cheetah.Game.Tuning Read12(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Tuning had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Tuning.Value*)bytes;
            var into = had;
            into.speed = v->speed;
            into.greeting = v->greeting.Read(packet, into.greeting);
            into.steps = global::PurrNet.Cheetah.Unity.PurrRead.List<int, int>(packet, runner, v->steps.handle, (e0, p0, r0) => e0, into.steps);
            into.tint = v->tint;
            into.pin = global::PurrNet.Cheetah.Authoring.PurrGameData.Read1((byte*)&v->pin, packet, runner, into.pin);
            into.tuned = v->tuned;
            into.badgeSize = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::UnityEngine.Vector2Int, global::Unity.Mathematics.int2>(v->badgeSize);
            into.keptSum = v->keptSum;
            return into;
        }

        internal static void Put12(in global::PurrNet.Cheetah.Game.Tuning value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(float*)(into + 0) = value.speed;
            *(global::PurrNet.Cheetah.Unity.PurrText*)(into + 8) = writer.Text(value.greeting);
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 16) = writer.List<int>(value.steps);
            *(global::UnityEngine.Color*)(into + 24) = value.tint;
            global::PurrNet.Cheetah.Authoring.PurrGameData.Put1(value.pin, (into + 40), writer);
            *(int*)(into + 120) = value.tuned;
            *(global::UnityEngine.Vector2Int*)(into + 124) = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::Unity.Mathematics.int2, global::UnityEngine.Vector2Int>(value.badgeSize);
            *(int*)(into + 132) = value.keptSum;
        }

        internal static global::PurrNet.Cheetah.Game.Room Read13(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Room had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Room.Value*)bytes;
            var into = had;
            into.arrivals = v->arrivals;
            into.balls = global::PurrNet.Cheetah.Unity.PurrRead.Map<uint, global::PurrNet.Cheetah.Unity.PurrEntityId, global::PurrNet.PlayerID, global::PurrNet.Cheetah.Entity>(packet, runner, v->balls.handle, (k0, p0, r0) => global::PurrNet.Cheetah.Unity.PurrConvert.Player(k0, r0), (e0, p0, r0) => new global::PurrNet.Cheetah.Entity(e0.birth, e0.lineage), into.balls);
            return into;
        }

        internal static global::PurrNet.Cheetah.Game.Plates Read14(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Plates had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Plates.Value*)bytes;
            var into = had;
            into.corners = global::PurrNet.Cheetah.Unity.PurrRead.List<global::PurrNet.Cheetah.Authoring.PlateCorner.Value, global::PurrNet.Cheetah.Game.PlateCorner>(packet, runner, v->corners.handle, (e0, p0, r0, h0) => global::PurrNet.Cheetah.Authoring.PurrGameData.Read2((byte*)&e0, p0, r0, h0), into.corners);
            into.faces = global::PurrNet.Cheetah.Unity.PurrRead.List<int, int>(packet, runner, v->faces.handle, (e0, p0, r0) => e0, into.faces);
            return into;
        }

        internal static void Put14(in global::PurrNet.Cheetah.Game.Plates value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 0) = writer.List<global::PurrNet.Cheetah.Game.PlateCorner, global::PurrNet.Cheetah.Authoring.PlateCorner.Value>(value.corners, (e0, w0) => { var x0 = default(global::PurrNet.Cheetah.Authoring.PlateCorner.Value); global::PurrNet.Cheetah.Authoring.PurrGameData.Put2(e0, (byte*)&x0, w0); return x0; });
            *(global::PurrNet.Cheetah.Unity.PurrList*)(into + 8) = writer.List<int>(value.faces);
        }

        internal static global::PurrNet.Cheetah.Game.Badge Read15(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Badge had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Badge.Value*)bytes;
            var into = had;
            into.made = v->made;
            return into;
        }

        internal static void Put15(in global::PurrNet.Cheetah.Game.Badge value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(bool*)(into + 24) = value.made;
        }

        internal static global::PurrNet.Cheetah.Game.Depths Read16(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Depths had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Depths.Value*)bytes;
            var into = had;
            into.made = v->made;
            return into;
        }

        internal static void Put16(in global::PurrNet.Cheetah.Game.Depths value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(bool*)(into + 48) = value.made;
        }

        internal static global::PurrNet.Cheetah.Game.Roll Read17(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Roll had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Roll.Value*)bytes;
            var into = had;
            into.move = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::UnityEngine.Vector2, global::Unity.Mathematics.float2>(v->move);
            into.jump = v->jump;
            return into;
        }

        internal static void Put17(in global::PurrNet.Cheetah.Game.Roll value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::UnityEngine.Vector2*)(into + 0) = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::Unity.Mathematics.float2, global::UnityEngine.Vector2>(value.move);
            *(bool*)(into + 8) = value.jump;
        }

        internal static global::PurrNet.Cheetah.Game.Say Read18(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Say had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Say.Value*)bytes;
            var into = had;
            into.text = v->text.Read(packet, into.text);
            return into;
        }

        internal static global::PurrNet.Cheetah.Game.Crowd Read19(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Crowd had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Crowd.Value*)bytes;
            var into = had;
            into.count = v->count;
            return into;
        }

        internal static global::PurrNet.Cheetah.Game.Toss Read20(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Toss had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Toss.Value*)bytes;
            var into = had;
            into.on = v->on;
            return into;
        }

        internal static global::PurrNet.Cheetah.Game.ShowBonus Read21(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.ShowBonus had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.ShowBonus.Value*)bytes;
            var into = had;
            into.on = v->on;
            into.twice = v->twice;
            return into;
        }

        internal static global::PurrNet.Cheetah.Game.Paint Read22(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Paint had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Paint.Value*)bytes;
            var into = had;
            into.color = v->color;
            return into;
        }

        internal static global::PurrNet.Cheetah.Game.Bounced Read23(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, global::PurrNet.Cheetah.Game.Bounced had)
        {
            var v = (global::PurrNet.Cheetah.Authoring.Bounced.Value*)bytes;
            var into = had;
            into.speed = v->speed;
            return into;
        }

    }
}
