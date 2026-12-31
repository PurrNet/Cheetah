// PurrNet.Cheetah API for Godot 4 .NET (C#): what is Godot's own. What Unity's has too is one file for both, under the
// names those have in Unity's package (compiler/csharp/Analyzer/build.mjs).
// Compiled by Godot .NET projects via addons/purr/csharp/PurrNet.Cheetah.Godot.props and by purr-cs --host godot.
// Simulated methods lower to Purr at build time; plain C# ([View], [On<T>, Local], _Process, UI buttons) calls
// PurrGodotBridge against the /root/Purr autoload.

using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.CompilerServices;
using System.Threading.Tasks;
using Godot;

namespace PurrNet.Cheetah
{
    // ---- Core value types ----

    [Serializable]
    public readonly struct PlayerID : IEquatable<PlayerID>
    {
        readonly ulong _id;
        public ulong Id => _id;
        public PlayerID(ulong id) => _id = id;
        public bool Equals(PlayerID other) => _id == other._id;
        public override bool Equals(object obj) => obj is PlayerID other && Equals(other);
        public override int GetHashCode() => _id.GetHashCode();
        public override string ToString() => _id == 0 ? "None" : _id.ToString();
        public static bool operator ==(PlayerID a, PlayerID b) => a._id == b._id;
        public static bool operator !=(PlayerID a, PlayerID b) => a._id != b._id;
    }

    public struct Owner : IComponent
    {
        public PlayerID player;
    }

    /// <summary>Why this machine is no longer in a match.</summary>
    public enum DisconnectReason
    {
        /// <summary>This machine left.</summary>
        Left = 0,
        /// <summary>The host stopped answering, or never did.</summary>
        TimedOut = 1,
        /// <summary>The host runs another build of the game. The message says what differs.</summary>
        WrongBuild = 2,
        /// <summary>The host's machine left, which ended the match.</summary>
        ServerLeft = 3,
        /// <summary>The match couldn't start or be found, like when the port is in use or the room code is wrong.</summary>
        Failed = 4,
        /// <summary>The match ended.</summary>
        Ended = 5,
        /// <summary>The host kicked this player.</summary>
        Kicked = 6,
        /// <summary>The host banned this player until the match ends.</summary>
        Banned = 7,
        /// <summary>The match is full.</summary>
        Full = 8,
        /// <summary>The host closed the match to new players.</summary>
        Closed = 9,
        /// <summary>The game's MatchAuthenticator refused this player.</summary>
        Denied = 10,
    }

    // ---- Built-in Events ----

    public static partial class Events
    {
        public struct EarlySpawned : IEvent { }
        public struct Spawned : IEvent { }
        public struct Destroyed : IEvent { }
        public struct Shown : IEvent { }
        public struct Hidden : IEvent { }
        public struct PlayerJoined : IEvent
        {
            public PlayerID Player;
            /// <summary>Whether they were in this match before. False for somebody new, even one given the number of a player who left.</summary>
            public bool Rejoined;
        }
        public struct PlayerLeft : IEvent { public PlayerID Player; }

        /// <summary>This machine left a match, was removed from it, or couldn't join it. Only sent on this machine.</summary>
        public struct Disconnected : IEvent
        {
            public DisconnectReason Reason;
            /// <summary>Why, in words to show the player. "" if there is nothing to add.</summary>
            public string Message;
        }

        /// <summary>
        /// Two bodies started touching, or one entered an area. Sent to both, once for each pair of their shapes. Like
        /// <c>body_entered</c>, in the match.
        /// </summary>
        public struct Touched : IEvent
        {
            /// <summary>The other body or area.</summary>
            public Node3D Other;
            /// <summary>Whether one of the two is an area.</summary>
            public bool Trigger;
        }

        /// <summary>Two bodies stopped touching, or one left an area. Like <c>body_exited</c>, in the match.</summary>
        public struct Parted : IEvent
        {
            /// <summary>The other body or area, or null if it was destroyed.</summary>
            public Node3D Other;
            /// <summary>Whether one of the two is an area.</summary>
            public bool Trigger;
        }

        /// <summary>
        /// Two bodies hit each other faster than 1 meter per second. Sent to both every tick they keep hitting that fast.
        /// </summary>
        public struct Hit : IEvent
        {
            /// <summary>The other body.</summary>
            public Node3D Other;
            /// <summary>Where they hit, in the world.</summary>
            public Vector3 Point;
            /// <summary>The direction this body was pushed.</summary>
            public Vector3 Normal;
            /// <summary>How fast they approached each other, in meters per second.</summary>
            public float Speed;
        }

        /// <summary>
        /// Two bodies started touching, or one entered an area. Sent to both, once for each pair of their shapes. Like
        /// <c>body_entered</c>, in the match.
        /// </summary>
        public struct Touched2D : IEvent
        {
            /// <summary>The other body or area.</summary>
            public Node2D Other;
            /// <summary>Whether one of the two is an area.</summary>
            public bool Trigger;
        }

        /// <summary>Two bodies stopped touching, or one left an area. Like <c>body_exited</c>, in the match.</summary>
        public struct Parted2D : IEvent
        {
            /// <summary>The other body or area, or null if it was destroyed.</summary>
            public Node2D Other;
            /// <summary>Whether one of the two is an area.</summary>
            public bool Trigger;
        }

