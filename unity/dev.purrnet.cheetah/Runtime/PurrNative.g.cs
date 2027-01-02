// Written by tools/embed_api.mjs from platform/include/purr/embed.h and the headers it names: change those, and run it.
using System;
using System.Runtime.InteropServices;

namespace PurrNet.Cheetah.Unity
{
    // purr_embed_weight (purr/embed.h)
    internal enum PurrSaidWeight : uint
    {
        Line = 0, // As the game's own Debug.Log lines are
        Warning = 1, // Something to know of or mend, which stops nothing (in Unity an error can pause the editor)
        Error = 2, // Something to mend
        Quiet = 3, // Nothing to mend: said where the program shows progress, and not among its messages
    }

    // purr_embed_log_kind (purr/embed.h)
    internal enum PurrLogKind : uint
    {
        Game = 1, // Debug.Log
        Problem = 2, // The host's: something went wrong
        // A new build of the game took over (PurrEmbedDesc.library_dir) and the match went on with it: the line
        // says what was carried over where the build lays its data out otherwise...
        Reloaded = 3,
        // ...or the game started over with it, and the line says why
        StartedOver = 4,
        // The host's word about what went past with nothing broken: a join of another build turned away, a frame of over 5
        // seconds in a match with others. A warning's weight, not an error's (in Unity an error can pause the editor, and a
        // stranger's Join would)
        Notice = 5,
        // An error of the game's code that it ran past, said once where it is (purr/debug.h's purr_debug_missed): a
        // use of a reference the code didn't test, which named nothing. An error's weight, as Unity's own exception
        GameError = 6,
    }

    // purr_console_mode (purr/embed.h)
    internal enum PurrConsoleMode : uint
    {
        Run = 0,
        Hint = 1,
        Next = 2,
        Previous = 3,
        Up = 4,
        Down = 5,
        Submit = 6,
        Open = 7,
        Shortcut = 8,
        Dump = 9,
        Restore = 10,
        // Register "Type.Method float value", clear the host table, or remember a successful local submission.
        // RUN/SUBMIT/SHORTCUT can return ~Type.Method followed by one newline per canonical argument.
        Local = 11,
        ClearLocals = 12,
        LocalOk = 13,
        // The keys that open the host's console, by name with a space between: a shortcut can't be on one, as it would
        // never run. Names that aren't F1 to F12 change nothing, and "" is none. The host says it again of each program
        Keys = 14,
    }

    // purr_embed_work_state (purr/embed.h)
    internal enum PurrWorkState : uint
    {
        Unknown = 0, // No such work: never started, or ended
        Pending = 1, // Waiting for room or for a thread, or running
        Result = 2, // Done: its result is there to read
        // It never ran, or was stopped, and purr_embed_refused says why: bytes that aren't its
        // inputs' type's, or a game built again meanwhile whose worker takes or returns others
        Refused = 3,
    }

    // purr_embed_session_kind (purr/embed.h)
    internal enum PurrEmbedSessionKind : uint
    {
        // This machine is in a match, its own or another's, and who is in it can be read (purr_embed_player_at). `number`:
        // its own player, 0 for a machine with none. Not again as the match changes hands
        Connected = 1,
        // It left a match, was sent out of it or couldn't join one: `number` its PurrDisconnect and `text` the words
        // said with it (a kick's message, "" for none). A match left for another this machine starts or joins isn't one. Of an
        // open that was refused, why, and `ok`: this machine is in its match still, with who was in it
        Disconnected = 2,
        Room = 3, // What others join the match by is `text` now: "" once it's closed, or this machine out of it
        // A player is in the match since, or no longer, on whichever machine: `number`, a purr_player_id's id. Confirmed: one
        // that is told of isn't taken back. Not those there as this machine came, and none as it goes
        Joined = 4,
        Left = 5,
        Host = 6, // The match changed hands: `number` is 1 on the machine that runs it now, and 0 on the others
        // A _JOIN, a _CONNECT or an _OPEN is over, that of purr_embed_request's number `request`. `ok`: this machine is in the
        // match, or others can join it, by `room` ("" for one open on a port alone, with why there's no room in `text`). Else
        // `number` is a PurrDisconnect (_LEFT where another call of Session's went in its place) and `text` why
        Asked = 7,
    }

