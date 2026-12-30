// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
#pragma warning disable
[assembly: global::UnityEngine.Scripting.AlwaysLinkAssembly]
namespace PurrNet.Cheetah.Game
{
    // What this game's C# was made from: a game of other types isn't read by it.
    public static class PurrGameSchema
    {
        public static string Hash => "7C4E0B9A31D5F862";
        public const string Game = "Bounce";
        public static readonly string[] Scenes = {  };
        public static readonly string[] Prefabs = { "Torch" };
    }

    // The game's components, singletons and events as the package's classes, for the runner to read their values into
    static unsafe class PurrGameTypes
    {
        [global::UnityEngine.RuntimeInitializeOnLoadMethod(global::UnityEngine.RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Register()
        {
            global::PurrNet.Cheetah.Unity.PurrTypes.Register(PurrGameSchema.Hash, "Owner", typeof(global::PurrNet.Cheetah.Authoring.Owner));
            global::PurrNet.Cheetah.Unity.PurrTypes.Register(PurrGameSchema.Hash, "Spinner", typeof(global::PurrNet.Cheetah.Authoring.Spinner));
            global::PurrNet.Cheetah.Unity.PurrTypes.Register(PurrGameSchema.Hash, "Ball", typeof(global::PurrNet.Cheetah.Authoring.Ball));
            global::PurrNet.Cheetah.Unity.PurrTypes.Register(PurrGameSchema.Hash, "Spark", typeof(global::PurrNet.Cheetah.Authoring.Spark));
            global::PurrNet.Cheetah.Unity.PurrTypes.Register(PurrGameSchema.Hash, "Flame", typeof(global::PurrNet.Cheetah.Authoring.Flame));
            global::PurrNet.Cheetah.Unity.PurrTypes.Register(PurrGameSchema.Hash, "Time", typeof(global::PurrNet.Cheetah.Authoring.Time), () => new global::PurrNet.Cheetah.Authoring.Time());
            global::PurrNet.Cheetah.Unity.PurrTypes.Register(PurrGameSchema.Hash, "Extras", typeof(global::PurrNet.Cheetah.Authoring.Extras), () => new global::PurrNet.Cheetah.Authoring.Extras());
            global::PurrNet.Cheetah.Unity.PurrTypes.Register(PurrGameSchema.Hash, "Room", typeof(global::PurrNet.Cheetah.Authoring.Room), () => new global::PurrNet.Cheetah.Authoring.Room());
            global::PurrNet.Cheetah.Unity.PurrTypes.Register(PurrGameSchema.Hash, "UnityEngine.LoadedScenes", typeof(global::PurrNet.Cheetah.Authoring.UnityEngine.LoadedScenes), () => new global::PurrNet.Cheetah.Authoring.UnityEngine.LoadedScenes());
            global::PurrNet.Cheetah.Unity.PurrTypes.Register(PurrGameSchema.Hash, "Bounced", typeof(global::PurrNet.Cheetah.Authoring.Bounced), () => new global::PurrNet.Cheetah.Authoring.Bounced());
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Trail>("Trail", global::PurrNet.Cheetah.Authoring.PurrGameData.Read0);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Pin>("Pin", global::PurrNet.Cheetah.Authoring.PurrGameData.Read1);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.PlateCorner>("PlateCorner", global::PurrNet.Cheetah.Authoring.PurrGameData.Read2);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Main>("Main", global::PurrNet.Cheetah.Authoring.PurrGameData.Read3);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Spinner>("Spinner", global::PurrNet.Cheetah.Authoring.PurrGameData.Read4);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Ball>("Ball", global::PurrNet.Cheetah.Authoring.PurrGameData.Read5, global::PurrNet.Cheetah.Authoring.PurrGameData.ReadLocal5);
            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Ball>(null, global::PurrNet.Cheetah.Authoring.PurrGameData.PutLocal5, global::PurrNet.Cheetah.Authoring.PurrGameData.Changed5);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Spark>("Spark", global::PurrNet.Cheetah.Authoring.PurrGameData.Read6);
            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Spark>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put6, null, null);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Flame>("Flame", global::PurrNet.Cheetah.Authoring.PurrGameData.Read7);
            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Flame>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put7, null, null);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Extras>("Extras", global::PurrNet.Cheetah.Authoring.PurrGameData.Read8);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Notes>("Notes", global::PurrNet.Cheetah.Authoring.PurrGameData.Read9);
            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Notes>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put9, null, null);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Sparks>("Sparks", global::PurrNet.Cheetah.Authoring.PurrGameData.Read10);
            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Sparks>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put10, null, null);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Outdoors>("Outdoors", global::PurrNet.Cheetah.Authoring.PurrGameData.Read11);
            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Outdoors>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put11, null, null);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Tuning>("Tuning", global::PurrNet.Cheetah.Authoring.PurrGameData.Read12);
            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Tuning>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put12, null, null);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Room>("Room", global::PurrNet.Cheetah.Authoring.PurrGameData.Read13);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Plates>("Plates", global::PurrNet.Cheetah.Authoring.PurrGameData.Read14);
            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Plates>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put14, null, null);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Badge>("Badge", global::PurrNet.Cheetah.Authoring.PurrGameData.Read15);
            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Badge>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put15, null, null);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Depths>("Depths", global::PurrNet.Cheetah.Authoring.PurrGameData.Read16);
            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Depths>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put16, null, null);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Roll>("Roll", global::PurrNet.Cheetah.Authoring.PurrGameData.Read17);
            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Roll>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put17, null, null);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Say>("Say", global::PurrNet.Cheetah.Authoring.PurrGameData.Read18);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Crowd>("Crowd", global::PurrNet.Cheetah.Authoring.PurrGameData.Read19);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Toss>("Toss", global::PurrNet.Cheetah.Authoring.PurrGameData.Read20);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.ShowBonus>("ShowBonus", global::PurrNet.Cheetah.Authoring.PurrGameData.Read21);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Paint>("Paint", global::PurrNet.Cheetah.Authoring.PurrGameData.Read22);
            global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Bounced>("Bounced", global::PurrNet.Cheetah.Authoring.PurrGameData.Read23);
        }
    }
}
namespace PurrNet.Cheetah.Game
{
    public enum Prediction : int
    {
        Rollback = 0,
        Delay = 1,
        Owned = 2,
    }
}
namespace PurrNet.Cheetah.Game
{
    public enum IOError : int
    {
        None = 0,
        NotFound = 1,
        AlreadyExists = 2,
        AccessDenied = 3,
        InvalidPath = 4,
        NotDirectory = 5,
        DirectoryNotEmpty = 6,
        OutOfSpace = 7,
        StorageUnavailable = 8,
        InvalidData = 9,
        Failed = 10,
    }
}
namespace PurrNet.Cheetah.Game
{
    public enum Anchor : int
    {
        UpperLeft = 0,
        UpperCenter = 1,
        UpperRight = 2,
        MiddleLeft = 3,
        MiddleCenter = 4,
        MiddleRight = 5,
        LowerLeft = 6,
        LowerCenter = 7,
        LowerRight = 8,
    }
}
namespace PurrNet.Cheetah.Game
{
    public enum Filter : int
    {
        Point = 0,
        Bilinear = 1,
    }
}
namespace PurrNet.Cheetah.Game
{
    public enum Blend : int
    {
        Alpha = 0,
        Add = 1,
        Multiply = 2,
        Replace = 3,
    }
}
namespace PurrNet.Cheetah.Game
{
    public enum StencilTest : int
    {
        Always = 0,
        Never = 1,
        Less = 2,
        Equal = 3,
        LessEqual = 4,
        Greater = 5,
        NotEqual = 6,
        GreaterEqual = 7,
    }
}
namespace PurrNet.Cheetah.Game
{
    public enum StencilOp : int
    {
        Keep = 0,
        Replace = 1,
        Increment = 2,
        Decrement = 3,
        Zero = 4,
        Invert = 5,
    }
}
namespace PurrNet.Cheetah.Game
{
    public enum SessionState : int
    {
        Offline = 0,
        Connecting = 1,
        Connected = 2,
    }
}
namespace PurrNet.Cheetah.Game
{
    public enum DisconnectReason : int
    {
        Left = 0,
        TimedOut = 1,
        Refused = 2,
        ServerLeft = 3,
        Failed = 4,
        Ended = 5,
        Kicked = 6,
        Banned = 7,
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// This machine's alone, which a script writes whole (WriteTests: PurrRunner.Set), every kind of value a field holds,
    /// and Noting copies what Purr's views read of it: the count doubled, the texture's size, a voxel of the byte grid
    /// <para>Purr's enum Mood, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public enum Mood : int
    {
        /// <summary>
        /// This machine's alone, which a script writes whole (WriteTests: PurrRunner.Set), every kind of value a field holds,
        /// and Noting copies what Purr's views read of it: the count doubled, the texture's size, a voxel of the byte grid
        /// </summary>
        Calm = 0,
        /// <summary>
        /// This machine's alone, which a script writes whole (WriteTests: PurrRunner.Set), every kind of value a field holds,
        /// and Noting copies what Purr's views read of it: the count doubled, the texture's size, a voxel of the byte grid
        /// </summary>
        Keen = 1,
    }
}
namespace PurrNet.Cheetah.Game
{
    /// <summary>
    /// Stored as a byte, as a grid of a lot of them is (WriteTests: a script's Grid2&lt;Voxel&gt;)
    /// <para>Purr's enum Voxel, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public enum Voxel : byte
    {
        /// <summary>Stored as a byte, as a grid of a lot of them is (WriteTests: a script's Grid2&lt;Voxel&gt;)</summary>
        Air = 0,
        /// <summary>Stored as a byte, as a grid of a lot of them is (WriteTests: a script's Grid2&lt;Voxel&gt;)</summary>
        Stone = 1,
        /// <summary>Stored as a byte, as a grid of a lot of them is (WriteTests: a script's Grid2&lt;Voxel&gt;)</summary>
        Water = 2,
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct Vertex, as Unity code has it
    [global::System.Serializable]
    public unsafe partial struct Vertex
    {
        public global::UnityEngine.Vector2 position;
        public global::UnityEngine.Vector2 uv;
        public global::UnityEngine.Color color;

        public static Vertex From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, Vertex had = default)
        {
            var s = had;
            s.position = v.position;
            s.uv = v.uv;
            s.color = v.color;
            return s;
        }

        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.position = position;
            v.uv = uv;
            v.color = color;
            return v;
        }

        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::UnityEngine.Vector2*)(into + 0) = this.position;
            *(global::UnityEngine.Vector2*)(into + 8) = this.uv;
            *(global::UnityEngine.Color*)(into + 16) = this.color;
        }

        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            var v = new Value();
            PutLocal((byte*)&v, writer);
            return v;
        }

        // Purr's struct Vertex, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Vertex")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 32)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::UnityEngine.Vector2 position;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public global::UnityEngine.Vector2 uv;
            [global::System.Runtime.InteropServices.FieldOffset(16)] public global::UnityEngine.Color color;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct Vertex3, as Unity code has it
    [global::System.Serializable]
    public unsafe partial struct Vertex3
    {
        public global::UnityEngine.Vector3 position;
        public global::UnityEngine.Vector2 uv;
        public global::UnityEngine.Color color;

        public static Vertex3 From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, Vertex3 had = default)
        {
            var s = had;
            s.position = v.position;
            s.uv = v.uv;
            s.color = v.color;
            return s;
        }

        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.position = position;
            v.uv = uv;
            v.color = color;
            return v;
        }

        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::UnityEngine.Vector3*)(into + 0) = this.position;
            *(global::UnityEngine.Vector2*)(into + 12) = this.uv;
            *(global::UnityEngine.Color*)(into + 20) = this.color;
        }

        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            var v = new Value();
            PutLocal((byte*)&v, writer);
            return v;
        }

        // Purr's struct Vertex3, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Vertex3")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 36)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::UnityEngine.Vector3 position;
            [global::System.Runtime.InteropServices.FieldOffset(12)] public global::UnityEngine.Vector2 uv;
            [global::System.Runtime.InteropServices.FieldOffset(20)] public global::UnityEngine.Color color;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct Shape, as Unity code has it
    [global::System.Serializable]
    public unsafe partial struct Shape
    {
        public global::UnityEngine.Vector2 center;
        public global::UnityEngine.Vector2 size;
        public float rotation;
        public float radius;
        public bool ellipse;
        public global::UnityEngine.Color color;
        public global::UnityEngine.Color color2;
        public float outline;
        public global::UnityEngine.Color outlineColor;
        public float soft;

        public static Shape From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, Shape had = default)
        {
            var s = had;
            s.center = v.center;
            s.size = v.size;
            s.rotation = v.rotation;
            s.radius = v.radius;
            s.ellipse = v.ellipse;
            s.color = v.color;
            s.color2 = v.color2;
            s.outline = v.outline;
            s.outlineColor = v.outlineColor;
            s.soft = v.soft;
            return s;
        }

        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.center = center;
            v.size = size;
            v.rotation = rotation;
            v.radius = radius;
            v.ellipse = ellipse;
            v.color = color;
            v.color2 = color2;
            v.outline = outline;
            v.outlineColor = outlineColor;
            v.soft = soft;
            return v;
        }

        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::UnityEngine.Vector2*)(into + 0) = this.center;
            *(global::UnityEngine.Vector2*)(into + 8) = this.size;
            *(float*)(into + 16) = this.rotation;
            *(float*)(into + 20) = this.radius;
            *(bool*)(into + 24) = this.ellipse;
            *(global::UnityEngine.Color*)(into + 28) = this.color;
            *(global::UnityEngine.Color*)(into + 44) = this.color2;
            *(float*)(into + 60) = this.outline;
            *(global::UnityEngine.Color*)(into + 64) = this.outlineColor;
            *(float*)(into + 80) = this.soft;
        }

        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            var v = new Value();
            PutLocal((byte*)&v, writer);
            return v;
        }

        // Purr's struct Shape, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Shape")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 84)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::UnityEngine.Vector2 center;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public global::UnityEngine.Vector2 size;
            [global::System.Runtime.InteropServices.FieldOffset(16)] public float rotation;
            [global::System.Runtime.InteropServices.FieldOffset(20)] public float radius;
            [global::System.Runtime.InteropServices.FieldOffset(24)] public bool ellipse;
            [global::System.Runtime.InteropServices.FieldOffset(28)] public global::UnityEngine.Color color;
            [global::System.Runtime.InteropServices.FieldOffset(44)] public global::UnityEngine.Color color2;
            [global::System.Runtime.InteropServices.FieldOffset(60)] public float outline;
            [global::System.Runtime.InteropServices.FieldOffset(64)] public global::UnityEngine.Color outlineColor;
            [global::System.Runtime.InteropServices.FieldOffset(80)] public float soft;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct GUITheme, as Unity code has it
    [global::System.Serializable]
    public unsafe partial struct GUITheme
    {
        public global::UnityEngine.Color text;
        public global::UnityEngine.Color panel;
        public global::UnityEngine.Color control;
        public global::UnityEngine.Color hot;
        public global::UnityEngine.Color pressed;
        public global::UnityEngine.Color field;
        public global::UnityEngine.Color fieldHot;
        public global::UnityEngine.Color accent;
        public float radius;
        public global::UnityEngine.Color border;
        public float borderWidth;
        public float shading;
        public global::UnityEngine.Color shadow;
        public float shadowSize;
        public float transition;
        public float textSize;
        public float padding;
        public float spacing;

        public static GUITheme From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, GUITheme had = default)
        {
            var s = had;
            s.text = v.text;
            s.panel = v.panel;
            s.control = v.control;
            s.hot = v.hot;
            s.pressed = v.pressed;
            s.field = v.field;
            s.fieldHot = v.fieldHot;
            s.accent = v.accent;
            s.radius = v.radius;
            s.border = v.border;
            s.borderWidth = v.borderWidth;
            s.shading = v.shading;
            s.shadow = v.shadow;
            s.shadowSize = v.shadowSize;
            s.transition = v.transition;
            s.textSize = v.textSize;
            s.padding = v.padding;
            s.spacing = v.spacing;
            return s;
        }

        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.text = text;
            v.panel = panel;
            v.control = control;
            v.hot = hot;
            v.pressed = pressed;
            v.field = field;
            v.fieldHot = fieldHot;
            v.accent = accent;
            v.radius = radius;
            v.border = border;
            v.borderWidth = borderWidth;
            v.shading = shading;
            v.shadow = shadow;
            v.shadowSize = shadowSize;
            v.transition = transition;
            v.textSize = textSize;
            v.padding = padding;
            v.spacing = spacing;
            return v;
        }

        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::UnityEngine.Color*)(into + 0) = this.text;
            *(global::UnityEngine.Color*)(into + 16) = this.panel;
            *(global::UnityEngine.Color*)(into + 32) = this.control;
            *(global::UnityEngine.Color*)(into + 48) = this.hot;
            *(global::UnityEngine.Color*)(into + 64) = this.pressed;
            *(global::UnityEngine.Color*)(into + 80) = this.field;
            *(global::UnityEngine.Color*)(into + 96) = this.fieldHot;
            *(global::UnityEngine.Color*)(into + 112) = this.accent;
            *(float*)(into + 128) = this.radius;
            *(global::UnityEngine.Color*)(into + 132) = this.border;
            *(float*)(into + 148) = this.borderWidth;
            *(float*)(into + 152) = this.shading;
            *(global::UnityEngine.Color*)(into + 156) = this.shadow;
            *(float*)(into + 172) = this.shadowSize;
            *(float*)(into + 176) = this.transition;
            *(float*)(into + 180) = this.textSize;
            *(float*)(into + 184) = this.padding;
            *(float*)(into + 188) = this.spacing;
        }

        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            var v = new Value();
            PutLocal((byte*)&v, writer);
            return v;
        }

        // Purr's struct GUITheme, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("GUITheme")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 200)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::UnityEngine.Color text;
            [global::System.Runtime.InteropServices.FieldOffset(16)] public global::UnityEngine.Color panel;
            [global::System.Runtime.InteropServices.FieldOffset(32)] public global::UnityEngine.Color control;
            [global::System.Runtime.InteropServices.FieldOffset(48)] public global::UnityEngine.Color hot;
            [global::System.Runtime.InteropServices.FieldOffset(64)] public global::UnityEngine.Color pressed;
            [global::System.Runtime.InteropServices.FieldOffset(80)] public global::UnityEngine.Color field;
            [global::System.Runtime.InteropServices.FieldOffset(96)] public global::UnityEngine.Color fieldHot;
            [global::System.Runtime.InteropServices.FieldOffset(112)] public global::UnityEngine.Color accent;
            [global::System.Runtime.InteropServices.FieldOffset(128)] public float radius;
            [global::System.Runtime.InteropServices.FieldOffset(132)] public global::UnityEngine.Color border;
            [global::System.Runtime.InteropServices.FieldOffset(148)] public float borderWidth;
            [global::System.Runtime.InteropServices.FieldOffset(152)] public float shading;
            [global::System.Runtime.InteropServices.FieldOffset(156)] public global::UnityEngine.Color shadow;
            [global::System.Runtime.InteropServices.FieldOffset(172)] public float shadowSize;
            [global::System.Runtime.InteropServices.FieldOffset(176)] public float transition;
            [global::System.Runtime.InteropServices.FieldOffset(180)] public float textSize;
            [global::System.Runtime.InteropServices.FieldOffset(184)] public float padding;
            [global::System.Runtime.InteropServices.FieldOffset(188)] public float spacing;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct GUIControl, as Unity code has it
    [global::System.Serializable]
    public unsafe partial struct GUIControl
    {
        public bool hovered;
        public bool pressed;
        public bool focused;
        public bool clicked;
        public bool down;
        public bool up;
        public bool cancelled;
        public global::UnityEngine.Vector2 position;
        public float hover;
        public float press;
        public float focus;

        public static GUIControl From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, GUIControl had = default)
        {
            var s = had;
            s.hovered = v.hovered;
            s.pressed = v.pressed;
            s.focused = v.focused;
            s.clicked = v.clicked;
            s.down = v.down;
            s.up = v.up;
            s.cancelled = v.cancelled;
            s.position = v.position;
            s.hover = v.hover;
            s.press = v.press;
            s.focus = v.focus;
            return s;
        }

        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.hovered = hovered;
            v.pressed = pressed;
            v.focused = focused;
            v.clicked = clicked;
            v.down = down;
            v.up = up;
            v.cancelled = cancelled;
            v.position = position;
            v.hover = hover;
            v.press = press;
            v.focus = focus;
            return v;
        }

        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(bool*)(into + 0) = this.hovered;
            *(bool*)(into + 1) = this.pressed;
            *(bool*)(into + 2) = this.focused;
            *(bool*)(into + 3) = this.clicked;
            *(bool*)(into + 4) = this.down;
            *(bool*)(into + 5) = this.up;
            *(bool*)(into + 6) = this.cancelled;
            *(global::UnityEngine.Vector2*)(into + 8) = this.position;
            *(float*)(into + 16) = this.hover;
            *(float*)(into + 20) = this.press;
            *(float*)(into + 24) = this.focus;
        }

        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            var v = new Value();
            PutLocal((byte*)&v, writer);
            return v;
        }

        // Purr's struct GUIControl, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("GUIControl")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 28)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public bool hovered;
            [global::System.Runtime.InteropServices.FieldOffset(1)] public bool pressed;
            [global::System.Runtime.InteropServices.FieldOffset(2)] public bool focused;
            [global::System.Runtime.InteropServices.FieldOffset(3)] public bool clicked;
            [global::System.Runtime.InteropServices.FieldOffset(4)] public bool down;
            [global::System.Runtime.InteropServices.FieldOffset(5)] public bool up;
            [global::System.Runtime.InteropServices.FieldOffset(6)] public bool cancelled;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public global::UnityEngine.Vector2 position;
            [global::System.Runtime.InteropServices.FieldOffset(16)] public float hover;
            [global::System.Runtime.InteropServices.FieldOffset(20)] public float press;
            [global::System.Runtime.InteropServices.FieldOffset(24)] public float focus;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct Trail, as Unity code has it
    /// <summary>
    /// A ball's trail, which a prefab sets in Unity's inspector as any struct field
    /// <para>Purr's struct Trail, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::System.Serializable]
    public unsafe partial struct Trail
    {
        public float length;
        public global::UnityEngine.Color tint;

        public static Trail From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, Trail had = default)
        {
            var s = had;
            s.length = v.length;
            s.tint = v.tint;
            return s;
        }

        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.length = length;
            v.tint = tint;
            return v;
        }

        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(float*)(into + 0) = this.length;
            *(global::UnityEngine.Color*)(into + 4) = this.tint;
        }

        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            var v = new Value();
            PutLocal((byte*)&v, writer);
            return v;
        }

        // Purr's struct Trail, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Trail")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 20)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public float length;
            [global::System.Runtime.InteropServices.FieldOffset(4)] public global::UnityEngine.Color tint;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct Pin, as Unity code has it
    /// <summary>
    /// <para>Purr's struct Pin, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::System.Serializable]
    public unsafe partial struct Pin
    {
        public string label;
        public int at;

        public static Pin From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, Pin had = default)
        {
            var s = had;
            s.label = v.label.Read(packet, s.label);
            s.at = v.at;
            return s;
        }

        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.label = writer.Text(label);
            v.at = at;
            return v;
        }

        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::PurrNet.Cheetah.Unity.PurrText*)(into + 0) = writer.Text(this.label);
            *(int*)(into + 8) = this.at;
        }

        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            var v = new Value();
            PutLocal((byte*)&v, writer);
            return v;
        }

        // Purr's struct Pin, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Pin")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 16)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::PurrNet.Cheetah.Unity.PurrText label;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public int at;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct PlateCorner, as Unity code has it
    /// <summary>
    /// <para>Purr's struct PlateCorner, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::System.Serializable]
    public unsafe partial struct PlateCorner
    {
        public global::UnityEngine.Vector3 position;
        public global::UnityEngine.Vector2 uv;

        public static PlateCorner From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, PlateCorner had = default)
        {
            var s = had;
            s.position = v.position;
            s.uv = v.uv;
            return s;
        }

        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.position = position;
            v.uv = uv;
            return v;
        }

        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::UnityEngine.Vector3*)(into + 0) = this.position;
            *(global::UnityEngine.Vector2*)(into + 12) = this.uv;
        }

        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            var v = new Value();
            PutLocal((byte*)&v, writer);
            return v;
        }

        // Purr's struct PlateCorner, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("PlateCorner")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 20)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::UnityEngine.Vector3 position;
            [global::System.Runtime.InteropServices.FieldOffset(12)] public global::UnityEngine.Vector2 uv;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct int?, as Unity code has it
    [global::System.Serializable]
    public unsafe partial struct intOptional
    {
        public int value;
        public bool ok;

        public static intOptional From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, intOptional had = default)
        {
            var s = had;
            s.value = v.value;
            s.ok = v.ok;
            return s;
        }

        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.value = value;
            v.ok = ok;
            return v;
        }

        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(int*)(into + 0) = this.value;
            *(bool*)(into + 4) = this.ok;
        }

        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            var v = new Value();
            PutLocal((byte*)&v, writer);
            return v;
        }

        // Purr's struct int?, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("int?")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 8)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public int value;
            [global::System.Runtime.InteropServices.FieldOffset(4)] public bool ok;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's component Main
    [global::PurrNet.Cheetah.Unity.PurrType("Main")]
    [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 1)]
    public unsafe partial struct Main
    {
    }
}
namespace PurrNet.Cheetah.Authoring.UnityEngine
{
    // Purr's component UnityEngine.Source
    [global::PurrNet.Cheetah.Unity.PurrType("UnityEngine.Source")]
    [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 8)]
    public unsafe partial struct Source
    {
        [global::System.Runtime.InteropServices.FieldOffset(0)] public int asset;
        [global::System.Runtime.InteropServices.FieldOffset(4)] public int node;
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's component Transform
    [global::PurrNet.Cheetah.Unity.PurrType("Transform")]
    [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 40)]
    public unsafe partial struct Transform
    {
        [global::System.Runtime.InteropServices.FieldOffset(0)] public global::UnityEngine.Vector3 localPosition;
        [global::System.Runtime.InteropServices.FieldOffset(12)] public global::UnityEngine.Quaternion localRotation;
        [global::System.Runtime.InteropServices.FieldOffset(28)] public global::UnityEngine.Vector3 localScale;
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct purr_local_prefab_scene
    [global::PurrNet.Cheetah.Unity.PurrType("purr_local_prefab_scene")]
    [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 1)]
    public unsafe partial struct purr_local_prefab_scene
    {
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's singleton Time, as Purr's views see it this frame: PurrRunner.Get (PurrSingleton)
    public sealed partial class Time : global::PurrNet.Cheetah.Unity.PurrSingleton
    {
        public float dt;
        public int tick;
        public float t;
        public int tickRate;

        public override string PurrName => "Time";

        protected override unsafe void ReadLive(byte* values, byte* locals, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.dt = v.dt;
            this.tick = v.tick;
            this.t = v.t;
            this.tickRate = v.tickRate;
        }

        // Purr's singleton Time, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Time")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 16)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public float dt;
            [global::System.Runtime.InteropServices.FieldOffset(4)] public int tick;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public float t;
            [global::System.Runtime.InteropServices.FieldOffset(12)] public int tickRate;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct Session, as Unity code has it
    [global::System.Serializable]
    public unsafe partial struct Session
    {
        public global::PurrNet.Cheetah.Game.SessionState state;
        [global::System.NonSerialized] public global::PurrNet.PlayerID player;
        public int ping;
        public bool server;
        public bool open;

        public static Session From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, Session had = default)
        {
            var s = had;
            s.state = v.state;
            s.player = global::PurrNet.Cheetah.Unity.PurrConvert.Player(v.player, runner);
            s.ping = v.ping;
            s.server = v.server;
            s.open = v.open;
            return s;
        }

        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.state = state;
            v.player = global::PurrNet.Cheetah.Unity.PurrConvert.Place(player);
            v.ping = ping;
            v.server = server;
            v.open = open;
            return v;
        }

        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::PurrNet.Cheetah.Game.SessionState*)(into + 0) = this.state;
            *(uint*)(into + 4) = global::PurrNet.Cheetah.Unity.PurrConvert.Place(this.player);
            *(int*)(into + 8) = this.ping;
            *(bool*)(into + 12) = this.server;
            *(bool*)(into + 13) = this.open;
        }

        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            var v = new Value();
            PutLocal((byte*)&v, writer);
            return v;
        }

        // Purr's struct Session, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Session")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 16)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::PurrNet.Cheetah.Game.SessionState state;
            [global::System.Runtime.InteropServices.FieldOffset(4)] public uint player;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public int ping;
            [global::System.Runtime.InteropServices.FieldOffset(12)] public bool server;
            [global::System.Runtime.InteropServices.FieldOffset(13)] public bool open;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's singleton Extras, as Purr's views see it this frame: PurrRunner.Get (PurrSingleton)
    /// <summary>
    /// <para>Purr's singleton Extras, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public sealed partial class Extras : global::PurrNet.Cheetah.Unity.PurrSingleton
    {
        public global::UnityEngine.GameObject bonus;
        /// <summary>Bonus, twice</summary>
        public global::UnityEngine.GameObject again;
        public global::UnityEngine.GameObject tossed;
        public string said;
        /// <summary>Who's said something</summary>
        public global::PurrNet.Cheetah.Unity.PurrSet<global::PurrNet.PlayerID> speakers;
        /// <summary>A cell for each line said</summary>
        public global::PurrNet.Cheetah.Unity.PurrGrid2<byte> board;
        /// <summary>Crowd's balls</summary>
        public global::System.Collections.Generic.List<global::UnityEngine.GameObject> crowd;
        /// <summary>Every line said, in order</summary>
        public global::System.Collections.Generic.List<string> lines;

        public override string PurrName => "Extras";

        protected override unsafe void ReadLive(byte* values, byte* locals, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.bonus = runner.GameObjectOf(v.bonus);
            this.again = runner.GameObjectOf(v.again);
            this.tossed = runner.GameObjectOf(v.tossed);
            this.said = v.said.Read(packet, this.said);
            this.speakers = global::PurrNet.Cheetah.Unity.PurrRead.Set<uint, global::PurrNet.PlayerID>(packet, runner, v.speakers.handle, (e0, p0, r0) => global::PurrNet.Cheetah.Unity.PurrConvert.Player(e0, r0), this.speakers);
            this.board = global::PurrNet.Cheetah.Unity.PurrRead.Grid2<byte, byte>(packet, runner, v.board.handle, (e0, p0, r0) => e0, this.board);
            this.crowd = global::PurrNet.Cheetah.Unity.PurrRead.List<global::PurrNet.Cheetah.Unity.PurrEntityId, global::UnityEngine.GameObject>(packet, runner, v.crowd.handle, (e0, p0, r0) => r0.GameObjectOf(e0), this.crowd);
            this.lines = global::PurrNet.Cheetah.Unity.PurrRead.Texts(packet, v.lines.handle, this.lines);
        }

        // Purr's singleton Extras, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Extras")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 112)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::PurrNet.Cheetah.Unity.PurrEntityId bonus;
            [global::System.Runtime.InteropServices.FieldOffset(16)] public global::PurrNet.Cheetah.Unity.PurrEntityId again;
            [global::System.Runtime.InteropServices.FieldOffset(32)] public global::PurrNet.Cheetah.Unity.PurrEntityId tossed;
            [global::System.Runtime.InteropServices.FieldOffset(48)] public global::PurrNet.Cheetah.Unity.PurrText said;
            [global::System.Runtime.InteropServices.FieldOffset(56)] public global::PurrNet.Cheetah.Unity.PurrMap speakers;
            [global::System.Runtime.InteropServices.FieldOffset(88)] public global::PurrNet.Cheetah.Unity.PurrGrid board;
            [global::System.Runtime.InteropServices.FieldOffset(96)] public global::PurrNet.Cheetah.Unity.PurrList crowd;
            [global::System.Runtime.InteropServices.FieldOffset(104)] public global::PurrNet.Cheetah.Unity.PurrList lines;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's singleton Room, as Purr's views see it this frame: PurrRunner.Get (PurrSingleton)
    /// <summary>
    /// <para>Purr's singleton Room, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public sealed partial class Room : global::PurrNet.Cheetah.Unity.PurrSingleton
    {
        public int arrivals;
        public global::System.Collections.Generic.Dictionary<global::PurrNet.PlayerID, global::UnityEngine.GameObject> balls;

        public override string PurrName => "Room";

        protected override unsafe void ReadLive(byte* values, byte* locals, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.arrivals = v.arrivals;
            this.balls = global::PurrNet.Cheetah.Unity.PurrRead.Map<uint, global::PurrNet.Cheetah.Unity.PurrEntityId, global::PurrNet.PlayerID, global::UnityEngine.GameObject>(packet, runner, v.balls.handle, (k0, p0, r0) => global::PurrNet.Cheetah.Unity.PurrConvert.Player(k0, r0), (e0, p0, r0) => r0.GameObjectOf(e0), this.balls);
        }

        // Purr's singleton Room, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Room")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 40)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public int arrivals;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public global::PurrNet.Cheetah.Unity.PurrMap balls;
        }
    }
}
namespace PurrNet.Cheetah.Authoring.UnityEngine
{
    // Purr's singleton UnityEngine.LoadedScenes, as Purr's views see it this frame: PurrRunner.Get (PurrSingleton)
    public sealed partial class LoadedScenes : global::PurrNet.Cheetah.Unity.PurrSingleton
    {
        public global::System.Collections.Generic.Dictionary<int, global::UnityEngine.GameObject> loaded;
        public global::PurrNet.PlayerID opener;
        public bool heard;
        public bool opened;