        /// <summary>
        /// Two bodies hit each other faster than 100 pixels per second. Sent to both every tick they keep hitting that fast.
        /// </summary>
        public struct Hit2D : IEvent
        {
            /// <summary>The other body.</summary>
            public Node2D Other;
            /// <summary>Where they hit, in the world.</summary>
            public Vector2 Point;
            /// <summary>The direction from this body to the other.</summary>
            public Vector2 Normal;
            /// <summary>How fast they approached each other, in pixels per second.</summary>
            public float Speed;
        }

        public struct JointBroke : IEvent
        {
            public Joint3D Joint;
            public Node3D Other;
            public Vector3 Force;
            public Vector3 Torque;
        }

        /// <summary>The path of this node's <see cref="PurrNavigationAgent3D"/> changed: it was given somewhere to go, or strayed from the way there. Like <c>path_changed</c>, in the match.</summary>
        public struct PathChanged : IEvent { }

        /// <summary>This node's <see cref="PurrNavigationAgent3D"/> came near enough to a corner of its path to go for the next. Like <c>waypoint_reached</c>, in the match.</summary>
        public struct WaypointReached : IEvent
        {
            /// <summary>The corner, on the ground.</summary>
            public Vector3 Position;
            /// <summary>Whether a <see cref="NavigationLink3D"/> begins there.</summary>
            public NavigationPathQueryResult3D.PathSegmentType Type;
            /// <summary>That link, or the node that <c>Navigation.SetLinks</c> gave it. Null where none begins.</summary>
            public Node3D Owner;
            /// <summary>Where it goes onto that link. Only there where one begins.</summary>
            public Vector3 LinkEntryPosition;
            /// <summary>...and where that leads.</summary>
            public Vector3 LinkExitPosition;
        }

        /// <summary>This node's <see cref="PurrNavigationAgent3D"/> came to where a <see cref="NavigationLink3D"/> on its path begins, and goes over it from here. Its own code may
        /// take it across another way, such as by a leap. Like <c>link_reached</c>, in the match.</summary>
        public struct LinkReached : IEvent
        {
            /// <summary>Where it is on its path: where the link begins, on the ground.</summary>
            public Vector3 Position;
            /// <summary>Always <c>Link</c>.</summary>
            public NavigationPathQueryResult3D.PathSegmentType Type;
            /// <summary>The link, or the node that <c>Navigation.SetLinks</c> gave it.</summary>
            public Node3D Owner;
            /// <summary>Where it goes onto the link: its start, or its end for who goes over it backwards.</summary>
            public Vector3 LinkEntryPosition;
            /// <summary>...and where that leads.</summary>
            public Vector3 LinkExitPosition;
        }

        /// <summary>This node came as near to the target of its <see cref="PurrNavigationAgent3D"/> as <c>TargetDesiredDistance</c>. Like <c>target_reached</c>, in the match.</summary>
        public struct TargetReached : IEvent { }

        /// <summary>This node came to the target of its <see cref="PurrNavigationAgent3D"/>, or as near as can be walked. Like <c>navigation_finished</c>, in the match.</summary>
        public struct NavigationFinished : IEvent { }

        /// <summary>How the node of a <see cref="PurrNavigationAgent3D"/> is to go this tick to hit no other agent, once code has set the agent's <c>Velocity</c>.
        /// What hears it moves the node, in the same tick. Like <c>velocity_computed</c>, in the match.</summary>
        public struct VelocityComputed : IEvent
        {
            /// <summary>The velocity to move by. With <c>AvoidanceEnabled</c> off, the one that was set.</summary>
            public Vector3 SafeVelocity;
        }
    }

    namespace Builtins
    {
        public struct Transform : IComponent
        {
            public Vector3 localPosition;
            public Quaternion localRotation;
            public Vector3 localScale;
            public Vector3 position;
        }
    }

    // ---- The match's clock, which plain C# reads too, and Session ----

    public static partial class Match
    {
        /// <summary>The tick's length in seconds, scaled by <see cref="TimeScale"/>. In fixed-step code, the fixed step's full length.</summary>
        public static float DeltaTime => PurrGodotBridge.DeltaTime();
        /// <summary>The length of a tick and fixed step in seconds, without <see cref="TimeScale"/>.</summary>
        public static float FixedDeltaTime => PurrGodotBridge.FixedDeltaTime();
        /// <summary>Seconds since the match started, scaled by <see cref="TimeScale"/>.</summary>
        public static float Time => PurrGodotBridge.Time();
        /// <summary>
        /// The match's time in seconds since it last changed scene (<c>ChangeSceneToFile</c>, <c>ChangeSceneToPacked</c>,
        /// <c>ReloadCurrentScene</c> in simulated code), and since it started before the first change. Unity's
        /// <c>Time.timeSinceLevelLoad</c>, in the match's time.
        /// </summary>
        public static float TimeSinceLevelLoad => PurrGodotBridge.TimeSinceLevelLoad();
        /// <summary>The match's time at the last fixed step in seconds.</summary>
        public static float FixedTime => PurrGodotBridge.FixedTime();
        /// <summary>The tick's length in seconds, not scaled.</summary>
        public static float UnscaledDeltaTime => PurrGodotBridge.UnscaledDeltaTime();
        /// <summary>Seconds since the match started, not scaled.</summary>
        public static float UnscaledTime => PurrGodotBridge.UnscaledTime();
        /// <summary>The match's time scale: 0 pauses, 1 is full speed. Only simulated code can set it.</summary>
        public static float TimeScale
        {
            get => PurrGodotBridge.TimeScale();
            set => throw new InvalidOperationException("Match.TimeScale can only be set in simulated code ([Simulate], [On<T>] or [Command]).");
        }
        /// <summary>The current tick number, counting from 0.</summary>
        public static int Tick => PurrGodotBridge.Tick();
        /// <summary>The length of a tick in seconds.</summary>
        public static float Dt => PurrGodotBridge.Dt();
        /// <summary>Seconds since the match started.</summary>
        public static float T => PurrGodotBridge.T();
    }