    // purr_embed_words_kind (purr/embed.h)
    internal enum PurrWords : uint
    {
        Session = 0, // What this machine does in the match: "Hosting", "Joined as player 2, 40 ms", "Not in a match"
        Travel = 1, // Where time travel is: "Tick 41 of 60"
        // ...and what to know of it: why it can't pause the match, why the last recording wasn't shown, or what this build
        // makes otherwise than the recording shown
        TravelNote = 2,
    }

    // purr_embed_travel_state (purr/embed.h)
    public enum PurrTravelState : uint
    {
        Off = 0, // Nothing kept: purr_embed_travel_keep wasn't given a time
        None = 1, // No match it can pause (`why` says why), and no recording shown
        Live = 2, // The match runs, recorded
        Paused = 3, // The match is paused, showing `shown`: or goes on behind it, with `background`
        Replay = 4, // Showing a recording (purr_embed_replay); the match, if any, is paused
    }

    // PURR_TRAVEL_CAN_* (purr/embed.h)
    internal enum PurrTravelCan : uint
    {
        Pause = 1, // purr_embed_pause, either way
        Back = 2, // purr_embed_show of the tick before the one shown
        Step = 4, // purr_embed_step
        Continue = 8, // purr_embed_continue
        Save = 16, // purr_embed_recording
        Open = 32, // purr_embed_replay
    }

    // PURR_EMBED_NETWORK_* (purr/embed.h)
    public enum PurrNetworkAsk : uint
    {
        Idle = 0, // No match is on the supplied network: nothing to listen for or reach
        Host = 1, // The match this machine runs takes players (`Session.Open()`): listen for them
        Join = 2, // This machine joins the match at `text` (`Session.Join(text)`): reach its host
    }

    // purr_embed_who (purr/embed.h)
    internal enum PurrWho : uint
    {
        Anyone = 0, // No one: anyone joins
        Checked = 1, // This program's check, below
        Network = 2, // This program's network
    }

    // purr_packet_kind (purr/embed_game.h)
    public enum PurrSectionKind : uint
    {
        Component = 1, // Rows (indices into the entities), then their values: the match's, then local entities'
        Singleton = 2, // One value
        ComponentLocal = 3, // A match component's local fields: rows, then values
        SingletonLocal = 4, // A match singleton's local fields: one value
        Strings = 5, // Text and lists: {offset, length} entries, then their bytes
        Events = 6, // The match's events this machine heard since the last packet taken: records, each its own size
    }

    // purr_session_state (purr/session.h)
    public enum PurrSessionState : uint
    {
        Offline = 0, // In no match
        Connecting = 1, // Waiting for the server, then for its world
        Connected = 2, // Playing
    }

    // purr_disconnect_reason (purr/session.h)
    public enum PurrDisconnect : uint
    {
        Left = 0, // This machine left
        TimedOut = 1, // The host stopped answering, or never did
        WrongBuild = 2, // The host runs another build of the game: the message says what differs
        ServerLeft = 3, // The host's machine left, which ended the match
        Failed = 4, // It couldn't start: no network, a port in use, an address that isn't one, a room nobody has
        Ended = 5, // The match ended: its last scene unloaded (purr_game.ended)
        Kicked = 6, // The host sent it away (purr_server_kick), with a message
        Banned = 7, // The host sent it away and keeps it out for the rest of the match (purr_server_ban), with a message
        Full = 8, // The match, or the server it's on, has no room left
        Closed = 9, // The match takes no new players (purr_session_close)
        Denied = 10, // Who this player is wasn't accepted (purr_hosting_desc.authorize, purr_server_desc.identity)
    }

    // purr_session_request_kind (purr/session.h)
    public enum PurrRequest : uint
    {
        Start = 1,
        Join = 2, // A room, by its code
        Connect = 3, // A machine, by its address
        Leave = 4,
        Open = 5, // Other machines can join the match this machine runs
        Close = 6, // ...and no longer
        Kick = 7, // A player, with a message
        KickAll = 8,
        End = 9, // The match this machine runs ends, for everyone
        Ban = 13, // A player, with a message: kicked, and kept out for the rest of the match
        Unban = 14, // ...and let in again
    }

    // purr_touch_phase (purr/devices.h)
    internal enum PurrTouchPhase : uint
    {
        Began = 0,
        Moved = 1,
        Ended = 2,
        Canceled = 3, // The system took the finger away (a gesture of its own, the window lost it): it lifts where it was
    }

