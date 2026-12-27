// A query's `mask` says which layers it meets, whatever a body's own mask leaves out: a wall on layer 2 that meets only
// layer 2, asked after with no options, by its layer, by another and as one of layer 1.
// compiler/tests/e2e/web_queries_run_test.c runs it
import { defineEntity, Events, on, Physics3D, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Asker extends Simulated {
    any: i32 = 0;
    itsLayer: i32 = 0;
    another: i32 = 0;
    asLayer1: i32 = 0;

    @simulate look() {
        const from = new Vec3(-5, 0, 0), to = new Vec3(5, 0, 0);
        const ball = new Physics3D.SphereCollider({ radius: 0.25 });
        this.any = (Physics3D.raycast(from, to) ? 1 : 0) + Physics3D.raycastAll(from, to).length
            + (Physics3D.cast(ball, from, to) ? 1 : 0) + Physics3D.castAll(ball, from, to).length + Physics3D.overlap(ball, Vec3.zero).length;
        this.itsLayer = (Physics3D.raycast(from, to, { mask: 2 }) ? 1 : 0) + Physics3D.raycastAll(from, to, { mask: 2 }).length
            + (Physics3D.cast(ball, from, to, { mask: 2 }) ? 1 : 0) + Physics3D.castAll(ball, from, to, { mask: 2 }).length
            + Physics3D.overlap(ball, Vec3.zero, { mask: 2 }).length;
        this.another = (Physics3D.raycast(from, to, { mask: 1 }) ? 1 : 0) + Physics3D.overlap(ball, Vec3.zero, { mask: 1 }).length;
        this.asLayer1 = (Physics3D.raycast(from, to, { category: 1, mask: 2 }) ? 1 : 0)
            + Physics3D.overlap(ball, Vec3.zero, { category: 1 }).length;
    }

    @on(Events.Started) static start() {
        Eye.spawn({ position: new Vec3(0, 50, 0) });
        Wall.spawn({ position: new Vec3(0, 0, 0) });
    }
}

export const Eye = defineEntity({ asker: Asker });
export const Wall = defineEntity({ body: new Physics3D.Body({ type: "static", layer: 2, mask: 2 }), box: new Physics3D.BoxCollider({ size: new Vec3(1, 2, 1) }) });