    /// <summary>How a call of <c>Session.JoinAsync</c>, <c>OpenAsync</c> or <c>ConnectToAsync</c> went.</summary>
    public readonly struct SessionResult
    {
        /// <summary>Whether this machine is in the match, or others can join the one it opened.</summary>
        public bool Ok { get; }
        /// <summary>Why it failed. <c>Left</c> if another <c>Session</c> call took its place.</summary>
        public DisconnectReason Reason { get; }
        /// <summary>Why it failed, in words to show the player. "" if there is nothing to add.</summary>
        public string Message { get; }
        /// <summary>The code others join the match with. "" for a match without one.</summary>
        public string Room { get; }

        internal SessionResult(bool ok, DisconnectReason reason, string message, string room)
        {
            Ok = ok;
            Reason = reason;
            Message = message;
            Room = room;
        }
    }

    /// <summary>The state of time travel and replay (<see cref="Session.Travel"/>).</summary>
    public struct TravelInfo
    {
        public int State;
        public int First;
        public int Kept;
        public int Last;
        public int Shown;
        public int TickRate;
        public bool Paused;
        public bool Replaying;
        public bool Playing;
        public int Checked;
        public int Differs;
        public int Unreadable;
        public int OtherBuild;
        public bool Background;
        public int Followed;
        public string Hash;
        public string Expected;
        public string Got;
        public string Why;
        public string Refused;
        public int FieldsReset;
        public int EntitiesDropped;
        public int TasksDropped;
    }

    public static class Session
    {
        public static string Room => PurrGodotBridge.SessionRoom();
        /// <summary>
        /// Where the match's Consensus room is, like "france", for everyone in it. "" in any other match, and in none. After
        /// a join it can take a moment to be known.
        /// </summary>
        public static string Region => PurrGodotBridge.SessionRegion();
        /// <summary>Starts a match of this machine's own, leaving any current one. <c>Open</c> lets others join it.</summary>
        public static bool Start() => Start("");
        public static bool Start(string scene) => PurrGodotBridge.SessionRequest(1, scene: scene);
        public static bool Join(string code) => Join(code, "");
        public static bool Join(string code, string scene) => PurrGodotBridge.SessionRequest(2, code, scene: scene);
        public static bool ConnectTo(string address, int port = 7777, string scene = "") => PurrGodotBridge.SessionRequest(3, address, port, scene: scene);
        /// <summary>Leaves this match. This machine is then in none, until <c>Start</c>, <c>Open</c> or a join.</summary>
        public static bool Leave() => PurrGodotBridge.SessionRequest(4);
        /// <summary>
        /// Lets others join this match, and starts one first if this machine is in none. <c>code</c> is a room code of your
        /// own instead of a random one: 6 letters and digits, without I, O, 0 and 1. If another room has it, the room doesn't
        /// open and <c>Disconnected</c> says so.
        /// <code>Session.Open(code: "K7QF2M");</code>
        /// </summary>
        public static bool Open(int port = 0, string code = "", string scene = "") => PurrGodotBridge.SessionRequest(5, code, port, scene: scene);
        public static bool Close() => PurrGodotBridge.SessionRequest(6);
        public static bool Kick(PlayerID player, string message = "") => PurrGodotBridge.SessionRequest(7, message, (int)player.Id);
        public static bool KickAll(string message = "") => PurrGodotBridge.SessionRequest(8, message);
        public static bool End() => PurrGodotBridge.SessionRequest(9);
        public static bool Ban(PlayerID player, string message = "") => PurrGodotBridge.SessionRequest(13, message, (int)player.Id);
        public static bool Unban(PlayerID player) => PurrGodotBridge.SessionRequest(14, "", (int)player.Id);

        /// <summary>
        /// Joins the room with this code, like <c>Join</c>, and tells you how it went. A join that fails returns a result with
        /// <c>Ok</c> false and why in <c>Message</c>: it never throws. <c>Disconnected</c> is raised for it too.
        /// <code>var result = await Session.JoinAsync(code);
        /// if (!result.Ok) status.Text = result.Message;</code>
        /// </summary>
        public static Task<SessionResult> JoinAsync(string code) => JoinAsync(code, "");
        public static Task<SessionResult> JoinAsync(string code, string scene) => PurrGodotBridge.SessionRequestAsync(2, code, scene: scene);

        /// <summary>
        /// Lets others join this match, like <c>Open</c>, and returns once they can, with the code in <c>Room</c>.
        /// </summary>
        public static Task<SessionResult> OpenAsync(int port = 0, string code = "", string scene = "") => PurrGodotBridge.SessionRequestAsync(5, code, port, scene: scene);