    // purr_embed_desc, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    internal unsafe partial struct PurrEmbedDesc
    {
        public IntPtr game; // A game linked in: purr/run.h's purr_host_game_api, or NULL with library_dir
        public IntPtr pack; // ...its pack of assets (purr_game_pack), copied, or NULL for a game with none
        public UIntPtr packSize;
        public int tickRate; // Ticks per second, over the game's tickRate setting; 0 for that
        // As main's (argv[0] the program). The match it begins with: --start for Main's on this
        // machine, --host [port] for one others can join, --join <code> or --connect
        // <address>; with none of them it's in no match until purr_embed_request or the game's
        // own code starts or joins one. --no-player after --start or --host: this machine runs
        // the match with no player of its own in it (purr_session_play), and shows it. Then
        // --seed and --data-dir, --latency and --jitter (ms), --loss (percent) on a join,
        // a sharded game's --shards and --shard-width, and --network
        // (purr_embed_network_supply). With --network 1200 --consensus and --join the match is in a
        // room the other program names (purr_embed_consensus_room), and --opens after it has
        // this machine open that room: the join is held as a start is (start_held), and its
        // match starts with this machine's opening. The matches it opens with no port and
        // joins by a code are in PurrLay's Consensus rooms, opened in --region <name> or the
        // nearest, or with --hosting player on the machine of the player who opens them. With
        // --hosting dedicated they're a dedicated server's: this machine opens none, and a join or a
        // connect with no match in its address asks the server for one. --hosting single is a game
        // for one player: it opens, joins and connects to none.
        // Invalid options are reported and skipped.
        public int argc;
        public IntPtr argv; // Read until purr_embed_destroy: a joiner whose host is gone looks there for --connect
        public IntPtr gameName; // Its folders' name when the game sets no appId; NULL for "game"
        public IntPtr relay; // Another relay's address; NULL for PURR_RELAY or the default
        // ...or the folder purr writes the game's libraries to (game-<n>, pack-<n>: purr unity), desktop only: the newest
        // is the game, and each newer one is swapped into the running match, as purr run's host does. A match on the
        // network the other program supplies (purr_embed_network_supply) goes on across it too, its `serial` and its
        // batches as they were; one on a network the game's own C registered starts over, that code being the build's.
        // A build that has to start the game over leaves this machine in what it was in: in no match where it was in none, in
        // a new match of its own where it ran one, and asking again for the one it had joined.
        public IntPtr libraryDir;
        // The PurrNet project a room on PurrLay belongs to, which its traffic is charged to: the
        // project's public key, as PurrNet's project link holds it; NULL for $PURR_PROJECT_KEY, or none: PurrLay's
        // anonymous development relay
        public IntPtr projectKey;
        // Every match of Main this machine starts of its own waits for the next purr_embed_frame or purr_embed_request, so
        // the other program can give its start an opening first (purr_embed_opening): the one the embed starts as it's
        // made (--start, or opened with --host), the game's Session.Start() and purr_embed_request's start of Main, and one
        // after a build that starts over; PurrEmbedStatus.start_held says one waits. So does a join with a pass (a match a
        // studio's server made): whoever comes first opens that one's room, with the opening given. Another match joined, one
        // from a checkpoint and one started in another scene don't wait, nor does any in a game with no command or whose Main
        // is local.
        public byte startHeld;
        // What a developer does to make a build where library_dir has none, in the other program's words ("press Play or
        // use Project > Tools > Cheetah: Build"), said after "there's no build of the game in <library_dir> yet; "; NULL
        // for purr's own command (purr unity)
        public IntPtr buildHint;
        // The other program is the editor its game is made in, and this is its Play mode: the match in a Consensus room is
        // changed from here too (purr_embed_match_field). Never for a build of the game
        public byte editor;
    }

    // purr_embed_touch, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    public unsafe partial struct PurrEmbedTouch
    {
        public const int Size = 16;

        public uint phase; // PurrTouchPhase
        public uint source; // The system's number for the finger while it touches
        public float x, y; // Logical pixels from the top left, y down
    }

