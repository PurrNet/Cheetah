// What a method can do with an entity it has just spawned: read and change its fields, its place, its body and its wheels, and call
// its methods, by any name it has. compiler/tests/e2e/web_made_run_test.c runs it
import { defineEntity, Events, Match, on, Physics3D, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class PuckState extends Simulated {
    number: i32 = 0;
    hits: i32 = 0;
    /** What it finds as it begins. */
    began = Vec3.zero;
    hitsThen: i32 = 0;

    @on(Events.EarlySpawned) begin(body: Physics3D.Body) {
        this.began = body.velocity;
        this.hitsThen = this.hits;
    }

    hit() { this.hits++; }
    struck(by: i32): i32 {
        this.hits += by;
        return this.hits;
    }
}

export const Puck = defineEntity({
    puck: PuckState,
    body: new Physics3D.Body({ mass: 10, gravityScale: 0 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
});

export const Cart = defineEntity({
    cart: PuckState,
    body: new Physics3D.Body({ mass: 100, gravityScale: 0 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
    wheel: new Physics3D.WheelCollider({ center: new Vec3(0, -0.5, 0) }),
});

export class Mark extends Simulated {
    hp: i32 = 1;
    next: Mark | null = null;
    /** It moves itself, and spawns another beside it. */
    grow(by: i32): Mark {
        this.hp += by;
        this.position = new Vec3(this.position.x + 1, 0, 0);
        const beside = Mark.spawn({ hp: this.hp });
        beside.next = this;
        return beside;
    }
}

export class Thrower extends Simulated {
    ticks: i32 = 0;
    puck: PuckState | null = null;
    mark: Mark | null = null;
    marks: Mark[] = [];
    seen: i32 = 0;
    speed = 0;
    place = Vec3.zero;
    torque = 0;
    later: i32 = 0;
    struck: i32 = 0;
    grown: Mark | null = null;

    @simulate go() {
        this.ticks++;
        if (this.ticks !== 1) return;

        const puck = Puck.spawn({ position: new Vec3(0, 0, 0) });
        this.puck = puck.puck;
        puck.puck.number = 1;
        puck.body.velocity = new Vec3(3, 0, 0);
        this.puck.hits += 2;
        this.seen = this.puck.hits;
        this.speed = puck.body.velocity.x;

        // One held still, whose mass is another, and put elsewhere
        const still = Puck.spawn({ position: new Vec3(0, 10, 0), puck: { number: 2 } });
        still.body.velocity = new Vec3(9, 0, 0);
        this.stop(still.puck);
        still.body.type = "kinematic";
        still.position = new Vec3(0, 20, 0);
        this.place = still.position;

        const cart = Cart.spawn({ position: new Vec3(0, 40, 0), cart: { number: 3 } });
        cart.wheel.motorTorque = 25;
        this.torque = cart.wheel.motorTorque;

        // Several, from a list
        for (let i = 0; i < 3; i++) this.marks.push(Mark.spawn({ hp: i }));
        for (const mark of this.marks) mark.hp += 10;
        this.mark = this.marks[2]!;
        this.mark.next = Mark.spawn();
        this.mark.next.hp = 50;
        this.mark.position = new Vec3(7, 0, 0);
        const alias = this.mark;
        alias.hp++;
        Mark.spawn().hp = 90;

        // By its own methods, by any name it has, and by a method that spawns another
        const fifth = Puck.spawn({ position: new Vec3(0, 80, 0), puck: { number: 5 } });
        fifth.puck.hit();
        const its = fifth.puck;
        this.struck = its.struck(2) * 10 + Mark.spawn({ hp: 60 }).grow(1).hp;
        this.grown = Mark.spawn({ hp: 70 }).grow(2);
        this.grown.grow(3);
    }

    stop(puck: PuckState) { puck.hits = 100; }

    @on(Events.EarlySpawned) async then() {
        const puck = Puck.spawn({ position: new Vec3(0, 60, 0), puck: { number: 4 } });
        puck.puck.hits = 5;
        await Match.nextTick();
        puck.puck.hit();
        this.later = puck.puck.hits;
    }

    @on(Events.Started) static start() { Thrower.spawn(); }
}