        /// <summary>
        /// Connects directly to a match, like <c>ConnectTo</c>, and tells you how it went, like <c>JoinAsync</c>.
        /// </summary>
        public static Task<SessionResult> ConnectToAsync(string address, int port = 7777, string scene = "") => PurrGodotBridge.SessionRequestAsync(3, address, port, scene: scene);

        /// <summary>
        /// Every player in the match, this machine's included. Empty when this machine is in no match.
        /// </summary>
        public static IReadOnlyList<PlayerID> Players => PurrGodotBridge.SessionPlayers();

        /// <summary>
        /// Raised once this machine is in a match, the one its start flags start included. <c>Players</c> already has everyone
        /// in it. Remove the handler (<c>-=</c>) in <c>_ExitTree</c>.
        /// </summary>
        public static event Action Connected
        {
            add { PurrGodotBridge.SessionConnected += value; PurrGodotBridge.HearSession("Connected"); }
            remove => PurrGodotBridge.SessionConnected -= value;
        }

        /// <summary>
        /// Raised when this machine leaves a match, is removed from it, or can't join it. The message is "" if there is
        /// nothing to add. Use it from plain code like a menu, and remove the handler (<c>-=</c>) in <c>_ExitTree</c>.
        /// <code>Session.Disconnected += (reason, message) =&gt; { if (reason == DisconnectReason.Denied) why.Text = message; };</code>
        /// </summary>
        public static event Action<DisconnectReason, string> Disconnected
        {
            add { PurrGodotBridge.SessionDisconnected += value; PurrGodotBridge.HearSession("Disconnected"); }
            remove => PurrGodotBridge.SessionDisconnected -= value;
        }

        /// <summary>
        /// Raised when <c>Room</c> changes: with the code once others can join, and with "" once they can't.
        /// Remove the handler (<c>-=</c>) in <c>_ExitTree</c>.
        /// <code>Session.RoomChanged += room =&gt; code.Text = room;</code>
        /// </summary>
        public static event Action<string> RoomChanged
        {
            add { PurrGodotBridge.SessionRoomChanged += value; PurrGodotBridge.HearSession("RoomChanged"); }
            remove => PurrGodotBridge.SessionRoomChanged -= value;
        }

        /// <summary>
        /// Raised when another player joins the match this machine is in. Those who were there before this machine are in
        /// <c>Players</c> once <c>Connected</c> is raised. Remove the handler (<c>-=</c>) in <c>_ExitTree</c>.
        /// </summary>
        public static event Action<PlayerID> PlayerJoined
        {
            add { PurrGodotBridge.SessionPlayerJoined += value; PurrGodotBridge.HearSession("PlayerJoined"); }
            remove => PurrGodotBridge.SessionPlayerJoined -= value;
        }

        /// <summary>
        /// Raised when another player leaves the match this machine is in. Remove the handler (<c>-=</c>) in <c>_ExitTree</c>.
        /// </summary>
        public static event Action<PlayerID> PlayerLeft
        {
            add { PurrGodotBridge.SessionPlayerLeft += value; PurrGodotBridge.HearSession("PlayerLeft"); }
            remove => PurrGodotBridge.SessionPlayerLeft -= value;
        }

        /// <summary>
        /// Raised when another machine takes over the match, as its host left: true if it's this one. A Consensus room has no
        /// host, so it's never raised in one. Remove the handler (<c>-=</c>) in <c>_ExitTree</c>.
        /// </summary>
        public static event Action<bool> HostChanged
        {
            add { PurrGodotBridge.SessionHostChanged += value; PurrGodotBridge.HearSession("HostChanged"); }
            remove => PurrGodotBridge.SessionHostChanged -= value;
        }

        /// <summary>
        /// Sends a packet to every other player's machine that subscribes to <typeparamref name="T"/>. Packets aren't part of
        /// the match and can get lost: use a command for anything the match must know. A packet holds up to 512 bytes, and a
        /// machine sends each type up to 60 times a second. Returns false if it can't be sent, with a warning that says why.
        /// <code>Session.SendPacket(new VoiceFrame { Sequence = next++, Data = encoded });</code>
        /// </summary>
        public static bool SendPacket<T>(T packet) where T : struct, IPacket => Packets.SendAll(packet);

        /// <summary>
        /// Sends a packet to one player, if their machine subscribes to <typeparamref name="T"/>.
        /// </summary>
        public static bool SendPacket<T>(T packet, PlayerID player) where T : struct, IPacket => Packets.SendTo(packet, player);

        /// <summary>
        /// Sends a packet to these players, like a team. An empty list sends it to nobody.
        /// </summary>
        public static bool SendPacket<T>(T packet, IReadOnlyList<PlayerID> players) where T : struct, IPacket => Packets.SendTo(packet, players);

        /// <summary>
        /// Calls <paramref name="handler"/> with each <typeparamref name="T"/> another player sends to this machine, and who
        /// sent it. Subscribe in <c>_EnterTree</c> and unsubscribe in <c>_ExitTree</c>. It keeps working in the next match.
        /// <code>Session.Subscribe&lt;VoiceFrame&gt;((sender, frame) =&gt; Play(sender, frame.Data));</code>
        /// </summary>
        public static void Subscribe<T>(Action<PlayerID, T> handler) where T : struct, IPacket => Packets.Subscribe(handler);

        /// <summary>Stops calling <paramref name="handler"/> for <typeparamref name="T"/>.</summary>
        public static void Unsubscribe<T>(Action<PlayerID, T> handler) where T : struct, IPacket => Packets.Unsubscribe(handler);