        public override string PurrName => "UnityEngine.LoadedScenes";

        protected override unsafe void ReadLive(byte* values, byte* locals, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.loaded = global::PurrNet.Cheetah.Unity.PurrRead.Map<int, global::PurrNet.Cheetah.Unity.PurrEntityId, int, global::UnityEngine.GameObject>(packet, runner, v.loaded.handle, (k0, p0, r0) => k0, (e0, p0, r0) => r0.GameObjectOf(e0), this.loaded);
            this.opener = global::PurrNet.Cheetah.Unity.PurrConvert.Player(v.opener, runner);
            this.heard = v.heard;
            this.opened = v.opened;
        }

        // Purr's singleton UnityEngine.LoadedScenes, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("UnityEngine.LoadedScenes")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 40)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::PurrNet.Cheetah.Unity.PurrMap loaded;
            [global::System.Runtime.InteropServices.FieldOffset(32)] public uint opener;
            [global::System.Runtime.InteropServices.FieldOffset(36)] public bool heard;
            [global::System.Runtime.InteropServices.FieldOffset(37)] public bool opened;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's singleton purr_command_state
    [global::PurrNet.Cheetah.Unity.PurrType("purr_command_state")]
    [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 32)]
    public unsafe partial struct purr_command_state
    {
        [global::System.Runtime.InteropServices.FieldOffset(0)] public int seq0;
        [global::System.Runtime.InteropServices.FieldOffset(4)] public int seq1;
        [global::System.Runtime.InteropServices.FieldOffset(8)] public int seq2;
        [global::System.Runtime.InteropServices.FieldOffset(12)] public int seq3;
        [global::System.Runtime.InteropServices.FieldOffset(16)] public int seq4;
        [global::System.Runtime.InteropServices.FieldOffset(20)] public int seq5;
        [global::System.Runtime.InteropServices.FieldOffset(24)] public int seq6;
        [global::System.Runtime.InteropServices.FieldOffset(28)] public int seq7;
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's local Ball's local fields
    [global::PurrNet.Cheetah.Unity.PurrType("Ball", true)]
    [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 112)]
    public unsafe partial struct BallLocal
    {
        [global::System.Runtime.InteropServices.FieldOffset(0)] public int heard;
        [global::System.Runtime.InteropServices.FieldOffset(56)] public fixed byte badge[8]; // UnityEngine.Mesh: its bytes
        [global::System.Runtime.InteropServices.FieldOffset(64)] public fixed byte badgeLook[8]; // UnityEngine.Material: its bytes
        [global::System.Runtime.InteropServices.FieldOffset(72)] public fixed byte chime[8]; // UnityEngine.AudioClip: its bytes
        [global::System.Runtime.InteropServices.FieldOffset(80)] public global::PurrNet.Cheetah.Unity.PurrText note;
        [global::System.Runtime.InteropServices.FieldOffset(88)] public global::PurrNet.Cheetah.Unity.PurrList steps;
        [global::System.Runtime.InteropServices.FieldOffset(96)] public fixed byte best[8]; // int?: its bytes
        [global::System.Runtime.InteropServices.FieldOffset(104)] public int noted;
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's struct Roll, as Unity code has it
    /// <summary>
    /// <para>Purr's struct Roll, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    [global::System.Serializable]
    public unsafe partial struct Roll
    {
        public global::UnityEngine.Vector2 move;
        public bool jump;

