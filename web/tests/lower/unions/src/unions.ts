// Types that say which values there are are kept as the values: a text, an i32 or an f32. A constant object is read by one of them.
import { Events, Input, Simulated, View, command, on, simulate, view, viewCall, type Devices, type Sender, type i32 } from "@purrnet/cheetah";
import { CONFIG, DAMAGE, NAMES, PRICES, SPEEDS, STATS, Side, Walk, type Kind, type Stat } from "./tables";

const MODES = ["idle", "run"] as const;
type Mode = (typeof MODES)[number];
type Turn = -1 | 0 | 1;
type Seed = i32;
type Group = Runner[];
interface Spot { kind: Kind; mode?: Mode; turn: Turn }
type Found = Spot | null;

export class Keys extends Input {
    turn: Turn = 0;
    walk: Walk.Slow | Walk.Fast = Walk.Slow;
    sample(devices: Devices) { this.turn = devices.keyboard.a.pressed ? -1 : 0; }
}

export class Runner extends Simulated {
    mode: Mode = "idle"; kind: Kind = "rat"; side = Side.Left; turn: Turn = 0; half: 0.5 | 1 = 1; seed: Seed = 3; walk = Walk.Slow;
    last: Mode | null = null; best?: Kind; found: Found = null; group: Group = []; key: keyof typeof SPEEDS = "orc";
    modes: Mode[] = []; count = new Map<Kind, i32>(); seen = new Set<Side>(); hp: i32 = 1; speed = 0; name = "";

    @on(Events.Started) static start() { Runner.spawn({ mode: "run", kind: "orc" }); }
    @command become(kind: Kind, side: Side, sender?: Sender) { this.kind = kind; this.side = side; }
    @viewCall say(mode: Mode) { document.title = mode; }
    @view show() { document.title = `${this.mode} ${this.side} ${STATS[this.kind].name}`; }

    @simulate tick(input: Keys) {
        this.turn = input.turn;
        this.mode = this.next(this.mode);
        this.say(this.mode);
        this.hp = STATS[this.kind].hp + (PRICES[this.hp] ?? 0);
        this.speed = SPEEDS[this.key] * (DAMAGE[this.kind][this.other()] ?? 1) + STATS[this.kind].gaps.length;
        this.name = NAMES[this.walk];
        this.turn = CONFIG.turns[this.side === Side.Left ? "left" : "right"];
        this.seed += CONFIG.stats[this.kind].hp;
        const stat: Stat = STATS[this.other()], at = stat.at;
        if (at) this.speed += at.y;
        this.found = { kind: this.kind, mode: "run", turn: -1 };
        this.count.set(this.kind, 1);
        this.seen.add(this.side);
        this.modes.push(this.mode);
        this.best = this.modes.includes("run") ? "rat" : undefined;
        const mode = this.mode;
        View(() => console.log(mode));
    }
    other(): Kind { return this.kind === "rat" ? "orc" : "rat"; }
    next(mode: Mode): Mode {
        switch (mode) {
            case "idle": return "run";
            case "run": return "idle";
        }
    }
}