        /// <summary>
        /// Sets this player's input: the struct your simulated code reads as <c>in Aim aim</c>. The last value set is what
        /// every tick sends, so set it each frame, in <c>_Process</c>. A bool that was true in any frame since the last tick
        /// is true in the next one, so a short press is never lost. An <c>[Accumulate]</c> field is added to what was set of
        /// it since the last tick, so give it this frame's alone. Set before the match runs, the input is kept and used once
        /// it starts, with nothing in its <c>[Accumulate]</c> fields. Returns false, with the reason in the Output panel, if
        /// <typeparamref name="T"/> isn't this game's input.
        /// </summary>
        public static bool SetInput<T>(T input) where T : struct, IInput => PurrGodotBridge.SetInput(input);

        /// <summary>
        /// How softly objects move to their right place after a wrong prediction. 1 adapts to the player's ping, 2 takes
        /// twice as long, 0 jumps at once. Changes only what this machine shows. Starts as Project Settings &gt; Cheetah
        /// &gt; Correction Smoothing.
        /// </summary>
        public static float CorrectionSmoothing
        {
            get => PurrGodotBridge.CorrectionSmoothing;
            set => PurrGodotBridge.CorrectionSmoothing = value;
        }

        /// <summary>
        /// How this machine joins a Consensus match that's under way, over the game's <c>lateJoiners</c> setting, or null
        /// for that. It applies to the next join, so a game can always check its ranked matches and never those among
        /// friends.
        /// </summary>
        public static LateJoiners? LateJoiners
        {
            get => PurrGodotBridge.LateJoiners;
            set => PurrGodotBridge.LateJoiners = value;
        }

        /// <summary>
        /// With <c>LateJoiners.Checked</c>, how many seconds this machine may take to play the match from its start before
        /// it takes a player's copy instead: 1 to 3600, 20 unless you set it. Set <c>LateJoiners</c> to <c>Checked</c>
        /// first: the others have no limit.
        /// </summary>
        public static int LateJoinLimit
        {
            get => PurrGodotBridge.LateJoinLimit;
            set => PurrGodotBridge.LateJoinLimit = value;
        }

        /// <summary>
        /// How far this machine is on its way into the match, from 0 to 1, for a loading bar: 1 once it's in, and 0
        /// outside a match. It never goes back during a join.
        /// </summary>
        public static float JoinProgress => PurrGodotBridge.JoinProgress;

        /// <summary>
        /// Runs the simulation on its own thread, so a slow tick doesn't hold up the frame. What you see is one frame
        /// later, or more while ticks are slow. Starts as Project Settings &gt; Cheetah &gt; Separate Thread.
        /// </summary>
        public static bool SeparateThread
        {
            get => PurrGodotBridge.SeparateThread;
            set => PurrGodotBridge.SeparateThread = value;
        }

        public static void SetDesyncCheck(bool on) => PurrGodotBridge.SetDesyncCheck(on);
        public static byte[] SaveCheckpoint() => PurrGodotBridge.SaveCheckpoint();
        public static bool LoadCheckpoint(byte[] bytes) => PurrGodotBridge.LoadCheckpoint(bytes);
        public static void SetTimeTravel(float seconds) => PurrGodotBridge.SetTimeTravel(seconds);
        public static bool Pause() => PurrGodotBridge.Pause();
        public static bool Resume() => PurrGodotBridge.Resume();
        public static bool Step() => PurrGodotBridge.Step();
        public static bool ShowTick(int tick) => PurrGodotBridge.ShowTick(tick);
        public static bool ContinueFromHere() => PurrGodotBridge.ContinueFromHere();
        public static byte[] Recording() => PurrGodotBridge.Recording();
        public static bool SaveRecording(string path) => PurrGodotBridge.SaveRecording(path);
        public static bool Replay(byte[] bytes) => PurrGodotBridge.Replay(bytes);
        public static void EndReplay() => PurrGodotBridge.EndReplay();
        public static TravelInfo Travel() => PurrGodotBridge.Travel();
        public static byte[] InspectPacket() => PurrGodotBridge.InspectPacket();
    }

    public static class Simulated
    {
        public static PhysicsDirectSpaceState3D Rewind3D() => throw PlainCSharp.Simulated("Simulated.Rewind3D");
        public static PhysicsDirectSpaceState2D Rewind2D() => throw PlainCSharp.Simulated("Simulated.Rewind2D");
    }

    // ---- Deterministic Math, Random, Debug, Wait ----

