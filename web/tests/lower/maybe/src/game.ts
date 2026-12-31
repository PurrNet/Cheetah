import {
    command, Events, Input, local, MatchEvent, on, simulate, Simulated, Vec3, View, viewCall, worker,
    type Devices, type f32, type i32, type PlayerID, type Sender,
} from "@purrnet/cheetah";

/** A struct with values that may be missing: `{ item: "sword" }` leaves out the others. */
type Slot = { item: string; count?: i32; from: Vec3 | null; owner?: PlayerID };

export class Dropped extends MatchEvent {
    slot?: Slot;
    at: Vec3 | null = null;
}

export class Aim extends Input {
    at?: Vec3;
    pick: i32 | null = null;

    sample(devices: Devices) {
        this.at = devices.keyboard.space.down ? new Vec3(1, 0, 0) : undefined;
        this.pick = devices.keyboard.digit1.down ? 1 : null;
    }
}

export class Chest extends Simulated {
    static opened?: i32;
    static last: string | null = null;

    // What a field may be without, and what `!` says is set before it's read
    best?: f32;
    slots: Slot[] = [{ item: "key" , from: null }, { item: "coin", count: 5, from: Vec3.up }];
    held?: Slot;
    path?: Vec3[];
    names: Map<i32, string> | null = null;
    other: Chest | undefined;
    later!: i32;
    speed: f32 = 0;

    @on(Events.Started) static start() {
        const first = Chest.spawn({ held: { item: "map", from: null }, best: 2 });
        Chest.spawn({ other: first, names: new Map(), path: undefined });
    }

    @on(Events.EarlySpawned) early() {
        this.later = 3;
    }

    /** One a call may leave out, one with a default, and one that may be null. */
    open(by?: Chest, count: i32 = this.later, note: string | null = null): i32 | undefined {
        if (!by) return;
        this.held = { item: note ?? "nothing", count, from: by.held?.from ?? null };
        return count > 0 ? count : undefined;
    }

    @simulate tick(aim: Aim) {
        const at = aim.at ?? Vec3.zero;
        if (this.best === undefined || at.x > this.best) this.best = at.x;
        const slot = this.slots[aim.pick ?? 0];
        if (slot?.count) slot.count -= 1;
        this.speed = this.open(this.other, undefined, "it") ?? 0;
        this.path ??= [];
        this.path.push(at);
        if (this.speed) this.send(Dropped, { slot: { item: "rope", from: at } });
        this.send(Dropped, {});
        this.shake();
        this.shake(0.5);
        this.shake(this.best, this.slots[0]!.count);
    }

    @on(Dropped) dropped(e: Dropped) {
        Chest.last = e.slot?.item ?? null;
        Chest.opened = (Chest.opened ?? 0) + 1;
        if (e.at !== null) this.best = e.at.y;
    }

    @command take(count?: i32, note: string = "none", from: Vec3 | null = null, sender?: Sender) {
        this.slots.push({ item: note, count, from, owner: sender });
    }

    @viewCall shake(by?: f32, times: i32 = 2, from: Vec3 | null = null, to: Vec3 = new Vec3(0, 1, 0)) {}

    @worker static async scored(seed: i32, bonus?: i32, scale: f32 = 2): Promise<f32 | null> {
        return seed > 3 ? seed * scale + (bonus ?? 0) : null;
    }

    @on(Events.Shown) @local async shown() {
        const score = await Chest.scored(4);
        const more = await Chest.scored(4, this.later);
        if (more !== null) document.title = `${this.held?.item ?? "none"} ${score ?? 0} ${more}`;
    }

    @simulate shows() {
        const best = this.best, from = this.held?.from ?? null, name = this.other?.held?.item;
        View(() => { document.title = `${best ?? 0} ${from?.x ?? 1} ${name ?? "none"}`; });
    }
}