        public static Roll From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, Roll had = default)
        {
            var s = had;
            s.move = v.move;
            s.jump = v.jump;
            return s;
        }

        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.move = move;
            v.jump = jump;
            return v;
        }

        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            *(global::UnityEngine.Vector2*)(into + 0) = this.move;
            *(bool*)(into + 8) = this.jump;
        }

        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)
        {
            var v = new Value();
            PutLocal((byte*)&v, writer);
            return v;
        }

        // Purr's struct Roll, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Roll")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 12)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::UnityEngine.Vector2 move;
            [global::System.Runtime.InteropServices.FieldOffset(8)] public bool jump;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's command Say: PurrRunner.Send sends it, as local code's Send does (PurrCommand)
    /// <summary>
    /// A line from Unity's UI, which the match keeps for everyone: PurrRunner.Get&lt;Extras&gt;().said in C#
    /// <para>Purr's command Say, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public sealed partial class Say : global::PurrNet.Cheetah.Unity.PurrCommand
    {
        /// <summary>A line from Unity's UI, which the match keeps for everyone: PurrRunner.Get&lt;Extras&gt;().said in C#</summary>
        public string text = "";

        public override string PurrName => "Say";

        protected override void Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.text = writer.Text(this.text);
            writer.Value(v);
        }

        // Purr's command Say, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Say")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 8)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::PurrNet.Cheetah.Unity.PurrText text;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's command Crowd: PurrRunner.Send sends it, as local code's Send does (PurrCommand)
    /// <summary>
    /// Balls nobody rolls, as many as asked for: what a busy match costs Unity each frame (ScaleTests)
    /// <para>Purr's command Crowd, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public sealed partial class Crowd : global::PurrNet.Cheetah.Unity.PurrCommand
    {
        /// <summary>Balls nobody rolls, as many as asked for: what a busy match costs Unity each frame (ScaleTests)</summary>
        public int count = 0;

        public override string PurrName => "Crowd";

        protected override void Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.count = this.count;
            writer.Value(v);
        }

        // Purr's command Crowd, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Crowd")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 4)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public int count;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's command Toss: PurrRunner.Send sends it, as local code's Send does (PurrCommand)
    /// <summary>
    /// A ball nobody rolls, in and out of the box: a GameObject made and let go of as its entity comes and goes, which
    /// PurrRunner's pool keeps for the next
    /// <para>Purr's command Toss, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public sealed partial class Toss : global::PurrNet.Cheetah.Unity.PurrCommand
    {
        /// <summary>
        /// A ball nobody rolls, in and out of the box: a GameObject made and let go of as its entity comes and goes, which
        /// PurrRunner's pool keeps for the next
        /// </summary>
        public bool on = false;

        public override string PurrName => "Toss";

        protected override void Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.on = this.on;
            writer.Value(v);
        }

        // Purr's command Toss, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Toss")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 1)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public bool on;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's command ShowBonus: PurrRunner.Send sends it, as local code's Send does (PurrCommand)
    /// <summary>
    /// Bonus.unity's entities, while a player has them: the match loads the scene, and Unity loads it with them. Twice:
    /// the scene again beside it, which Unity loads another of
    /// <para>Purr's command ShowBonus, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public sealed partial class ShowBonus : global::PurrNet.Cheetah.Unity.PurrCommand
    {
        /// <summary>
        /// Bonus.unity's entities, while a player has them: the match loads the scene, and Unity loads it with them. Twice:
        /// the scene again beside it, which Unity loads another of
        /// </summary>
        public bool on = false;
        /// <summary>
        /// Bonus.unity's entities, while a player has them: the match loads the scene, and Unity loads it with them. Twice:
        /// the scene again beside it, which Unity loads another of
        /// </summary>
        public bool twice = false;

        public override string PurrName => "ShowBonus";

        protected override void Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.on = this.on;
            v.twice = this.twice;
            writer.Value(v);
        }

        // Purr's command ShowBonus, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("ShowBonus")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 2)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public bool on;
            [global::System.Runtime.InteropServices.FieldOffset(1)] public bool twice;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's command Paint: PurrRunner.Send sends it, as local code's Send does (PurrCommand)
    /// <summary>
    /// Sent to a ball: PurrRunner.Send(new Paint { ... }, ballGameObject) in C#
    /// <para>Purr's command Paint, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public sealed partial class Paint : global::PurrNet.Cheetah.Unity.PurrCommand
    {
        /// <summary>Sent to a ball: PurrRunner.Send(new Paint { ... }, ballGameObject) in C#</summary>
        public global::UnityEngine.Color color = new global::UnityEngine.Color(0f, 0f, 0f, 0f);

        public override string PurrName => "Paint";

        protected override void Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.color = this.color;
            writer.Value(v);
        }

        // Purr's command Paint, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Paint")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 16)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public global::UnityEngine.Color color;
        }
    }
}
namespace PurrNet.Cheetah.Authoring.UnityEngine
{
    // Purr's command UnityEngine.OpenScene: PurrRunner.Send sends it, as local code's Send does (PurrCommand)
    public sealed partial class OpenScene : global::PurrNet.Cheetah.Unity.PurrCommand
    {
        public int asset = 0;
        public bool only = false;