    // What computes in plain C# too. Every other member, which only simulated code can call, is in
    // PurrNet.Cheetah.Builtins.g.cs
    public static partial class Math
    {
        public const float PI = 3.1415927f;
        public static float Sin(float x) => (float)System.Math.Sin(x);
        public static float Cos(float x) => (float)System.Math.Cos(x);
        public static float Tan(float x) => (float)System.Math.Tan(x);
        public static float Asin(float x) => (float)System.Math.Asin(x);
        public static float Acos(float x) => (float)System.Math.Acos(x);
        public static float Atan(float x) => (float)System.Math.Atan(x);
        public static float Atan2(float y, float x) => (float)System.Math.Atan2(y, x);
        public static float Sqrt(float x) => (float)System.Math.Sqrt(x);
        public static float Pow(float a, float b) => (float)System.Math.Pow(a, b);
        public static float Exp(float x) => (float)System.Math.Exp(x);
        public static float Log(float x) => (float)System.Math.Log(x);
        public static float Abs(float x) => System.Math.Abs(x);
        public static int Abs(int x) => x < 0 ? unchecked(-x) : x;
        public static float Sign(float x) => x > 0f ? 1f : (x < 0f ? -1f : 0f);
        public static float Floor(float x) => (float)System.Math.Floor(x);
        public static float Ceil(float x) => (float)System.Math.Ceiling(x);
        public static float Round(float x) => (float)System.Math.Round(x);
        public static float Min(float a, float b) => a < b ? a : b;
        public static int Min(int a, int b) => a < b ? a : b;
        public static float Max(float a, float b) => a > b ? a : b;
        public static int Max(int a, int b) => a > b ? a : b;
        public static float Clamp(float x, float a, float b) => x < a ? a : (x > b ? b : x);
        public static int Clamp(int x, int a, int b) => x < a ? a : (x > b ? b : x);
        public static float Lerp(float a, float b, float t) => a + (b - a) * t;
        public static Vector2 Lerp(Vector2 a, Vector2 b, float t) => new Vector2(a.X + (b.X - a.X) * t, a.Y + (b.Y - a.Y) * t);
        public static Vector3 Lerp(Vector3 a, Vector3 b, float t) => new Vector3(a.X + (b.X - a.X) * t, a.Y + (b.Y - a.Y) * t, a.Z + (b.Z - a.Z) * t);
        public static float Length(Vector2 v) => (float)System.Math.Sqrt(v.X * v.X + v.Y * v.Y);
        public static float Length(Vector3 v) => (float)System.Math.Sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z);
        public static float LengthSq(Vector2 v) => v.X * v.X + v.Y * v.Y;
        public static float LengthSq(Vector3 v) => v.X * v.X + v.Y * v.Y + v.Z * v.Z;
        public static Vector2 Normalize(Vector2 v)
        {
            float len = Length(v);
            return len > 0f ? new Vector2(v.X / len, v.Y / len) : Vector2.Zero;
        }
        public static Vector3 Normalize(Vector3 v)
        {
            float len = Length(v);
            return len > 0f ? new Vector3(v.X / len, v.Y / len, v.Z / len) : Vector3.Zero;
        }
        public static Quaternion Normalize(Quaternion q)
        {
            float len = (float)System.Math.Sqrt(q.X * q.X + q.Y * q.Y + q.Z * q.Z + q.W * q.W);
            return len > 0f ? new Quaternion(q.X / len, q.Y / len, q.Z / len, q.W / len) : Quaternion.Identity;
        }
        public static float Dot(Vector2 a, Vector2 b) => a.X * b.X + a.Y * b.Y;
        public static float Dot(Vector3 a, Vector3 b) => a.X * b.X + a.Y * b.Y + a.Z * b.Z;
        public static Vector3 Cross(Vector3 a, Vector3 b)
            => new Vector3(a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X);
        public static float Perlin(Vector2 point, int seed = 0) => Perlin2D(point, seed);
        public static int AsInt(float x) => BitConverter.SingleToInt32Bits(x);

        const uint XxhP2 = 0x85EBCA77u;
        const uint XxhP3 = 0xC2B2AE3Du;
        const uint XxhP4 = 0x27D4EB2Fu;
        const uint XxhP5 = 0x165667B1u;

