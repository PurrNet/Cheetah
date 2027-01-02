// What the lowering refuses, each at its line with its code (web/tests/lower.mjs): the message says what to write.
import * as THREE from "three";
import {
    after, before, command, Events, local, Match, MatchEvent, on, Session, simulate, Simulated, Stages, Vec3, verified, view, View, withOwnership, secret, type i32, type Sender,
} from "@purrnet/cheetah";

let pageCount = 0;
const TAU = Math.PI * 2;
const TICKS = 30;
export const TRANSIT_TICKS = 18 * TICKS;

export class Ferry extends Simulated {
    remaining: i32 = TRANSIT_TICKS; // Numeric field defaults follow references to other constants.

    @simulate static voyage() {}

    @simulate @after(Ferry) sail() { // expect: PTS0004 includes: @after(() => Ferry.voyage)
        this.remaining = TRANSIT_TICKS;
    }
}

export class ViewTime extends Simulated { score = 0; } // expect: PTS0006
export class Runner$ extends Simulated { score = 0; } // expect: PTS0006

export class Boom extends MatchEvent {
    size: i32 = 1;
    go() {} // expect: PTS0008
}

export class Ballot extends Simulated { vote: i32 = 0; }

export class Crate extends Simulated {
    tooMany: i32 = 2147483648; // expect: PTS0005
    hp: i32 = 3;
    speed = 1;
    name = "crate";
    list: number[] = [];
    other: number[] = [];
    grid: any[][] = []; // expect: PTS0001
    looseAny: any[] = []; // expect: PTS0001
    badMap = new Map<number, i32>(); // expect: PTS0001
    frozen: readonly any[][] = []; // expect: PTS0001
    pair: readonly [number, number] = [1, 2]; // expect: PTS0001
    tagged = "a\u0001b"; // expect: PTS0002
    later?: Date; // expect: PTS0001
    static start = Math.random(); // expect: PTS0002
    @local glow = 0;
    @local static shared = 0; // expect: PTS0004

    constructor() {
        super();
    }

    @simulate tick() {
        console.log("tick"); // expect: PTS0003
        this.hp = this.hp / 2; // expect: PTS0005
        pageCount += 1; // expect: PTS0003
        this.speed = TAU;
        this.glow = 1; // expect: PTS0002
        const scene = new THREE.Scene(); // expect: PTS0002
        if (this.position === Vec3.zero) return; // expect: PTS0002
        switch (this.hp) { case 1: this.hp = 2; case 2: break; } // expect: PTS0002
        switch (this.position) { default: break; } // expect: PTS0002 includes: switch doesn't work on
        this.hp = this.hp && true; // expect: PTS0002 PTS0010 includes: Both sides need the same type.
        this.draw(); // expect: PTS0007
        View(this.draw); // expect: PTS0002
        View(() => { this.hp = 1; }); // expect: PTS0009
        View(() => this.tick()); // expect: PTS0007
        View(() => {}, { verified: true } as never); // expect: PTS0010 PTS0002
        View({ verified: 1 === 1 }, () => {}); // expect: PTS0002
        this.send(Boom, { nope: 1 }); // expect: PTS0010 PTS0002
        Session.open(); // expect: PTS0003
        const mineNow = this.isOwner; // expect: PTS0002
        Match.timeScale = -1; // expect: PTS0002
        Match.timeScale = 2; // expect: PTS0002
        const purrSecret = 1; // expect: PTS0006
    }

    @simulate twice(n: number) {} // expect: PTS0004

    @local feel() {} // expect: PTS0004

    @on(Events.Started) @local static early() {} // expect: PTS0004

    @on(Events.PlayerJoined) @local welcome() {} // expect: PTS0004

    @on(Events.PlayerJoined) arrive(e: Events.PlayerJoined) {} // expect: PTS0004 includes: Make arrive static.
    @on(Events.PlayerLeft) depart(e: Events.PlayerLeft) {} // expect: PTS0004 includes: Make depart static.

    @on(Boom) @local shake(b: Boom) { this.hp = b.size; } // expect: PTS0009

    @on(Boom) @verified sure(b: Boom) {} // expect: PTS0004

    @on(Events.Shown) shownHere() {} // expect: PTS0004

    @on(Events.Hidden) @local static hiddenAll() {} // expect: PTS0004

    @command noSender(by: number) {} // expect: PTS0004

    @command @withOwnership static staticOwned() {} // expect: PTS0004

    @withOwnership notACommand() {} // expect: PTS0004
    @secret notSent() {} // expect: PTS0004 includes: @secret only works on a @command

    @simulate async badAsyncSim() {} // expect: PTS0004

    @command async badAsyncCmd(sender: Sender) {} // expect: PTS0004

    @simulate awaits() { this.badAwait(); }

    async badAwait() {
        await Promise.resolve(1); // expect: PTS0002
    }