    // purr_embed_input, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    public unsafe partial struct PurrEmbedInput
    {
        public const int TextMax = 32;
        public const int TouchMax = 32;
        public const int Size = 748;

        public fixed byte keys[16]; // Held keys, a bit each (1 << i % 8 in keys[i / 8]), in purr_keyboard's order
        public float mouseX, mouseY; // Where the cursor is: logical pixels from the top left, y down
        public float wheelX, wheelY; // This frame's scroll, y positive away from the user
        public float movedX, movedY; // This frame's movement while the cursor is locked, y down
        public uint mouseButtons; // A bit each, in purr_mouse's order: left, right, middle, back, forward
        public byte mouseLocked; // The window holds the cursor (the mouse's `locked` in Devices)
        public byte gamepad; // A gamepad is connected
        public byte touchscreen; // This machine has a touchscreen
        public byte pad;
        public float leftX, leftY, rightX, rightY; // Its sticks, -1 to 1, y down as gamepads report it
        public float leftTrigger, rightTrigger; // 0 to 1
        public uint gamepadButtons; // A bit each, in purr_gamepad's order, the d-pad's after
        public uint textCount; // Characters typed this frame, as Unicode code points
        public fixed uint text[TextMax];
        public uint touchCount; // This frame's touch events, in order
        public fixed byte touches[TouchMax * 16]; // PurrEmbedTouch each
        // Went down since the last frame: as `keys`, `mouse_buttons` and `gamepad_buttons` are laid out
        internal fixed byte keysPressed[16];
        internal uint mousePressed;
        internal uint gamepadPressed;
    }

    // purr_embed_status, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    public unsafe partial struct PurrEmbedStatus
    {
        internal const int RoomBytes = 64;
        internal const int TextBytes = 256;
        public const int Size = 480;

        public uint state; // PurrSessionState
        public uint reason; // PurrDisconnect: why its last match ended, while it is in none (and `message`)
        public uint player; // This machine's player (purr_player_id.id: index + 1), 0 for none
        public uint pingMs; // The network's round trip to the server
        public uint verifiedTick; // Ticks the server has confirmed
        public uint predictedTick; // Ticks run, predicted ones included
        public uint delayTicks; // Ticks this machine's input is delayed by
        // The times the server sent it the world again, by why, and the repairs it took in a world's place, each as
        // purr_client_status says it: `resyncs` after a confirmed tick came out otherwise on this machine, which has
        // the whole world (a fault: code that isn't deterministic, a world written from outside the simulation),
        // `world_resends` with nothing found wrong with its world (it fell more than four seconds behind, or the build
        // changed under the match; and every world sent again in a game whose players each see part of the world)
        public uint resyncs;
        public uint worldResends;
        public uint repairs;
        public ulong sentBytes; // Bytes sent and received over networks so far
        public ulong receivedBytes;
        public byte server; // This machine runs the server
        public byte open; // ...and other machines can join it
        // 1 while a Consensus room opens, the match going on meanwhile; 2 in one, whose match has no host among its players
        public byte consensus;
        public fixed byte pad[1];
        public fixed byte room[RoomBytes]; // The code others join the match by, as Session.room says; "" for none
        public fixed byte region[64]; // Where the Consensus room it's in is, like "france", as Session.region says; "" for none
        // What was said with `reason`: a kick's or a ban's message, the words of a network that failed
        // (purr_embed_network_failed), "" for none. Both are the game's Disconnected's, for code no handler of the
        // game's reaches, from that event until this machine is in a match again. In a match, why it couldn't be opened to
        // others, or why one open on this machine's port has no room (purr_platform_room_why).
        public fixed byte message[TextBytes];
        // The game asked to quit (Application.Quit): this program decides what that
        // is, such as ending itself, and the game goes on until it's destroyed
        public byte quit;
        // A start waits for its opening (PurrEmbedDesc.start_held): give it with purr_embed_opening before the next
        // purr_embed_frame or purr_embed_request, which start it. 1 for a match's start, and 2 for that of the Consensus
        // room the match this machine runs is being opened in, or left for with a pass: a new match in the scenes this one
        // has now
        public byte startHeld;
        // The match the session is in or last was, counted (purr_session_generation, wrapping): it changes as
        // another is started, joined, or taken over, so the other program tells a match that ended and another began
        // from one that went on, even across a frame where it was in both
        public ushort match;
        // Matches this machine has left, been sent out of or failed to join, counted (purr_session_status.disconnects,
        // wrapping): it goes up as the game's Disconnected is said, with `reason` and `message` beside it
        // (purr_embed_session_next has each one's own). A match left for another this machine starts or joins isn't counted
        public uint disconnects;
        // Predicted ticks it ran again in this match, after one went otherwise than it guessed (purr_client_status): what
        // predicting costs this machine beyond running each tick once
        public uint againTicks;
        // The counts above as they go, a second: measured over the frames' last PURR_EMBED_RATE_SECONDS and more, and 0
        // until this match has had that long
        internal uint sentRate; // Bytes a second
        internal uint receivedRate;
        internal uint againRate; // Ticks a second
        internal uint aheadTicks; // Ticks this machine has run past the last confirmed one
        // How far this machine is on its way into the match, 0 to 1, for a loading bar (purr_client_status): it never goes
        // back while one join lasts, and is 1 in the match
        public float joinProgress;
        public fixed byte padEnd[4];
    }

