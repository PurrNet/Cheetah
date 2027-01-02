// Written by tools/embed_api.mjs from platform/include/purr/embed.h and the headers it names: change those, and run it.
// How the program's memory lies, for the page that reads it there. All of it is little-endian.

/** Where the fields of purr_embed_touch are, in bytes: each of purr_embed_input's touches. */
export const TOUCH_AT = {
    phase: 0, source: 4, x: 8, y: 12,
} as const;
export const TOUCH_SIZE = 16;

/** Where the fields of purr_embed_input are, in bytes. */
export const INPUT_AT = {
    keys: 0, mouseX: 16, mouseY: 20, wheelX: 24, wheelY: 28, movedX: 32, movedY: 36, mouseButtons: 40,
    mouseLocked: 44, gamepad: 45, touchscreen: 46, leftX: 48, leftY: 52, rightX: 56, rightY: 60, leftTrigger: 64,
    rightTrigger: 68, gamepadButtons: 72, textCount: 76, text: 80, touchCount: 208, touches: 212, keysPressed: 724,
    mousePressed: 740, gamepadPressed: 744,
} as const;
export const INPUT_SIZE = 748;
/** How many each of its arrays holds. */
export const INPUT_ROOM = { keys: 16, text: 32, touches: 32, keysPressed: 16 } as const;

/** Where the fields of purr_embed_status are, in bytes. */
export const STATUS_AT = {
    state: 0, reason: 4, player: 8, pingMs: 12, verifiedTick: 16, predictedTick: 20, delayTicks: 24, resyncs: 28,
    worldResends: 32, repairs: 36, sentBytes: 40, receivedBytes: 48, server: 56, open: 57, consensus: 58, room: 60,
    region: 124, message: 188, quit: 444, startHeld: 445, match: 446, disconnects: 448, againTicks: 452,
    sentRate: 456, receivedRate: 460, againRate: 464, aheadTicks: 468, joinProgress: 472,
} as const;
export const STATUS_SIZE = 480;
/** How many each of its arrays holds. */
export const STATUS_ROOM = { room: 64, region: 64, message: 256 } as const;

/** Where the fields of purr_embed_session_event are, in bytes. */
export const SESSION_EVENT_AT = {
    kind: 0, number: 4, request: 8, ok: 12, room: 16, text: 80,
} as const;
export const SESSION_EVENT_SIZE = 336;
/** How many each of its arrays holds. */
export const SESSION_EVENT_ROOM = { room: 64, text: 256 } as const;

/** Where the fields of purr_embed_travel are, in bytes. */
export const TRAVEL_AT = {
    state: 0, first: 4, kept: 8, last: 12, shown: 16, tickRate: 20, checked: 24, differs: 28, unreadable: 32,
    playing: 36, otherBuild: 37, background: 38, followed: 39, hash: 40, expected: 48, got: 56, why: 64,
    refused: 192, fieldsReset: 320, entitiesDropped: 324, tasksDropped: 328, can: 332,
} as const;
export const TRAVEL_SIZE = 336;
/** How many each of its arrays holds. */
export const TRAVEL_ROOM = { why: 128, refused: 128 } as const;

/** Where the fields of purr_embed_checkpoint are, in bytes. */
export const CHECKPOINT_AT = {
    tick: 0, fieldsReset: 4, entitiesDropped: 8, tasksDropped: 12, converted: 16, reopen: 17, lost: 20, said: 276,
} as const;
export const CHECKPOINT_SIZE = 788;
/** How many each of its arrays holds. */
export const CHECKPOINT_ROOM = { lost: 256, said: 512 } as const;

/** Where the fields of purr_embed_profile_totals are, in bytes. */
export const PROFILE_TOTALS_AT = {
    ticks: 0, ticksAgain: 4, rollbacks: 8, systemsMs: 16, afterMs: 24, againMs: 32, rollbackMs: 40,
} as const;
export const PROFILE_TOTALS_SIZE = 48;

/** Where the fields of purr_embed_network are, in bytes. */
export const NETWORK_AT = {
    ask: 0, serial: 4, port: 8, datagram: 12, supplied: 16, connected: 17, moved: 18, migrates: 19, text: 20,
} as const;
export const NETWORK_SIZE = 276;
/** How many each of its arrays holds. */
export const NETWORK_ROOM = { text: 256 } as const;

/** purr_embed_weight. */
export const SaidWeight = {
    Line: 0, Warning: 1, Error: 2, Quiet: 3,
} as const;
export type SaidWeight = (typeof SaidWeight)[keyof typeof SaidWeight];

