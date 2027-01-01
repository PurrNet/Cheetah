// A match that counts in the page's pixels, y down: what the physics is told of it, and what each part of it has where the
// game leaves it out (purr({ pixels: true }), settings.json)
import { defineEntity, type Devices, Events, Input, on, Physics2D, simulate, Simulated, Vec2, Vec3, type f32 } from "@purrnet/cheetah";

export class Aim extends Input {
    at = Vec3.zero;

    sample({ camera, mouse }: Devices) {
        this.at = camera.screenToWorld(mouse.position, 10);
    }
}

export class Crate extends Simulated {
    fell: f32 = 0;

    @simulate drop(body: Physics2D.Body) {
        this.fell = body.position.y;
    }
}

export class Ship extends Simulated {}

export const CrateBody = defineEntity({ crate: Crate, body: new Physics2D.Body(), box: new Physics2D.BoxCollider() });
export const Small = defineEntity({
    crate: Crate,
    body: new Physics2D.Body({ sleepSpeed: 20 }),
    box: new Physics2D.BoxCollider({ size: new Vec2(32, 48), density: 0.001 }),
});
export const Ball = defineEntity({ body: new Physics2D.Body({ type: "dynamic" }), circle: new Physics2D.CircleCollider() });
export const Pill = defineEntity({ body: new Physics2D.Body(), capsule: new Physics2D.CapsuleCollider({ radius: 12 }) });
export const Wedge = defineEntity({
    body: new Physics2D.Body(),
    left: new Physics2D.PolygonCollider({ points: [new Vec2(0, 0), new Vec2(40, 0), new Vec2(40, -40)] }),
    right: new Physics2D.PolygonCollider({ points: [new Vec2(40, 0), new Vec2(80, 0), new Vec2(40, -40)] }),
});
export const Wall = defineEntity({ body: new Physics2D.Body({ type: "static" }), line: new Physics2D.SegmentCollider() });
export const ShipBody = defineEntity({
    ship: Ship,
    body: new Physics2D.Body(),
    deck: new Physics2D.TilemapCollider({ columns: 2, rows: 2, tileSize: new Vec2(16, 16), solid: [1, 0, 1, 1] }),
});
export const Ground = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    tiles: new Physics2D.TilemapCollider({ columns: 8, rows: 2, tileSize: new Vec2(16, 16) }),
});

export class Level extends Simulated {
    static under: f32 = 0;

    @on(Events.Started) static open() {
        const a = CrateBody.spawn({ position: new Vec2(100, 20) });
        const b = Small.spawn({ position: new Vec2(200, 20), body: { sleepSpeed: 0 } });
        Ball.spawn({ position: new Vec2(300, 20) });
        Pill.spawn({ position: new Vec2(400, 20) });
        Wedge.spawn({ position: new Vec2(500, 20) });
        Wall.spawn({ position: new Vec2(600, 200) });
        ShipBody.spawn({ position: new Vec2(700, 20) });
        Ground.spawn({ position: new Vec2(0, 300) }).tiles.setSolid(1, 0, true);
        Physics2D.distanceJoint(a, b);
        Physics2D.distanceJoint(a, b, { length: 90, hertz: 2 });
        Physics2D.hingeJoint(a, b, { enableMotor: true, motorSpeed: 2, maxMotorTorque: 5000 });
        Physics2D.gravity = new Vec2(0, 600);
    }

    @simulate static look() {
        const near = Physics2D.overlap(new Physics2D.CircleCollider({ radius: 40 }), new Vec2(100, 20));
        Level.under = near.length;
    }
}
