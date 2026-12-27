// A query's `mask` says which layers it meets, whatever a body's own mask leaves out: a wall on layer 2 that meets only
// layer 2, asked after with no options, by its layer, by another and as one of layer 1.
// compiler/tests/e2e/web_queries2d_run_test.c runs it
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2, Vec3, type i32 } from "@purrnet/cheetah";

export class Asker extends Simulated {
    any: i32 = 0;
    itsLayer: i32 = 0;
    another: i32 = 0;
    asLayer1: i32 = 0;

    @simulate look() {
        const from = new Vec2(-5, 0), to = new Vec2(5, 0);
        const ball = new Physics2D.CircleCollider({ radius: 0.25 });
        this.any = (Physics2D.raycast(from, to) ? 1 : 0) + Physics2D.raycastAll(from, to).length
            + (Physics2D.cast(ball, from, to) ? 1 : 0) + Physics2D.castAll(ball, from, to).length + Physics2D.overlap(ball, Vec2.zero).length
            + Physics2D.overlapPoint(Vec2.zero).length;
        this.itsLayer = (Physics2D.raycast(from, to, { mask: 2 }) ? 1 : 0) + Physics2D.raycastAll(from, to, { mask: 2 }).length
            + (Physics2D.cast(ball, from, to, { mask: 2 }) ? 1 : 0) + Physics2D.castAll(ball, from, to, { mask: 2 }).length
            + Physics2D.overlap(ball, Vec2.zero, { mask: 2 }).length;
        this.another = (Physics2D.raycast(from, to, { mask: 1 }) ? 1 : 0) + Physics2D.overlap(ball, Vec2.zero, { mask: 1 }).length;
        this.asLayer1 = (Physics2D.raycast(from, to, { category: 1, mask: 2 }) ? 1 : 0)
            + Physics2D.overlap(ball, Vec2.zero, { category: 1 }).length;
    }

    @on(Events.Started) static start() {
        Eye.spawn({ position: new Vec3(0, 50, 0) });
        Wall.spawn({ position: new Vec3(0, 0, 0) });
    }
}

export const Eye = defineEntity({ asker: Asker });
export const Wall = defineEntity({ body: new Physics2D.Body({ type: "static", layer: 2, mask: 2 }), box: new Physics2D.BoxCollider({ size: new Vec2(1, 2) }) });