    // purr_embed_said, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    internal unsafe partial struct PurrEmbedSaid
    {
        public PurrSaidWeight weight;
        public PurrLogKind kind;
        public uint size; // The text's length in bytes
        // Where a line of the game's or an error of its code was said: the Purr file as the game was compiled (`#line`'s;
        // for a game of C#, the lowered Purr, whose map says which C# line wrote it) and its line. "" and 0 for a line of
        // the engine's own or of a game compiled with its names stripped
        public uint line;
        public byte* text; // UTF-8 and a NUL
        public byte* file;
    }

    // purr_embed_session_event, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    internal unsafe partial struct PurrEmbedSessionEvent
    {
        internal const int RoomBytes = 64;
        internal const int TextBytes = 256;
        public const int Size = 336;

        public uint kind; // PurrEmbedSessionKind
        public uint number;
        public uint request;
        public byte ok;
        public fixed byte pad[3];
        public fixed byte room[RoomBytes];
        public fixed byte text[TextBytes];
    }

    // purr_embed_travel, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    public unsafe partial struct PurrTravel
    {
        internal const int TextBytes = 128;
        public const int Size = 336;

        public PurrTravelState state;
        public uint first; // The first tick shown (the recording's start; tick n is the world after n ticks)...
        public uint kept; // ...the first shown at once, the ones before made again from the start...
        public uint last; // ...and the last: the match's latest, or the recording's last
        public uint shown; // The tick the frames show
        public uint tickRate; // Ticks a second
        // Replaying: ticks replayed and checked so far; the first whose world wasn't the recording's, and its hashes
        // (the recording's `expected`, this build's `got`); the first this build couldn't replay at all; 0 for none
        public uint checkedTo;
        public uint differs;
        public uint unreadable;
        public byte playing; // Replaying: it goes on at the tick rate (purr_embed_pause false)
        // 0 for the same simulation, 1 for another simulation with the same layout. Both check tick hashes.
        // 2 for another layout: worlds carry over by name and their old hashes no longer apply
        // (`checked` stays at `first`, `differs` 0).
        public byte otherBuild;
        public byte background; // Players of other machines are in the match: it goes on behind what's shown
        // Not a match this machine runs alone to record, 0. 1, 2: followed rather than recorded: the ticks this machine
        // had confirmed are kept and shown (`first` the first of them), and it can't be taken back or recorded from here.
        // 1: another machine's, in a game that hides state from its players, or a Consensus room's. 2: a sharded match,
        // here or elsewhere: each tick is its player's home shard's world with the other shards it followed beside it, and one this machine runs
        // alone really pauses and steps. 3: another machine's in a game that hides nothing, recorded here from what this
        // machine is sent, as its own would be (every tick since it joined, a recording to save), but not taken back
        public byte followed;
        public ulong hash; // The shown world's
        public ulong expected, got;
        public fixed byte whyBytes[TextBytes]; // Why it can't pause the match now, "" when it can
        public fixed byte refusedBytes[TextBytes]; // Why the last recording given to replay wasn't, "" when it was
        // A recording of another layout shown (`other_build` 2): what didn't carry over by name. Fields both layouts
        // have whose type changed to one they don't convert to (they start at their defaults), entities no storage of
        // this build takes, and waiting tasks whose code changed
        public uint fieldsReset;
        public uint entitiesDropped;
        public uint tasksDropped;
        internal PurrTravelCan can; // What would do something now, for the buttons of a program's own window: PurrTravelCan, or-ed
    }