        static uint XxhRotl(uint x, int r) => (x << r) | (x >> (32 - r));
        static uint XxhWord(uint h, int word) => XxhRotl(unchecked(h + (uint)word * XxhP3), 17) * XxhP4;
        static int XxhEnd(uint h)
        {
            h ^= h >> 15;
            h *= XxhP2;
            h ^= h >> 13;
            h *= XxhP3;
            h ^= h >> 16;
            return (int)(h & 0x7FFFFFFFu);
        }
        static int Hash3(int x, int y, int seed) => XxhEnd(XxhWord(XxhWord(XxhWord(XxhP5 + 12u, x), y), seed));
        static float Fade(float t) => t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
        static float Grad2(int h, float x, float y)
        {
            float gx = 1.0f;
            float gy = 0.0f;
            if ((h & 4) != 0)
            {
                gx = 0.70710678f;
                gy = 0.70710678f;
                if ((h & 1) != 0) gx = -0.70710678f;
                if ((h & 2) != 0) gy = -0.70710678f;
            }
            else if ((h & 2) != 0)
            {
                gx = 0.0f;
                gy = 1.0f;
                if ((h & 1) != 0) gy = -1.0f;
            }
            else if ((h & 1) != 0)
            {
                gx = -1.0f;
            }
            return gx * x + gy * y;
        }
        static float Perlin2D(Vector2 p, int seed)
        {
            float fx = Floor(p.X);
            float fy = Floor(p.Y);
            int ix = (int)fx;
            int iy = (int)fy;
            int jx = unchecked(ix + 1);
            int jy = unchecked(iy + 1);
            float x = p.X - fx;
            float y = p.Y - fy;
            float u = Fade(x);
            float v = Fade(y);
            float n00 = Grad2(Hash3(ix, iy, seed), x, y);
            float n10 = Grad2(Hash3(jx, iy, seed), x - 1.0f, y);
            float n01 = Grad2(Hash3(ix, jy, seed), x, y - 1.0f);
            float n11 = Grad2(Hash3(jx, jy, seed), x - 1.0f, y - 1.0f);
            float a = n00 + u * (n10 - n00);
            float b = n01 + u * (n11 - n01);
            return (a + v * (b - a)) * 1.41421356f;
        }
    }

    /// <summary>The match's random numbers, the same on every machine.</summary>
    public static class Random
    {
        /// <summary>A random number from 0 to 1.</summary>
        public static float NextFloat() => throw PlainCSharp.Simulated("Random.NextFloat");
        /// <summary>A random whole number from 0 up.</summary>
        public static int NextInt() => throw PlainCSharp.Simulated("Random.NextInt");
        /// <summary>A random whole number from <paramref name="min"/> up to, but not including, <paramref name="max"/>.</summary>
        public static int Range(int min, int max) => throw PlainCSharp.Simulated("Random.Range");
        /// <summary>A random number from <paramref name="min"/> to <paramref name="max"/>.</summary>
        public static float Range(float min, float max) => throw PlainCSharp.Simulated("Random.Range");
        /// <summary>A random number from 0 to 1.</summary>
        public static float Value => throw PlainCSharp.Simulated("Random.Value");
        /// <summary>A random direction, as a vector of length 1.</summary>
        public static Vector3 OnUnitSphere => throw PlainCSharp.Simulated("Random.OnUnitSphere");
        /// <summary>A random point in a circle of radius 1.</summary>
        public static Vector2 InsideUnitCircle => throw PlainCSharp.Simulated("Random.InsideUnitCircle");
        /// <summary>A random point in a sphere of radius 1.</summary>
        public static Vector3 InsideUnitSphere => throw PlainCSharp.Simulated("Random.InsideUnitSphere");
        /// <summary>A random rotation.</summary>
        public static Quaternion Rotation => throw PlainCSharp.Simulated("Random.Rotation");
    }

    public static class Debug
    {
        /// <summary>Writes to the Output panel, in the match and in plain C#.</summary>
        public static void Log(object message) => GD.Print(message);
        /// <summary>Reports an error with <paramref name="message"/> if <paramref name="condition"/> is false. The match goes on.</summary>
        public static void Assert(bool condition, string message = "")
        {
            if (!condition) GD.PushError(string.IsNullOrEmpty(message) ? "Debug.Assert failed" : message);
        }
    }

    public static partial class Wait
    {
        /// <summary>Waits until the next tick.</summary>
        public static PurrTask NextTick() => throw PlainCSharp.Simulated("Wait.NextTick");
    }

    // ---- Devices, Found ----

    public struct Devices
    {
        public MouseDevice mouse;
        public KeyboardDevice keyboard;
    }

    public struct MouseDevice
    {
        public Vector2 position;
        public Vector2 delta;
        public ButtonState left, right, middle;
    }

    public struct KeyboardDevice
    {
        public ButtonState a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r, s, t, u, v, w, x, y, z;
        public ButtonState digit0, digit1, digit2, digit3, digit4, digit5, digit6, digit7, digit8, digit9;
        public ButtonState space, enter, escape, tab, backspace, insert, delete, home, end, pageUp, pageDown;
        public ButtonState upArrow, downArrow, leftArrow, rightArrow;
        public ButtonState leftShift, rightShift, leftCtrl, rightCtrl, leftAlt, rightAlt, capsLock;
        public ButtonState f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12;
    }

    public struct ButtonState
    {
        /// <summary>True while the button is held down.</summary>
        public bool pressed;
        /// <summary>True on the tick the button went down.</summary>
        public bool down;
        /// <summary>True on the tick the button went up.</summary>
        public bool up;
    }

    public readonly struct Found<T> : IEnumerable<T>
    {
        readonly T[] items; // Kept for every FindAll<T> until the match's nodes change: nothing writes to it
        readonly byte[] bytes;
        readonly long step; // The frame the bytes are of, by the runner's count
        internal Found(T[] items) { this.items = items; bytes = null; step = 0; }
        internal Found(byte[] bytes, long step) { items = null; this.bytes = bytes; this.step = step; }
        internal T[] Items => items;
        ReadOnlySpan<T> Rows => bytes == null ? default : PurrGodotBridge.Component<T>.Cast(bytes);
        public int Count => items?.Length ?? Rows.Length;
        public T this[int i] => items != null ? items[i] : Rows[i];
        /// <summary>The entity of row <paramref name="i"/>. Ask in the frame <c>FindAll</c> ran in.</summary>
        public Entity Entity(int i)
        {
            if ((uint)i >= (uint)Count) throw new ArgumentOutOfRangeException(nameof(i));
            return items != null ? items[i] is ISimulatedNode node ? node.Entity : default : PurrGodotBridge.EntityOf<T>(i, step);
        }
        public Found<T> Indexed() => this;
        public IEnumerable<T> Parallel() => this;
        public delegate void ReadAction(ReadOnlySpan<T> rows);
        public void Read(ReadAction visit)
        {
            if (visit == null) throw new ArgumentNullException(nameof(visit));
            if (items == null) visit(Rows);
            else visit(items);
        }
        public int CopyTo(Span<T> destination)
        {
            int n = Count;
            CheckLength(destination.Length, n);
            if (items == null) Rows.CopyTo(destination);
            else for (int i = 0; i < n; i++) destination[i] = items[i];
            return n;
        }
        public int CopyTo<U>(U[] destination, Func<T, U> select) => CopyTo(destination.AsSpan(), select);
        public int CopyTo<U>(Span<U> destination, Func<T, U> select)
        {
            if (select == null) throw new ArgumentNullException(nameof(select));
            var rows = Rows;
            int n = items?.Length ?? rows.Length;
            CheckLength(destination.Length, n);
            if (items == null)
                for (int i = 0; i < n; i++) destination[i] = select(rows[i]);
            else
                for (int i = 0; i < n; i++) destination[i] = select(items[i]);
            return n;
        }
        static void CheckLength(int length, int n)
        {
            if (length < n) throw new ArgumentException($"FindAll<{typeof(T).Name}>().CopyTo needs room for {n} rows. Pass a larger destination.", "destination");
        }
        public Enumerator GetEnumerator() => new Enumerator(this);
        IEnumerator<T> IEnumerable<T>.GetEnumerator() => GetEnumerator();
        IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();
        public struct Enumerator : IEnumerator<T>
        {
            readonly Found<T> found;
            int index;
            internal Enumerator(Found<T> found) { this.found = found; index = -1; }
            public bool MoveNext() => ++index < found.Count;
            public T Current => found[index];
            object IEnumerator.Current => Current;
            public void Reset() => index = -1;
            public void Dispose() { }
        }
    }

    public static class PurrEvents
    {
        public static void Subscribe<T>(Action<T> handler, bool verified = false) where T : struct, IEvent
            => PurrGodotBridge.SubscribeGlobal<T>(handler, verified);
        public static void Unsubscribe<T>(Action<T> handler, bool verified = false) where T : struct, IEvent
            => PurrGodotBridge.UnsubscribeGlobal<T>(handler, verified);
        public static void Subscribe<T>(Action handler, bool verified = false) where T : struct, IEvent
            => PurrGodotBridge.SubscribeGlobal<T>(handler, verified);
        public static void Unsubscribe<T>(Action handler, bool verified = false) where T : struct, IEvent
            => PurrGodotBridge.UnsubscribeGlobal<T>(handler, verified);
    }

    // ---- Shown lines (View(() => ...)) runtime contracts ----

    [EditorBrowsable(EditorBrowsableState.Never)]
    public interface IShownOnce
    {
        bool PurrPlay(int line, ref ShownValues values);
    }

    // A class with lines that follow its fields: the ones whose fields changed run, or all of them where `first`
    [EditorBrowsable(EditorBrowsableState.Never)]
    public interface IShownKept
    {
        void PurrShow(bool first);
    }

    [EditorBrowsable(EditorBrowsableState.Never)]
    public struct ShownValues
    {
        readonly object[] values;
        public ShownValues(object[] values) => this.values = values ?? Array.Empty<object>();
        object At(int i) => values != null && i >= 0 && i < values.Length ? values[i] : null;
        public int Int(int i) => At(i) is int v ? v : Convert.ToInt32(At(i) ?? 0);
        public long Long(int i) => At(i) is long v ? v : Convert.ToInt64(At(i) ?? 0L);
        public long Whole(int i) => Convert.ToInt64(At(i) ?? 0L); // An enum's value, which the generated part casts back
        public byte Byte(int i) => At(i) is byte v ? v : Convert.ToByte(At(i) ?? (byte)0);
        public float Float(int i) => At(i) is float v ? v : Convert.ToSingle(At(i) ?? 0f);
        public double Double(int i) => At(i) is double v ? v : Convert.ToDouble(At(i) ?? 0.0);
        public bool Bool(int i) => At(i) is bool v ? v : Convert.ToBoolean(At(i) ?? false);
        public char Char(int i) => At(i) is char v ? v : Letter(Convert.ToInt64(At(i) ?? 0L));
        // C#'s character of a letter's code: '\uFFFD' for one past what a C# char holds
        internal static char Letter(long code) => code is >= 0 and <= 0xFFFF ? (char)code : '\uFFFD';
        public string Text(int i) => At(i)?.ToString() ?? ""; // Text, as the line that sent it had it
        public Vector2 Vector2(int i) => At(i) is Vector2 v ? v : default;
        public Vector3 Vector3(int i) => At(i) is Vector3 v ? v : default;
        public Vector4 Vector4(int i) => At(i) is Vector4 v ? v : default;
        public Vector2I Vector2I(int i) => At(i) is Vector2I v ? v : default;
        public Vector3I Vector3I(int i) => At(i) is Vector3I v ? v : default;
        public Quaternion Quaternion(int i) => At(i) is Quaternion v ? v : Godot.Quaternion.Identity;
        public Color Color(int i) => At(i) is Color v ? v : default;
        public Entity Entity(int i) => At(i) is Entity v ? v : At(i) is ISimulatedNode sn ? sn.Entity : default;
        public PlayerID Player(int i) => At(i) is PlayerID v ? v : new PlayerID((ulong)Convert.ToInt64(At(i) ?? 0L));
        public T Identity<T>(int i) where T : class => At(i) as T;
    }
}

// Rider's mark of what something else calls, by which it doesn't show a [Simulate] method unused. It knows it by its name
// in any assembly, and Godot has none
namespace JetBrains.Annotations
{
    [AttributeUsage(AttributeTargets.Class)] internal sealed class MeansImplicitUseAttribute : Attribute { }
}