/** purr_embed_log_kind. */
export const LogKind = {
    Game: 1, Problem: 2, Reloaded: 3, StartedOver: 4, Notice: 5, GameError: 6,
} as const;
export type LogKind = (typeof LogKind)[keyof typeof LogKind];

/** purr_console_mode. */
export const ConsoleMode = {
    Run: 0, Hint: 1, Next: 2, Previous: 3, Up: 4, Down: 5, Submit: 6, Open: 7, Shortcut: 8, Dump: 9, Restore: 10,
    Local: 11, ClearLocals: 12, LocalOk: 13, Keys: 14,
} as const;
export type ConsoleMode = (typeof ConsoleMode)[keyof typeof ConsoleMode];

/** purr_embed_work_state. */
export const WorkState = {
    Unknown: 0, Pending: 1, Result: 2, Refused: 3,
} as const;
export type WorkState = (typeof WorkState)[keyof typeof WorkState];

/** purr_embed_session_kind. */
export const SessionKind = {
    Connected: 1, Disconnected: 2, Room: 3, Joined: 4, Left: 5, Host: 6, Asked: 7,
} as const;
export type SessionKind = (typeof SessionKind)[keyof typeof SessionKind];

/** purr_embed_words_kind. */
export const Words = {
    Session: 0, Travel: 1, TravelNote: 2,
} as const;
export type Words = (typeof Words)[keyof typeof Words];

/** purr_embed_travel_state, by its number. */
export const TRAVEL_STATES = ["off", "none", "live", "paused", "replay"] as const;

/** PURR_TRAVEL_CAN_*. */
export const TravelCan = {
    Pause: 1, Back: 2, Step: 4, Continue: 8, Save: 16, Open: 32,
} as const;
export type TravelCan = (typeof TravelCan)[keyof typeof TravelCan];

/** PURR_EMBED_NETWORK_*. */
export const NetworkAsk = {
    Idle: 0, Host: 1, Join: 2,
} as const;
export type NetworkAsk = (typeof NetworkAsk)[keyof typeof NetworkAsk];

/** purr_embed_who. */
export const Who = {
    Anyone: 0, Checked: 1, Network: 2,
} as const;
export type Who = (typeof Who)[keyof typeof Who];

/** purr_packet_kind. */
export const SectionKind = {
    Component: 1, Singleton: 2, ComponentLocal: 3, SingletonLocal: 4, Strings: 5, Events: 6,
} as const;
export type SectionKind = (typeof SectionKind)[keyof typeof SectionKind];

/** purr_session_state, by its number. */
export const SESSION_STATES = ["offline", "connecting", "connected"] as const;

/** purr_disconnect_reason, by its number. */
export const DISCONNECT_REASONS = ["left", "timed-out", "wrong-build", "server-left", "failed", "ended", "kicked", "banned", "full", "closed", "denied"] as const;

/** purr_session_request_kind. */
export const SessionRequest = {
    Start: 1, Join: 2, Connect: 3, Leave: 4, Open: 5, Close: 6, Kick: 7, KickAll: 8, End: 9, Ban: 13, Unban: 14,
} as const;
export type SessionRequest = (typeof SessionRequest)[keyof typeof SessionRequest];

/** purr_touch_phase. */
export const TouchPhase = {
    Began: 0, Moved: 1, Ended: 2, Canceled: 3,
} as const;
export type TouchPhase = (typeof TouchPhase)[keyof typeof TouchPhase];

// The numbers of a view packet's bytes (purr/embed_game.h, purr/embed_view.h)
export const PACKET_MAGIC = 0x56444954;
export const PACKET_VERSION = 6;
export const PACKET_HEADER = 48;
export const PACKET_ENTITY = 32;
export const PACKET_SECTION = 24;
export const PACKET_EVENT = 40;
export const PACKET_EVENT_AGAIN = 4;
export const PACKET_NONE = 0xffffffff;
export const PACKET_AGAIN = 2147483648;
export const PACKET_BYTES = 512;
export const PACKET_TYPES = 32;
export const PACKET_SENT = 0;
export const PACKET_NO_MATCH = 1;
export const PACKET_TOO_BIG = 2;
export const PACKET_TOO_OFTEN = 3;
export const PACKET_TOO_MANY = 4;
export const PACKET_NO_RELAY = 5;
export const PACKET_IN_MATCH = 1;
export const PACKET_ENTITY_OWNED_BY_ME = 1;
export const PACKET_ENTITY_OWNED = 2;
export const PACKET_ENTITY_LOCAL = 4;
export const PACKET_EVENT_PREDICTED = 1;
export const PACKET_EVENT_VERIFIED = 2;
/** What an event of a packet's was heard as (purr/events.h). */
export const HEARD_PREDICTED = 1, HEARD_VERIFIED = 2;