    @on(Events.Spawned) static spawnedStatic() {} // expect: PTS0004

    @simulate @view both() {} // expect: PTS0004

    @view draw() {
        this.hp = 0; // expect: PTS0009
        this.tick(); // expect: PTS0007
    }

    wear(by: i32): i32 {
        this.hp -= by;
        return this.hp;
    }

    @command hurt(by: number, sender?: Sender) {
        if (sender === undefined) return; // expect: PTS0002
        this.hp -= Math.trunc(by * Match.deltaTime);
    }
}

export class Heavy extends Crate {
    override hurt(_by: number, _sender?: Sender) {} // expect: PTS0004
}

export class Shelf extends Simulated {
    items: i32[] = [];
    label = "";

    @simulate @after(Twice) below() {} // expect: PTS0004

    @simulate stack() {
        const shared = this.items;
        const copy = [...this.items];
        copy.push(1);
        const removed: i32 = copy.pop(); // expect: PTS0010
        this.items.sort(); // expect: PTS0002
        // @ts-expect-error Exercise the simulation diagnostic alongside TypeScript's array check.
        this.items.clear(); // expect: PTS0002 includes: this.items.length = 0
        const first = this.label[0];
        if (this.items === copy) return; // expect: PTS0002
        this.label = this.label.toUpperCase(); // expect: PTS0002
        const loose = []; // expect: PTS0001
        for (const n of []) this.items.push(n); // expect: PTS0001
        this.fill(this.items.splice(0, 2)); // (Which gives what it takes out)
        const n = this.items.push(2); // expect: PTS0002
        this.label = `at ${this.position}`; // expect: PTS0002
        this.items.length = 3; // expect: PTS0002
        this.fill(this.items);
        this.items = this.copied();
        if (this.label.localeCompare("b") < 0) return; // expect: PTS0002
        this.label = (2).toFixed(12); // expect: PTS0002
    }

    fill(given: i32[]) {
        given.push(1); // expect: PTS0002
        given[0] = 2; // expect: PTS0002
    }

    copied(): i32[] {
        return this.items; // expect: PTS0002
    }
}


export class Twice extends Simulated {
    x = 0;
    other: Crate | null = null;

    @simulate @after(Twice.prototype.go) twin() {} // expect: PTS0004

    @simulate @before(Twice) self() {} // expect: PTS0004

    @simulate @after(() => Twice.prototype.go) fine() {}

    @simulate @after(() => Twice.prototype.named) named() {} // expect: PTS0004

    @simulate @after(() => { return Twice.prototype.go; }) block() {} // expect: PTS0004

    @simulate @after(Crate.prototype.hurt) late() {} // expect: PTS0004

    @simulate @after(Shelf.prototype.stack, Boom) order() {} // expect: PTS0004

    @on(Boom) @after(Stages.Tick) static heard() {} // expect: PTS0004

    @command @before(Crate) sent() {} // expect: PTS0004

    @simulate @after(pageCount) counted() {} // expect: PTS0004

    @simulate go() {
        if (this.other !== null) this.other.hurt(1); // expect: PTS0007
        this.x = this.missing; // expect: PTS0010 PTS0002
    }
}

enum Way { Up, Down }

export class Turned extends Simulated {
    way = Way.Up;
    private pick(): number { return Math.random() * 2; }
    @simulate turn() { this.way = this.pick(); } // expect: PTS0005
}

// A variable whose own line is refused: nothing is said of the lines after it that use it
export class Left extends Simulated {
    hp: i32 = 1; name = ""; at: Vec3 = Vec3.zero;
    @simulate typed() { const day: Date = new Date(); if (day.getTime() > 0) this.hp = 1; } // expect: PTS0001
    @simulate made() { const day = new Date(); this.hp = day.getTime(); this.at = this.at.scale(day.getTime()); } // expect: PTS0002
    @simulate anything() { const all: any = 1; if (all > 0) this.hp = all; } // expect: PTS0001
    @simulate listed() { const all: unknown[] = []; all.push(1); this.hp = all.length; for (const one of all) this.hp += 1; } // expect: PTS0001
    @simulate keyed() { const keys = Object.keys(this.at); for (const key of keys) this.name += key; } // expect: PTS0003
    @simulate called() { let three = () => 3; this.hp = three(); } // expect: PTS0002
    @simulate reserved() { const purrHp = 1; this.hp = purrHp; } // expect: PTS0006
    @simulate one() { const day: Date = new Date(); this.hp = window.innerWidth; } // expect: PTS0001 PTS0003
}

export class Frozen extends Simulated {
    score: i32 = 0;
    @view static empty() {} // expect: PTS0004
    @view static mutate(state: Frozen) { state.score++; } // expect: PTS0009
    @on(Events.Shown) @local static reset(state: Frozen) { state.score = 0; } // expect: PTS0009
}