        public override string PurrName => "UnityEngine.OpenScene";

        protected override void Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)
        {
            var v = new Value();
            v.asset = this.asset;
            v.only = this.only;
            writer.Value(v);
        }

        // Purr's command UnityEngine.OpenScene, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("UnityEngine.OpenScene")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 8)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public int asset;
            [global::System.Runtime.InteropServices.FieldOffset(4)] public bool only;
        }
    }
}
namespace PurrNet.Cheetah.Authoring
{
    // Purr's event Bounced, as this machine's local handlers hear it: PurrEvents.Subscribe, a component's Subscribe (PurrEvent)
    /// <summary>
    /// A ball hitting the floor: C# hears it as local handlers do (PurrRunner.On, OnVerified, the ball's PurrEntity.On)
    /// <para>Purr's event Bounced, declared in Assets/Purr/Bounce.purr.</para>
    /// </summary>
    public sealed partial class Bounced : global::PurrNet.Cheetah.Unity.PurrEvent, global::PurrNet.Cheetah.IEvent
    {
        public float speed;

        public override string PurrName => "Bounced";

        protected override unsafe void ReadLive(byte* values, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)
        {
            var v = *(Value*)values;
            this.speed = v.speed;
        }

        // Purr's event Bounced, as the game's C lays it out
        [global::PurrNet.Cheetah.Unity.PurrType("Bounced")]
        [global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = 4)]
        public unsafe partial struct Value
        {
            [global::System.Runtime.InteropServices.FieldOffset(0)] public float speed;
        }
    }
}
