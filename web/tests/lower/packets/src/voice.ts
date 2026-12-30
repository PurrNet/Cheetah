// What the page sends others' pages beside the match (Session.sendPacket). None of it is the match's: the game has no trace
// of a packet, of its fields, nor of what a simulated class keeps for them. web/tests/packets.mjs sends and reads these.
import { MatchPacket, noPlayer, Quat, Vec3, type f32, type i32, type PlayerID } from "@purrnet/cheetah";
import type { Speaker } from "./speaker.js";
import { Ping as Marker, type Slot } from "./things.js";
import * as Things from "./things.js";

export class VoiceFrame extends MatchPacket {
    sequence: i32 = 0;
    data = new Uint8Array();
    static readonly rate = 48000;
    #decoded: Float32Array | null = null;

    get seconds(): number { return this.data.length / VoiceFrame.rate; }
    decoded(): Float32Array { return this.#decoded ??= new Float32Array(this.data.length); }
}

enum Channel { Team, Everyone = 4 }
enum Shade { Light = "light", Dark = "dark" }
type Health = i32;
interface Place { readonly at: Vec3; turn: Quat; near?: Place }
interface Pair<T> { a: T; b: T }

export class Everything extends MatchPacket {
    yes = true;
    whole: Health = 0;
    float: f32 = 0;
    number = 0;
    large = 0n;
    text = "";
    who: PlayerID = noPlayer;
    channel = Channel.Team;
    shade: Shade = Shade.Light;
    pose: "idle" | "run" | null = null;
    place: Place = { at: Vec3.zero, turn: Quat.identity };
    slots: Slot[] = [];
    marker: Marker | null = null;
    whole2 = new Things.Whole(1);
    scores = new Map<PlayerID, i32>();
    heard: Set<string> = new Set();
    named: Record<string, f32> = {};
    pair: Pair<i32> = { a: 0, b: 0 };
    both: [i32, string] = [0, ""];
    samples: readonly f32[] = [];
    floats = new Float32Array(0);
    on: Date = new Date(0);
    maybe?: i32;
    either: string | Vec3 = "";
    anything: unknown = null;
    speaker: Speaker | null = null;
    #page = 0;

    constructor(readonly made: i32 = 0) { super(); }
    page(): number { return ++this.#page; }
}

/** For others to extend: no packet of its own. */
export abstract class Numbered<T> extends MatchPacket {
    number: i32 = 0;
    value!: T;
}

export class NumberedText extends Numbered<string> {
    readonly words: string;
    constructor(words: string) { super(); this.words = words; }
}

export const Unnamed = class extends MatchPacket { a: i32 = 1 };

export namespace Radio {
    export class Frame extends MatchPacket { b: i32 = 2 }
}
