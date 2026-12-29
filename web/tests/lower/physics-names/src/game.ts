// A game's own classes with the names of the physics package's: each is its own, and the package's is written Box3D.Hit.
// compiler/tests/e2e/web_physics_names_run_test.c runs it
import { defineEntity, Events, MatchEvent, on, Physics3D, simulate, Simulated, Stages, before, Vec3, type i32 } from "@purrnet/cheetah";

export class Hit extends MatchEvent { damage: i32 = 1; }
export class Touched extends MatchEvent { by: i32 = 1; }
export class Part extends Simulated { a: i32 = 1; }
export class Box extends Simulated { size: i32 = 3; }
export class Body extends Simulated { limbs: i32 = 4; }
export interface RayHit { far: number; }
export enum BodyType { Thin, Wide }

export class Ball extends Simulated {
    bumps: i32 = 0;
    hurt: i32 = 0;
    fast = 0;
    meets: i32 = 0;
    near: i32 = 0;
    kind = BodyType.Wide;
    last: RayHit = { far: 0 };

    @on(Physics3D.Hit) bump(h: Physics3D.Hit) {
        this.bumps += 1;
        this.fast = h.speed;
        this.send(Hit, { damage: 2 });
    }
    @on(Physics3D.Touched) meet() { this.meets += 1; this.send(Touched, { by: 1 }); }
    @on(Hit) hit(h: Hit) { this.hurt += h.damage; }

    @before(Stages.Physics) @simulate look(body: Physics3D.Body) {
        const down = new Vec3(0, -20, 0);
        const ray = Physics3D.raycast(this.position, down, { ignore: this });
        if (ray !== null) this.last = { far: ray.fraction };
        this.near = Physics3D.overlap(new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }), body.position).length;
        for (const p of Part.findAll()) p.a += 1;
    }

    @on(Events.Started) static start() {
        Floor.spawn();
        Tower.spawn({ position: new Vec3(0, 3, 0) });
        Part.spawn();
        Box.spawn();
        Body.spawn();
    }
}

export const Floor = defineEntity({ body: new Physics3D.Body({ type: "static" }), box: new Physics3D.BoxCollider({ size: new Vec3(20, 1, 20) }) });
export const Tower = defineEntity({
    ball: Ball,
    body: new Physics3D.Body(),
    low: new Physics3D.BoxCollider(),
    high: new Physics3D.BoxCollider({ offset: new Vec3(0, 1, 0) }),
});
