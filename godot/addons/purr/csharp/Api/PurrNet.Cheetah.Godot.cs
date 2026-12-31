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

    /// <summary>A player of the match. The default is nobody.</summary>
    [Serializable]
    public readonly struct PlayerID : IEquatable<PlayerID>
    {
        readonly ulong _id;

        /// <summary>The player's number.</summary>
        public ulong Id => _id;

        /// <summary>The player with this number.</summary>
        public PlayerID(ulong id) => _id = id;

        /// <summary>Whether both are the same player.</summary>
        public bool Equals(PlayerID other) => _id == other._id;
        public override bool Equals(object obj) => obj is PlayerID other && Equals(other);
        public override int GetHashCode() => _id.GetHashCode();
        public override string ToString() => _id == 0 ? "None" : _id.ToString();
        public static bool operator ==(PlayerID a, PlayerID b) => a._id == b._id;
        public static bool operator !=(PlayerID a, PlayerID b) => a._id != b._id;
    }

    /// <summary>
    /// The player who owns an entity. Add <c>[With&lt;Owner&gt;]</c> to run a method only for owned entities.
    /// </summary>
    public struct Owner : IComponent
    {
        /// <summary>The player who owns the entity.</summary>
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

    /// <summary>Built-in events of the match, handled with <c>[On&lt;Events.Spawned&gt;]</c>.</summary>
    public static partial class Events
    {
        /// <summary>Sent to each entity when it is spawned or its scene loads, before <c>Spawned</c>.</summary>
        public struct EarlySpawned : IEvent { }

        /// <summary>
        /// Sent to each entity after every <c>EarlySpawned</c> handler of the entities spawned with it has run.
        /// </summary>
        public struct Spawned : IEvent { }

        /// <summary>Sent to each entity when it is destroyed.</summary>
        public struct Destroyed : IEvent { }

        /// <summary>Sent when an entity becomes visible to this machine.</summary>
        public struct Shown : IEvent { }

        /// <summary>Sent when an entity is no longer visible to this machine.</summary>
        public struct Hidden : IEvent { }

        /// <summary>Sent to the match when a player joins.</summary>
        public struct PlayerJoined : IEvent
        {
            /// <summary>Who joined.</summary>
            public PlayerID Player;
            /// <summary>Whether they were in this match before. False for somebody new, even one given the number of a player who left.</summary>
            public bool Rejoined;
        }

        /// <summary>Sent to the match when a player leaves. <c>Player</c> is who left.</summary>
        public struct PlayerLeft : IEvent { public PlayerID Player; }

        /// <summary>This machine left a match, was removed from it, or couldn't join it. Only sent on this machine.</summary>
        public struct Disconnected : IEvent
        {
            /// <summary>Why it left.</summary>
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

        /// <summary>
        /// A joint broke, because it was pulled or turned too hard. Sent to both bodies it held together.
        /// </summary>
        public struct JointBroke : IEvent
        {
            /// <summary>The joint.</summary>
            public Joint3D Joint;

            /// <summary>The other body.</summary>
            public Node3D Other;

            /// <summary>The force it held this body with when it broke.</summary>
            public Vector3 Force;

            /// <summary>The torque it held this body with when it broke.</summary>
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
            /// <summary>Where it leaves the link: its other end.</summary>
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
            /// <summary>Where it leaves the link: its other end.</summary>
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
        /// <summary>An entity's position, rotation and scale.</summary>
        public struct Transform : IComponent
        {
            /// <summary>Where it is, relative to its parent.</summary>
            public Vector3 localPosition;

            /// <summary>Its rotation, relative to its parent.</summary>
            public Quaternion localRotation;

            /// <summary>Its size, relative to its parent.</summary>
            public Vector3 localScale;

            /// <summary>Where it is in the world.</summary>
            public Vector3 position;
        }
    }

    // ---- The match's clock, which plain C# reads too, and Session ----

    /// <summary>
    /// The match's clock. With <c>using static PurrNet.Cheetah.Match;</c> you can leave out <c>Match.</c>.
    /// </summary>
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

        /// <summary>
        /// Every scene of the project whose root is a <typeparamref name="T"/>, in the order of their paths, the same on
        /// every machine: <c>foreach (var scene in Match.Scenes&lt;Item&gt;())</c>. The build finds them. Plain C# can call
        /// it too, where simulated code calls it or loads a scene by a path worked out as the game runs.
        /// </summary>
        public static List<PackedScene> Scenes<T>() where T : class, ISimulatedNode => PurrGodotBridge.Scenes<T>();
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
        /// <summary>
        /// 0: nothing is recorded. 1: there is no match to pause. 2: the match runs. 3: it's paused. 4: a recording is
        /// shown.
        /// </summary>
        public int State;

        /// <summary>The first tick you can show.</summary>
        public int First;

        /// <summary>
        /// The first tick that shows right away. Earlier ones are played again from the start, which takes longer.
        /// </summary>
        public int Kept;

        /// <summary>The last tick you can show: the latest of the match, or the last of the recording.</summary>
        public int Last;

        /// <summary>The tick shown now.</summary>
        public int Shown;

        /// <summary>Ticks per second.</summary>
        public int TickRate;

        /// <summary>Whether the match is paused.</summary>
        public bool Paused;

        /// <summary>Whether a recording is shown instead of the match.</summary>
        public bool Replaying;

        /// <summary>Whether the recording shown is playing.</summary>
        public bool Playing;

        /// <summary>In a recording: how many ticks were played again and compared with it.</summary>
        public int Checked;

        /// <summary>In a recording: the first tick that came out differently here, or 0.</summary>
        public int Differs;

        /// <summary>In a recording: the first tick this build can't play again, or 0.</summary>
        public int Unreadable;

        /// <summary>
        /// 0 if the recording is from this build. 1 if its code was different, and 2 if its data was too, so ticks
        /// aren't compared.
        /// </summary>
        public int OtherBuild;

        /// <summary>
        /// Whether the match goes on behind what's shown, because players on other machines are in it.
        /// </summary>
        public bool Background;

        /// <summary>
        /// 0 when this machine can record the match and go back in it. Otherwise it can only show earlier ticks.
        /// </summary>
        public int Followed;

        /// <summary>A number for the whole tick shown. Two machines with the same one have the same match.</summary>
        public string Hash;

        /// <summary>The recording's hash at the tick in <c>Differs</c>.</summary>
        public string Expected;

        /// <summary>This build's hash at the tick in <c>Differs</c>.</summary>
        public string Got;

        /// <summary>Why the match can't be paused now, or "".</summary>
        public string Why;

        /// <summary>Why the last recording given to <c>Replay</c> can't be shown, or "".</summary>
        public string Refused;

        /// <summary>
        /// In a recording with other data: how many fields start at their defaults, because their type changed.
        /// </summary>
        public int FieldsReset;

        /// <summary>In a recording with other data: how many entities this build has no place for.</summary>
        public int EntitiesDropped;

        /// <summary>
        /// In a recording with other data: how many waiting tasks are gone, because their code changed.
        /// </summary>
        public int TasksDropped;
    }

    /// <summary>This machine's connection to a match: start or join one, and see who is in it.</summary>
    public static class Session
    {
        /// <summary>The code others join this match with, or "".</summary>
        public static string Room => PurrGodotBridge.SessionRoom();
        /// <summary>
        /// Where the match's Consensus room is, like "france", for everyone in it. "" in any other match, and in none. After
        /// a join it can take a moment to be known.
        /// </summary>
        public static string Region => PurrGodotBridge.SessionRegion();
        /// <summary>Starts a match of this machine's own, leaving any current one. <c>Open</c> lets others join it.</summary>
        public static bool Start() => Start("");

        /// <summary>
        /// Starts a match of this machine's own in this scene, like "res://arena.tscn". A menu without simulated nodes stays on
        /// screen until the match is there.
        /// </summary>
        public static bool Start(string scene) => PurrGodotBridge.SessionRequest(1, scene: scene);

        /// <summary>Leaves the current match and joins the one with this code (the host's <c>Room</c>).</summary>
        public static bool Join(string code) => Join(code, "");

        /// <summary>
        /// Joins the match with this code from a menu without simulated nodes, which stays on screen until this machine is in
        /// it. The host's level is the one that opens.
        /// </summary>
        public static bool Join(string code, string scene) => PurrGodotBridge.SessionRequest(2, code, scene: scene);

        /// <summary>
        /// Leaves the current match and joins the one at this address, like "192.168.1.5". <c>scene</c> is for a menu, as in
        /// <c>Join</c>.
        /// </summary>
        public static bool ConnectTo(string address, int port = 7777, string scene = "") => PurrGodotBridge.SessionRequest(3, address, port, scene: scene);

        /// <summary>Leaves this match. This machine is then in none, until <c>Start</c>, <c>Open</c> or a join.</summary>
        public static bool Leave() => PurrGodotBridge.SessionRequest(4);
        /// <summary>
        /// Lets others join this match, and starts one first if this machine is in none. <c>code</c> is a room code of your
        /// own instead of a random one: 6 letters and digits, without I, O, 0 and 1. If another room has it, the room doesn't
        /// open and <c>Disconnected</c> says so. <c>scene</c> is the level to play, from a menu without simulated nodes.
        /// <code>Session.Open(code: "K7QF2M");</code>
        /// </summary>
        public static bool Open(int port = 0, string code = "", string scene = "") => PurrGodotBridge.SessionRequest(5, code, port, scene: scene);

        /// <summary>Stops new players from joining this machine's match. Players already in it stay.</summary>
        public static bool Close() => PurrGodotBridge.SessionRequest(6);

        /// <summary>
        /// Removes a player from this machine's match. They get <c>Disconnected</c> with the reason <c>Kicked</c> and
        /// your message.
        /// </summary>
        public static bool Kick(PlayerID player, string message = "") => PurrGodotBridge.SessionRequest(7, message, (int)player.Id);

        /// <summary>Removes every player on another machine from this machine's match, with your message.</summary>
        public static bool KickAll(string message = "") => PurrGodotBridge.SessionRequest(8, message);

        /// <summary>
        /// Ends this machine's match for everyone. Players get <c>Disconnected</c> with the reason <c>Ended</c>.
        /// </summary>
        public static bool End() => PurrGodotBridge.SessionRequest(9);

        /// <summary>Kicks a player and stops them from joining this match again.</summary>
        public static bool Ban(PlayerID player, string message = "") => PurrGodotBridge.SessionRequest(13, message, (int)player.Id);

        /// <summary>Lets a banned player join the match again.</summary>
        public static bool Unban(PlayerID player) => PurrGodotBridge.SessionRequest(14, "", (int)player.Id);

        /// <summary>
        /// Joins the room with this code, like <c>Join</c>, and tells you how it went. A join that fails returns a result with
        /// <c>Ok</c> false and why in <c>Message</c>: it never throws. <c>Disconnected</c> is raised for it too.
        /// <code>var result = await Session.JoinAsync(code);
        /// if (!result.Ok) status.Text = result.Message;</code>
        /// </summary>
        public static Task<SessionResult> JoinAsync(string code) => JoinAsync(code, "");

        /// <summary>
        /// Joins from a menu without simulated nodes, which stays on screen until this machine is in the match. The
        /// host's level is the one that opens.
        /// </summary>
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

        /// <summary>
        /// Runs each tick twice and reports what came out differently, to find code that breaks the match. It costs a
        /// lot, so use it only for testing.
        /// </summary>
        public static void SetDesyncCheck(bool on) => PurrGodotBridge.SetDesyncCheck(on);

        /// <summary>
        /// Saves the whole match, to go on from it later. Null if this machine doesn't run the match, or saving failed.
        /// </summary>
        public static byte[] SaveCheckpoint() => PurrGodotBridge.SaveCheckpoint();

        /// <summary>Goes on from a saved match. False if it can't be loaded.</summary>
        public static bool LoadCheckpoint(byte[] bytes) => PurrGodotBridge.LoadCheckpoint(bytes);

        /// <summary>
        /// Records the match and keeps this many seconds of ticks ready, so you can pause, rewind and replay it. 0
        /// stops.
        /// </summary>
        public static void SetTimeTravel(float seconds) => PurrGodotBridge.SetTimeTravel(seconds);

        /// <summary>
        /// Pauses the match at its latest tick, or stops a recording from playing. False if it can't, and
        /// <c>Travel().Why</c> says why.
        /// </summary>
        public static bool Pause() => PurrGodotBridge.Pause();

        /// <summary>Goes on from the match's latest tick, or plays a recording from the tick shown.</summary>
        public static bool Resume() => PurrGodotBridge.Resume();

        /// <summary>Runs one tick while paused, or shows a recording's next tick.</summary>
        public static bool Step() => PurrGodotBridge.Step();

        /// <summary>
        /// Shows the match as it was after this many ticks, from <c>Travel().First</c> to <c>Travel().Last</c>. Works
        /// while paused or in a recording.
        /// </summary>
        public static bool ShowTick(int tick) => PurrGodotBridge.ShowTick(tick);

        /// <summary>
        /// Goes back to the tick shown and plays on from there, for every player. The ticks after it are gone. Works
        /// while paused.
        /// </summary>
        public static bool ContinueFromHere() => PurrGodotBridge.ContinueFromHere();

        /// <summary>The match's recording from its start, which another machine can replay.</summary>
        public static byte[] Recording() => PurrGodotBridge.Recording();

        /// <summary>
        /// Writes the match's recording to a file. False if nothing was recorded or the file can't be written.
        /// </summary>
        public static bool SaveRecording(string path) => PurrGodotBridge.SaveRecording(path);

        /// <summary>
        /// Shows a recording from its first tick, paused. False if it can't be shown, and <c>Travel().Refused</c> says
        /// why.
        /// </summary>
        public static bool Replay(byte[] bytes) => PurrGodotBridge.Replay(bytes);

        /// <summary>Goes back from a recording to the match, paused where it was.</summary>
        public static void EndReplay() => PurrGodotBridge.EndReplay();

        /// <summary>
        /// Where time travel is: the tick shown, the ticks you can show, and whether the match is paused.
        /// </summary>
        public static TravelInfo Travel() => PurrGodotBridge.Travel();

        /// <summary>Every entity, component and singleton of the tick shown, as bytes for tools.</summary>
        public static byte[] InspectPacket() => PurrGodotBridge.InspectPacket();
    }

    /// <summary>Asks the match's physics as a player saw it.</summary>
    public static class Simulated
    {
        /// <summary>
        /// The 3D physics as this object's owner saw it, for checking whether they hit. Only nodes with <c>Rewind</c>
        /// on are moved back. Where that is too long ago, rays hit nothing.
        /// </summary>
        public static PhysicsDirectSpaceState3D Rewind3D() => throw PlainCSharp.Simulated("Simulated.Rewind3D");

        /// <summary>
        /// The 2D physics as this object's owner saw it, for checking whether they hit. Only nodes with <c>Rewind</c>
        /// on are moved back. Where that is too long ago, rays hit nothing.
        /// </summary>
        public static PhysicsDirectSpaceState2D Rewind2D() => throw PlainCSharp.Simulated("Simulated.Rewind2D");
    }

    // ---- Deterministic Math, Random, Debug, Wait ----

    // What computes in plain C# too. Every other member, which only simulated code can call, is in
    // PurrNet.Cheetah.Builtins.g.cs
    /// <summary>Math functions that give the same results on every machine.</summary>
    public static partial class Math
    {
        /// <summary>Half a turn in radians, about 3.14159.</summary>
        public const float PI = 3.1415927f;

        /// <summary>The sine of an angle in radians.</summary>
        public static float Sin(float x) => (float)System.Math.Sin(x);

        /// <summary>The cosine of an angle in radians.</summary>
        public static float Cos(float x) => (float)System.Math.Cos(x);

        /// <summary>The tangent of an angle in radians.</summary>
        public static float Tan(float x) => (float)System.Math.Tan(x);

        /// <summary>The angle in radians whose sine is <c>x</c>.</summary>
        public static float Asin(float x) => (float)System.Math.Asin(x);

        /// <summary>The angle in radians whose cosine is <c>x</c>.</summary>
        public static float Acos(float x) => (float)System.Math.Acos(x);

        /// <summary>The angle in radians whose tangent is <c>x</c>.</summary>
        public static float Atan(float x) => (float)System.Math.Atan(x);

        /// <summary>The angle of the point (x, y) in radians. Pass y first.</summary>
        public static float Atan2(float y, float x) => (float)System.Math.Atan2(y, x);

        /// <summary>The square root.</summary>
        public static float Sqrt(float x) => (float)System.Math.Sqrt(x);

        /// <summary><c>a</c> raised to the power <c>b</c>.</summary>
        public static float Pow(float a, float b) => (float)System.Math.Pow(a, b);

        /// <summary><c>e</c> raised to the power <c>x</c>.</summary>
        public static float Exp(float x) => (float)System.Math.Exp(x);

        /// <summary>The natural logarithm.</summary>
        public static float Log(float x) => (float)System.Math.Log(x);

        /// <summary>The number without its sign.</summary>
        public static float Abs(float x) => System.Math.Abs(x);

        /// <summary>The number without its sign.</summary>
        public static int Abs(int x) => x < 0 ? unchecked(-x) : x;

        /// <summary>1 above 0, -1 below 0, and 0 for 0.</summary>
        public static float Sign(float x) => x > 0f ? 1f : (x < 0f ? -1f : 0f);

        /// <summary>Rounds down to a whole number.</summary>
        public static float Floor(float x) => (float)System.Math.Floor(x);

        /// <summary>Rounds up to a whole number.</summary>
        public static float Ceil(float x) => (float)System.Math.Ceiling(x);

        /// <summary>Rounds to the nearest whole number. Halves round to the even one.</summary>
        public static float Round(float x) => (float)System.Math.Round(x);

        /// <summary>The smaller of the two.</summary>
        public static float Min(float a, float b) => a < b ? a : b;

        /// <summary>The smaller of the two.</summary>
        public static int Min(int a, int b) => a < b ? a : b;

        /// <summary>The larger of the two.</summary>
        public static float Max(float a, float b) => a > b ? a : b;

        /// <summary>The larger of the two.</summary>
        public static int Max(int a, int b) => a > b ? a : b;

        /// <summary>Limits <c>x</c> to between <c>a</c> and <c>b</c>.</summary>
        public static float Clamp(float x, float a, float b) => x < a ? a : (x > b ? b : x);

        /// <summary>Limits <c>x</c> to between <c>a</c> and <c>b</c>.</summary>
        public static int Clamp(int x, int a, int b) => x < a ? a : (x > b ? b : x);

        /// <summary>Blends from <c>a</c> to <c>b</c> by <c>t</c>: <c>a + (b - a) * t</c>.</summary>
        public static float Lerp(float a, float b, float t) => a + (b - a) * t;

        /// <summary>Blends from <c>a</c> to <c>b</c> by <c>t</c>: <c>a + (b - a) * t</c>.</summary>
        public static Vector2 Lerp(Vector2 a, Vector2 b, float t) => new Vector2(a.X + (b.X - a.X) * t, a.Y + (b.Y - a.Y) * t);

        /// <summary>Blends from <c>a</c> to <c>b</c> by <c>t</c>: <c>a + (b - a) * t</c>.</summary>
        public static Vector3 Lerp(Vector3 a, Vector3 b, float t) => new Vector3(a.X + (b.X - a.X) * t, a.Y + (b.Y - a.Y) * t, a.Z + (b.Z - a.Z) * t);

        /// <summary>The vector's length.</summary>
        public static float Length(Vector2 v) => (float)System.Math.Sqrt(v.X * v.X + v.Y * v.Y);

        /// <summary>The vector's length.</summary>
        public static float Length(Vector3 v) => (float)System.Math.Sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z);

        /// <summary>
        /// The vector's length squared. It is cheaper than <c>Length</c> when you only compare lengths.
        /// </summary>
        public static float LengthSq(Vector2 v) => v.X * v.X + v.Y * v.Y;

        /// <summary>
        /// The vector's length squared. It is cheaper than <c>Length</c> when you only compare lengths.
        /// </summary>
        public static float LengthSq(Vector3 v) => v.X * v.X + v.Y * v.Y + v.Z * v.Z;

        /// <summary>The vector scaled to length 1, or zero if it has no length.</summary>
        public static Vector2 Normalize(Vector2 v)
        {
            float len = Length(v);
            return len > 0f ? new Vector2(v.X / len, v.Y / len) : Vector2.Zero;
        }

        /// <summary>The vector scaled to length 1, or zero if it has no length.</summary>
        public static Vector3 Normalize(Vector3 v)
        {
            float len = Length(v);
            return len > 0f ? new Vector3(v.X / len, v.Y / len, v.Z / len) : Vector3.Zero;
        }

        /// <summary>The quaternion scaled to length 1, or the identity if it has no length.</summary>
        public static Quaternion Normalize(Quaternion q)
        {
            float len = (float)System.Math.Sqrt(q.X * q.X + q.Y * q.Y + q.Z * q.Z + q.W * q.W);
            return len > 0f ? new Quaternion(q.X / len, q.Y / len, q.Z / len, q.W / len) : Quaternion.Identity;
        }

        /// <summary>
        /// The dot product: above 0 where both point the same way, 0 at a right angle, below 0 where they point apart.
        /// </summary>
        public static float Dot(Vector2 a, Vector2 b) => a.X * b.X + a.Y * b.Y;

        /// <summary>
        /// The dot product: above 0 where both point the same way, 0 at a right angle, below 0 where they point apart.
        /// </summary>
        public static float Dot(Vector3 a, Vector3 b) => a.X * b.X + a.Y * b.Y + a.Z * b.Z;

        /// <summary>The cross product: a vector at a right angle to both.</summary>
        public static Vector3 Cross(Vector3 a, Vector3 b)
            => new Vector3(a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X);

        /// <summary>
        /// Smooth Perlin noise from -1 to 1, with features about one unit across. Scale the point to change their size.
        /// Another seed gives different noise.
        /// </summary>
        public static float Perlin(Vector2 point, int seed = 0) => Perlin2D(point, seed);

        /// <summary>The same 32 bits read as an int.</summary>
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

    /// <summary>Logging and assertions. They don't affect the match.</summary>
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

    /// <summary>Waits for ticks, frames or seconds in async code, with <c>await</c>.</summary>
    public static partial class Wait
    {
        /// <summary>Waits until the next tick.</summary>
        public static PurrTask NextTick() => throw PlainCSharp.Simulated("Wait.NextTick");
    }

    // ---- Devices, Found ----

    /// <summary>The player's mouse and keyboard, for simulated code.</summary>
    public struct Devices
    {
        /// <summary>The mouse.</summary>
        public MouseDevice mouse;

        /// <summary>The keyboard.</summary>
        public KeyboardDevice keyboard;
    }

    /// <summary>A mouse.</summary>
    public struct MouseDevice
    {
        /// <summary>Where the cursor is in the window. Match code can't read it.</summary>
        public Vector2 position;

        /// <summary>How far it moved this tick, in pixels.</summary>
        public Vector2 delta;

        /// <summary>The left, right and middle buttons.</summary>
        public ButtonState left, right, middle;
    }

    /// <summary>A keyboard. Each key is a <c>ButtonState</c>, named by its place on a US keyboard.</summary>
    public struct KeyboardDevice
    {
        public ButtonState a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r, s, t, u, v, w, x, y, z;
        public ButtonState digit0, digit1, digit2, digit3, digit4, digit5, digit6, digit7, digit8, digit9;
        public ButtonState space, enter, escape, tab, backspace, insert, delete, home, end, pageUp, pageDown;
        public ButtonState upArrow, downArrow, leftArrow, rightArrow;
        public ButtonState leftShift, rightShift, leftCtrl, rightCtrl, leftAlt, rightAlt, capsLock;
        public ButtonState f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12;
    }

    /// <summary>The state of a key or button in a tick.</summary>
    public struct ButtonState
    {
        /// <summary>True while the button is held down.</summary>
        public bool pressed;
        /// <summary>True on the tick the button went down.</summary>
        public bool down;
        /// <summary>True on the tick the button went up.</summary>
        public bool up;
    }

    /// <summary>
    /// What <c>FindAll&lt;T&gt;()</c> gives: every node or entity that has a <typeparamref name="T"/>. In plain C# it
    /// holds this frame's, so don't keep it for the next frame.
    /// </summary>
    public readonly struct Found<T> : IEnumerable<T>
    {
        readonly T[] items; // Kept for every FindAll<T> until the match's nodes change: nothing writes to it
        readonly byte[] bytes;
        readonly long step; // The frame the bytes are of, by the runner's count
        internal Found(T[] items) { this.items = items; bytes = null; step = 0; }
        internal Found(byte[] bytes, long step) { items = null; this.bytes = bytes; this.step = step; }
        internal T[] Items => items;
        ReadOnlySpan<T> Rows => bytes == null ? default : PurrGodotBridge.Component<T>.Cast(bytes);

        /// <summary>How many there are.</summary>
        public int Count => items?.Length ?? Rows.Length;

        /// <summary>The <typeparamref name="T"/> of row <paramref name="i"/>.</summary>
        public T this[int i] => items != null ? items[i] : Rows[i];
        /// <summary>The entity of row <paramref name="i"/>. Ask in the frame <c>FindAll</c> ran in.</summary>
        public Entity Entity(int i)
        {
            if ((uint)i >= (uint)Count) throw new ArgumentOutOfRangeException(nameof(i));
            return items != null ? items[i] is ISimulatedNode node ? node.Entity : default : PurrGodotBridge.EntityOf<T>(i, step);
        }

        /// <summary>Requires the loop to use an index: a <c>foreach</c> over it is an error where it can't.</summary>
        public Found<T> Indexed() => this;

        /// <summary>
        /// Runs the <c>foreach</c> on several threads. It's an error if one row's code changes something another row's
        /// could use. Simulated code only.
        /// </summary>
        public IEnumerable<T> Parallel() => this;

        /// <summary>What <c>Read</c> calls with the rows.</summary>
        public delegate void ReadAction(ReadOnlySpan<T> rows);

        /// <summary>
        /// Gives <paramref name="visit"/> every row in one block of memory, without copying. Use it only inside the
        /// call.
        /// </summary>
        public void Read(ReadAction visit)
        {
            if (visit == null) throw new ArgumentNullException(nameof(visit));
            if (items == null) visit(Rows);
            else visit(items);
        }

        /// <summary>Copies every row. Returns how many there are. It's an error if there is no room for them.</summary>
        public int CopyTo(Span<T> destination)
        {
            int n = Count;
            CheckLength(destination.Length, n);
            if (items == null) Rows.CopyTo(destination);
            else for (int i = 0; i < n; i++) destination[i] = items[i];
            return n;
        }

        /// <summary>
        /// Writes what <paramref name="select"/> picks from each row, in order. Returns how many it wrote.
        /// </summary>
        public int CopyTo<U>(U[] destination, Func<T, U> select) => CopyTo(destination.AsSpan(), select);

        /// <summary>
        /// Writes what <paramref name="select"/> picks from each row, in order. Returns how many it wrote.
        /// </summary>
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

        /// <summary>Loops over the rows. It allocates nothing.</summary>
        public Enumerator GetEnumerator() => new Enumerator(this);
        IEnumerator<T> IEnumerable<T>.GetEnumerator() => GetEnumerator();
        IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();

        /// <summary>What a <c>foreach</c> over the rows uses.</summary>
        public struct Enumerator : IEnumerator<T>
        {
            readonly Found<T> found;
            int index;
            internal Enumerator(Found<T> found) { this.found = found; index = -1; }

            /// <summary>Goes to the next row. False after the last one.</summary>
            public bool MoveNext() => ++index < found.Count;

            /// <summary>The current row.</summary>
            public T Current => found[index];
            object IEnumerator.Current => Current;

            /// <summary>Goes back to before the first row.</summary>
            public void Reset() => index = -1;

            /// <summary>Does nothing: there is nothing to free.</summary>
            public void Dispose() { }
        }
    }

    /// <summary>Hears the match's events in plain C#, for whichever entity they are sent to.</summary>
    public static class PurrEvents
    {
        /// <summary>
        /// Calls <paramref name="handler"/> on this machine for each <typeparamref name="T"/> sent. With
        /// <c>verified</c>, only once it's certain to have happened. Remove it with <c>Unsubscribe</c>.
        /// </summary>
        public static void Subscribe<T>(Action<T> handler, bool verified = false) where T : struct, IEvent
            => PurrGodotBridge.SubscribeGlobal<T>(handler, verified);

        /// <summary>
        /// Stops calling <paramref name="handler"/>. Give <c>verified</c> as you gave it to <c>Subscribe</c>.
        /// </summary>
        public static void Unsubscribe<T>(Action<T> handler, bool verified = false) where T : struct, IEvent
            => PurrGodotBridge.UnsubscribeGlobal<T>(handler, verified);

        /// <summary>
        /// Calls <paramref name="handler"/> on this machine for each <typeparamref name="T"/> sent, without the event's
        /// values. With <c>verified</c>, only once it's certain to have happened.
        /// </summary>
        public static void Subscribe<T>(Action handler, bool verified = false) where T : struct, IEvent
            => PurrGodotBridge.SubscribeGlobal<T>(handler, verified);

        /// <summary>
        /// Stops calling <paramref name="handler"/>. Give <c>verified</c> as you gave it to <c>Subscribe</c>.
        /// </summary>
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
