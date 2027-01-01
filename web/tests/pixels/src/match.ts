// One game, counted in meters with y up or in the page's pixels (units.ts, which web/tests/pixels.mjs writes). Every number
// here is the page's, in pixels with y down, and p(), turn() and the like are how the match has it: so what the page shows
// is the same, or the setting has left something out.
import { defineEntity, type Devices, Events, Input, on, Physics2D, PlayerCamera, simulate, Simulated, Vec2, Vec3, type f32, type i32 } from "@purrnet/cheetah";
import { DOWN, METER } from "./units";

const UNIT: f32 = METER / 100; // What a pixel of the page is in the match

/** A place or a speed of the page's. */
function p(x: f32, y: f32): Vec2 { return new Vec2(x * UNIT, y * UNIT * DOWN); }
/** A turn clockwise on the page. */
function turn(by: f32): f32 { return by * DOWN; }

export class Pointer extends Input {
    at = Vec3.zero;
    sample({ camera, mouse }: Devices) { this.at = camera.screenToWorld(mouse.position, 10); }
}

export class Thing extends Simulated {
    kind: i32 = 0;
    hits: i32 = 0;
    slept: i32 = 0;

    @on(Physics2D.Hit) hit() { this.hits++; }
    @simulate push(body: Physics2D.Body) { if (this.kind === 6 && Match.ticks === 5) body.impulse = p(0.064 * 200, 0); }
    @simulate sleep(body: Physics2D.Body) { if (body.asleep && !this.slept) this.slept = Match.ticks; }
}

export class Hand extends Simulated {
    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) { Hand.spawn({ owner: e.player }); }
    @simulate point(pointer: Pointer) {
        Match.pointed = pointer.at;
        const seen = PlayerCamera.of(this.owner!);
        Match.seen = new Vec3(seen.position.x, seen.position.y, seen.size);
    }
}

export const Ground = defineEntity({
    thing: Thing,
    body: new Physics2D.Body({ type: "static" }),
    box: new Physics2D.BoxCollider({ size: new Vec2(460 * UNIT, 20 * UNIT) }),
});
// Nothing said: a meter wide
export const Plain = defineEntity({ thing: Thing, body: new Physics2D.Body(), box: new Physics2D.BoxCollider() });
// 0.064 kilograms, by the density it has where none is said
export const Box = defineEntity({ thing: Thing, body: new Physics2D.Body(), box: new Physics2D.BoxCollider({ size: new Vec2(32 * UNIT, 20 * UNIT) }) });
export const Ball = defineEntity({ thing: Thing, body: new Physics2D.Body(), circle: new Physics2D.CircleCollider({ radius: 12 * UNIT, bounce: 0.6 }) });
// A chain stops what comes from one side: as ground, its points go to the right in pixels and to the left in meters
export const Rope = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    chain: new Physics2D.ChainCollider({ points: [p(-90 * DOWN, 0), p(-30 * DOWN, 0), p(30 * DOWN, 0), p(90 * DOWN, 0)] }),
});
export const Hub = defineEntity({ body: new Physics2D.Body({ type: "static" }), circle: new Physics2D.CircleCollider({ radius: 4 * UNIT, trigger: true }) });

export class Match extends Simulated {
    static ticks: i32 = 0;
    static kinds: i32[] = [];
    static places: Vec2[] = [];
    static angles: f32[] = [];
    static normal = Vec2.zero;
    static pointed = Vec3.zero;
    static seen = Vec3.zero;

    @on(Events.Started) static open() {
        Ground.spawn({ position: p(230, 290) });
        Plain.spawn({ thing: { kind: 1 }, position: p(70, 120) });
        Box.spawn({ thing: { kind: 2 }, position: p(165, 100), angle: turn(0.5) });
        Ball.spawn({ thing: { kind: 3 }, position: p(200, 150), body: { velocity: p(10, 0) } });
        // Thirty meters a second, which nothing gets to that takes a pixel for a meter
        Ball.spawn({ thing: { kind: 4 }, position: p(0, -500), body: { velocity: p(3000, 0), gravityScale: 0 } });
        Box.spawn({ thing: { kind: 5 }, position: p(0, -400), body: { spin: turn(2), gravityScale: 0 } });
        Box.spawn({ thing: { kind: 6 }, position: p(0, -300), body: { gravityScale: 0 } });
        // A motor that turns an arm clockwise, one that lifts a box, a wheel that drives a cart, and a box on a spring
        Physics2D.hingeJoint(Hub.spawn({ position: p(330, 100) }), Box.spawn({ thing: { kind: 7 }, position: p(330, 100) }),
            { enableMotor: true, motorSpeed: turn(3), maxMotorTorque: 5 * METER * METER });
        Physics2D.sliderJoint(Hub.spawn({ position: p(390, 200) }), Box.spawn({ thing: { kind: 8 }, position: p(390, 200) }),
            { angleA: turn(-Math.PI / 2), angleB: turn(-Math.PI / 2), enableMotor: true, motorSpeed: 40 * UNIT, maxMotorForce: 5 * METER });
        const cart = Box.spawn({ thing: { kind: 9 }, position: p(290, 250) });
        for (const x of [-12, 12]) {
            const wheel = Ball.spawn({ thing: { kind: x < 0 ? 10 : 11 }, position: p(290 + x, 264) });
            Physics2D.wheelJoint(cart, wheel, { anchorA: p(x, 14), angleA: turn(Math.PI / 2), hertz: 5, enableMotor: true, motorSpeed: turn(2), maxMotorTorque: METER * METER });
        }
        Physics2D.distanceJoint(Hub.spawn({ position: p(440, 60) }), Box.spawn({ thing: { kind: 12 }, position: p(440, 90) }),
            { length: 40 * UNIT, hertz: 2, dampingRatio: 0.2 });
        Rope.spawn({ position: p(-200, 200) });
        Ball.spawn({ thing: { kind: 13 }, position: p(-200, 150) });
    }

    @simulate static note() {
        if (Match.ticks >= 240) return;
        Match.ticks++;
        const hit = Physics2D.raycast(p(10, 200), p(10, 320));
        if (hit) Match.normal = hit.normal;
    }

    @simulate static each(thing: Thing, body: Physics2D.Body) {
        if (Match.ticks >= 240 || !thing.kind) return;
        Match.kinds.push(thing.kind);
        Match.places.push(body.position);
        Match.angles.push(body.angle);
    }
}
