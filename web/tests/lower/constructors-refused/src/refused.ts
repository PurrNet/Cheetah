// What a simulated class's constructor can't do, or can't be handed, each with what to write
import { defineEntity, Events, Input, local, Match, MatchEvent, on, Physics3D, simulate, Simulated, Vec3, type f32, type i32, type PlayerID } from "@purrnet/cheetah";

type Options = { hp: i32; speed: f32 };

export class Needs extends Simulated {
    constructor(public hp: i32, speed: f32) { super(); this.hp += speed > 1 ? 1 : 0; }
}
export class Owned extends Simulated {
    constructor(owner?: PlayerID) { super(); if (owner !== undefined) this.giveOwnership(owner); }
}
export class Under extends Simulated {
    constructor(on?: Needs) { super(); if (on) this.setParent(on); }
}
export class Glows extends Simulated {
    hp: i32 = 1;
    @local glow = 0;
    bright = this.glow > 1; // expect: PTS0003 includes: A constructor can't use glow, it's this machine's. Use it in an @on(Events.Shown) @local method.
    constructor() {
        super();
        this.glow = 1; // expect: PTS0003 includes: A constructor can't set glow, it's this machine's. Set it where it's declared.
    }
}
export class Page extends Simulated {
    hp: i32 = 1;
    wide: f32 = innerWidth; // expect: PTS0003
    constructor() { super(); document.title = "made"; } // expect: PTS0003 includes: A constructor can't use document. Use it in a @view.
}
export class Whole extends Simulated {
    hp: i32;
    constructor({ hp, ...rest }: Options) { super(); this.hp = hp + Math.trunc(rest.speed); } // expect: PTS0002 includes: A constructor can't take { hp, ...rest }. Write options: Options.
}
export class Many extends Simulated {
    count: i32;
    constructor(...all: [i32, i32]) { super(); this.count = all.length; } // expect: PTS0002 includes: A constructor can't take ...all. Take a list: all: i32[].
}
export class Bodied extends Simulated {
    constructor(body: Physics3D.Body) { super(); body.velocity = Vec3.up; } // expect: PTS0001 includes: A constructor can't take a Physics3D.Body. Ask for it in an @on(Events.Spawned) method.
}
export class Copied extends Simulated {
    constructor(public path: i32[]) { super(); }
}
export class Named extends Needs {
    constructor(public hp: f32) { super(1, 2); } // expect: PTS0008 includes: hp is a number here and an i32 in Needs. Use one type.
}
export class Match2 extends Simulated { static count(): i32 { return 2; } }
export class Statics extends Simulated {
    static many: i32 = Match2.count(); // expect: PTS0002 includes: Expected a constant number. Set many in a static @on(Events.Started) method.
    static first: Copied | null = new Copied([]); // expect: PTS0002
}
export abstract class Shape extends Simulated { constructor(public size: i32) { super(); } }
export class Square extends Shape {}

export class Hit extends MatchEvent {
    by: i32 = Match2.count(); // expect: PTS0002 includes: Expected a constant number. Set by where the event is sent.
}
export class Move extends Input {
    x: f32 = 0;
    constructor() { super(); this.x = 1; } // expect: PTS0008 includes: An input can't have a constructor. Set its fields where they're declared.
}

export const Pair = defineEntity({ first: Needs, box: new Physics3D.BoxCollider({ size: Vec3.one }) });
export const Twins = defineEntity({ square: Square, glows: Glows });

export class Uses extends Simulated {
    list: i32[] = [];
    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) {
        Owned.spawn({ owner: e.player }); // expect: PTS0002 includes: Owned's constructor sets the owner too. Set it in one place.
    }
    @on(Events.Spawned) go() {
        Needs.spawn({ hp: 3 }); // expect: PTS0002 includes: spawn can't give hp and speed to Needs's constructor. Use new Needs(hp, speed), or give them defaults.
        Pair.spawn(); // expect: PTS0002 includes: spawn can't give hp and speed to Needs's constructor. Give them defaults.
        new Needs(3); // expect: PTS0010 PTS0002
        Under.spawn({ position: Vec3.one }); // expect: PTS0002 includes: Under's constructor sets a parent, so this position is unclear. Set it on the next line.
        new Whole({ hp: 1, speed: 2 }); // (Said where its parameter is)
        new Many(1, 2);
        new Copied(this.list); // expect: PTS0002 includes: Copied.path gets a copy of this.list here
        this.list.push(1);
        new Shape(2); // expect: PTS0010 PTS0002
        this.glows();
    }
    glows() { for (const one of Glows.findAll()) one.hp++; }
}

// What a list and a Map start with is written another way
export class Filled extends Simulated {
    first: Map<string, i32> = new Map([["a", 1]]); // expect: PTS0002 includes: Add entries with .set(k, v).
    second: i32[] = new Array(3); // expect: PTS0002 includes: new Array doesn't work here. Write [] or [1, 2], or push to [] in a loop: for (let i = 0; i < 4; i++) list.push(0).
    third: i32[] = Array(3).fill(0); // expect: PTS0002 includes: Array(...) doesn't work here. Write [] or [1, 2], or push to [] in a loop: for (let i = 0; i < 4; i++) list.push(0).
    fourth: i32[] = [];
    @on(Events.Spawned) fill() {
        this.fourth = Array.from({ length: 4 }, () => 0); // expect: PTS0002 includes: Array.from doesn't work here. Write [] or [1, 2], or push to [] in a loop: for (let i = 0; i < 4; i++) list.push(0).
    }
}

// What a class has in the match is counted and gathered in a loop
export class Counts extends Simulated {
    many: i32 = 0;
    @simulate count() {
        this.many = Filled.findAll().length; // expect: PTS0002 includes: Count them: let count = 0; for (const one of Filled.findAll()) count++;
        const full = Filled.findAll().filter(f => f.fourth.length > 0); // expect: PTS0002 includes: Gather them first: const all: Filled[] = []; for (const one of Filled.findAll()) all.push(one);
    }
}

// An event sent to the whole match is heard by static methods: one object's own hears what is sent to it
export class Struck extends MatchEvent { by: i32 = 1; }
export class Rang extends MatchEvent { times: i32 = 1; }
export class Hull extends Simulated {
    hp: i32 = 10;
    @on(Struck) struck(e: Struck) { this.hp -= e.by; }
    @on(Rang) static rang(e: Rang, hull: Hull) { hull.hp -= e.times; }
    @simulate ram() {
        Match.send(Struck, { by: 2 }); // expect: PTS0002 includes: Hull.struck hears a Struck sent to its own Hull, and this one is sent to the whole match. Send it to one, hull.send(Struck, { ... }), or make struck static.
        Match.send(Rang); // expect: PTS0002 includes: Hull.rang hears a Rang sent to its own Hull, and this one is sent to the whole match. Send it to one, hull.send(Rang, { ... }), or take only the event in rang.
        this.send(Struck, { by: 1 });
    }
}
