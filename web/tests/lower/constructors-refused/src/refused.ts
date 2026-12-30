// What a simulated class's constructor can't do, or can't be handed, each with what to write
import { defineEntity, Events, Input, local, MatchEvent, on, Physics3D, Simulated, Vec3, type f32, type i32, type PlayerID } from "@purrnet/cheetah";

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
    bright = this.glow > 1; // expect: PTS0003 includes: Glows's constructor uses glow, a @local field
    constructor() {
        super();
        this.glow = 1; // expect: PTS0003 includes: Give glow its start where it's declared, or set it in View(() => ...) or a @view.
    }
}
export class Page extends Simulated {
    hp: i32 = 1;
    wide: f32 = innerWidth; // expect: PTS0003
    constructor() { super(); document.title = "made"; } // expect: PTS0003 includes: Page's constructor uses document
}
export class Whole extends Simulated {
    hp: i32;
    constructor({ hp, speed }: Options) { super(); this.hp = hp + Math.trunc(speed); } // expect: PTS0002 includes: Write options: Options, and read options.speed in it
}
export class Many extends Simulated {
    count: i32;
    constructor(...all: i32[]) { super(); this.count = all.length; } // expect: PTS0002 includes: Take a list: all: i32[]
}
export class Bodied extends Simulated {
    constructor(body: Physics3D.Body) { super(); body.velocity = Vec3.up; } // expect: PTS0001 includes: Ask for it in a method, like @on(Events.Spawned) begin(body: Physics3D.Body)
}
export class Copied extends Simulated {
    constructor(public path: i32[]) { super(); }
}
export class Named extends Needs {
    constructor(public hp: f32) { super(1, 2); } // expect: PTS0008 includes: Give it the same type, or rename it in Named
}
export class Match2 extends Simulated { static count(): i32 { return 2; } }
export class Statics extends Simulated {
    static many: i32 = Match2.count(); // expect: PTS0002 includes: Give many its value in a static @on(Events.Started) method
    static first: Copied | null = new Copied([]); // expect: PTS0002
}
export abstract class Shape extends Simulated { constructor(public size: i32) { super(); } }
export class Square extends Shape {}

export class Hit extends MatchEvent {
    by: i32 = Match2.count(); // expect: PTS0002 includes: Give by its value where the event is sent
}
export class Move extends Input {
    x: f32 = 0;
    constructor() { super(); this.x = 1; } // expect: PTS0008 includes: Give each field its value where it's declared
}

export const Pair = defineEntity({ first: Needs, box: new Physics3D.BoxCollider({ size: Vec3.one }) });
export const Twins = defineEntity({ square: Square, glows: Glows });

export class Uses extends Simulated {
    list: i32[] = [];
    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) {
        Owned.spawn({ owner: e.player }); // expect: PTS0002 includes: Give it in one of them
    }
    @on(Events.Spawned) go() {
        Needs.spawn({ hp: 3 }); // expect: PTS0002 includes: Write new Needs(hp, speed) and set the rest on it, or give them defaults
        Pair.spawn(); // expect: PTS0002 includes: Give them defaults in the constructor, and set them here if they are fields
        new Needs(3); // expect: PTS0010 PTS0002
        Under.spawn({ position: Vec3.one }); // expect: PTS0002 includes: Set it on a line after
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
    second: i32[] = new Array(3); // expect: PTS0002 includes: Write a list, like [] or [1, 2].
}
