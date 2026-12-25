// A method called on another object, and one a class under it overrides, wherever a call can stand: its value used, an
// object that is worked out, a task started, kept and awaited, and a command that calls what is overridden
import { command, Events, Match, on, Simulated, simulate, type i32, Vec3, type Sender } from "@purrnet/cheetah";

export class Crate extends Simulated {
    hp: i32 = 5;
    wear(by: i32): i32 { this.hp -= by; return this.hp; }
    left(): i32 { return this.hp; }
    /** Its name is the one the function that picks a `wear` would have. */
    wear_any(by: i32): i32 { return this.hp + by; }
    height(): number { return this.position.y; }
    size(by: i32): i32 { return by; }
    lift(by: number) { this.position = this.position.add(new Vec3(0, by, 0)); }
    async rot(by: i32): Promise<void> { await Match.nextTick(); this.hp -= by; }
    async count(by: i32): Promise<i32> { await Match.nextTick(); return this.hp + by; }
    async settle(): Promise<void> { await Match.nextTick(); this.wear(1); }
    /** What it calls is Chest's of a Chest, as in any method of theirs. */
    @command mend(by: i32, sender?: Sender) { if (sender === this.owner) this.hp += this.size(by); }
}

export class Chest extends Crate {
    gold: i32 = 1;
    override wear(by: i32): i32 { this.gold += 1; return super.wear(by * 2); }
    override size(by: i32): i32 { return by * 2 + this.gold; }
    override async rot(by: i32): Promise<void> { await super.rot(by); this.gold += 1; }
    override async count(by: i32): Promise<i32> { return this.gold + await super.count(by); }
}

/** Nothing spawns one: the calls are of the classes there are. */
export class Safe extends Crate {
    code: i32 = 7;
    override wear(_by: i32): i32 { return this.code; }
}

export class Mover extends Simulated {
    crate: Crate | null = null;
    x: i32 = 0;
    top = 0;

    pick(): Crate | null { return this.crate; }

    async run(): Promise<void> {
        if (this.crate === null) return;
        await this.crate.rot(2);
        this.x = await this.crate.count(3);
        this.crate.rot(1);
        this.crate.settle();
        this.x += await this.crate.count(1);
        await this.pick()!.settle();
    }

    @simulate go() {
        if (this.crate !== null) {
            this.x = this.crate.wear(1);
            this.crate.wear(2);
            this.x += this.crate.wear(1) + this.crate.left() * 2;
            this.crate.lift(0.5);
            this.top = this.crate.height();
        }
        this.pick()!.wear(3);
        this.x += this.pick()!.left() + this.pick()!.wear_any(1);
        if (Match.tick === 3) this.run();
    }

    /** What's passed is read before the call has the crate's place to change. */
    @simulate lifts() {
        if (this.crate !== null) this.crate.lift(this.crate.position.x);
    }

    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) {
        const chest = Chest.spawn({ owner: e.player });
        Mover.spawn({ crate: chest });
        Mover.spawn({ crate: Crate.spawn({}) });
    }
}