    // purr_embed_checkpoint, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    internal unsafe partial struct PurrEmbedCheckpoint
    {
        internal const int LostBytes = 256;
        internal const int TextBytes = 512;
        public const int Size = 788;

        public uint tick; // The match's as it was saved, 0 where nothing was
        // Loaded in a build that lays its data out otherwise (`converted`): what didn't carry over by name. Fields both
        // have whose type changed to one they don't convert to (they start at their defaults), entities no storage of this
        // build takes, and waiting tasks whose code changed
        public uint fieldsReset;
        public uint entitiesDropped;
        public uint tasksDropped;
        public byte converted;
        public byte reopen; // Loaded, and the match was open to others: it's closed until it's opened again
        public fixed byte pad[2];
        public fixed byte lostBytes[LostBytes]; // "2 fields reset; 1 entity dropped with the scene Arena", "" for nothing
        public fixed byte saidBytes[TextBytes]; // "Saved <name>, at tick 41", "Loaded <name>, from tick 41, ...", or why not
    }

    // purr_embed_profile_totals, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    internal unsafe partial struct PurrEmbedProfileTotals
    {
        public const int Size = 48;

        public uint ticks; // Ticks measured
        public uint ticksAgain; // Among them, the ones this machine ran again after a correction (a client's rollback)
        public uint rollbacks; // The moments it ran ticks again at
        public uint pad;
        public double systemsMs; // Those ticks' systems
        public double afterMs; // ...what follows them in a tick
        public double againMs; // ...and both, of the ones run again
        public double rollbackMs; // What the rollbacks took whole: those, and finding, copying and checking the worlds they run on
    }

    // purr_embed_network, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    public unsafe partial struct PurrEmbedNetwork
    {
        internal const int TextBytes = 256;
        public const int Size = 276;

        public uint ask; // PurrNetworkAsk
        // Another number each time `ask`, `port` or `text` is said anew: every Open, Join, and every end of one (a
        // leave, a match that ended or failed). What the other program hands in names it, so that news of a network it
        // stopped never reaches the match that came after.
        public uint serial;
        public uint port; // _HOST: the port `Session.Open` said, 0 if unsaid. Consensus _JOIN: this build's player capacity.
        public uint datagram; // What purr_embed_network_supply said it carries
        public byte supplied; // The other program supplies the network (purr_embed_network_supply, or --network)
        public byte connected; // _JOIN: the connection to the host is made (purr_embed_network_peer): datagrams go out
        public byte moved; // The asking is of a match that changed hands: `text` is where it goes on, as its host said
        public byte migrates; // The game's matches change hands when their host goes: a host names who takes one over
        // _JOIN: what the game passed `Session.Join`, as it said it. _HOST: the code `Session.Open` gave the match, "" for
        // none (purr_embed_network_takes_codes). With `moved`, _HOST and _JOIN: what the host that went had passed
        // purr_embed_network_place as `where`
        public fixed byte text[TextBytes];
    }

    // purr_embed_check, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    public unsafe partial struct PurrEmbedCheck
    {
        public ulong id; // Names it to purr_embed_check_answer
        public byte* proof; // As the player's program gave it; until the next call of anything here that takes `e`
        public uint size;
        public uint peer; // The player's number on the network this program supplies; 0 on Purr's own
    }

    // The numbers of a view packet's bytes (purr/embed_game.h, purr/embed_view.h)
    internal static class PurrPacketNumbers
    {
        public const uint Magic = 0x56444954;
        public const uint Version = 6;
        public const uint Header = 48;
        public const uint Entity = 32;
        public const uint Section = 24;
        public const uint Event = 40;
        public const uint EventAgain = 4;
        public const uint None = 4294967295u;
        public const uint Again = 2147483648;
        public const uint Bytes = 512;
        public const uint Types = 32;
        public const uint Sent = 0;
        public const uint NoMatch = 1;
        public const uint TooBig = 2;
        public const uint TooOften = 3;
        public const uint TooMany = 4;
        public const uint NoRelay = 5;
        public const uint InMatch = 1;
        public const uint EntityOwnedByMe = 1;
        public const uint EntityOwned = 2;
        public const uint EntityLocal = 4;
        public const uint EventPredicted = 1;
        public const uint EventVerified = 2;
    }

    // What an event of a packet's was heard as (purr/events.h)
    internal static class PurrHeardAs
    {
        public const uint Predicted = 1;
        public const uint Verified = 2;
        public const uint Again = 4; // Beside either (purr_embed_hear_again)
    }
}
