// How fast bodies spin at most: the world's limit and one body's own, where it's defined, where it's spawned and as the game runs.
import { defineEntity, Events, on, Physics3D, simulate, Simulated, view, Vec3, type f32 } from "@purrnet/cheetah";

export class Wheel extends Simulated {
    most: f32 = 0;

    @simulate tire(body: Physics3D.Body) {
        this.most = body.maxAngularVelocity;
        if (this.most > 1) body.maxAngularVelocity -= 1;
        for (const other of Top.findAll()) other.body.maxAngularVelocity = Physics3D.maxAngularVelocity / 2;
    }

    @view static show(wheel: Wheel, body: Physics3D.Body) { console.log(wheel.most, body.maxAngularVelocity); }

    @on(Events.Started) static start() {
        Physics3D.maxAngularVelocity = 50;
        Top.spawn();
        Top.spawn({ position: Vec3.up, body: { maxAngularVelocity: 20 } });
    }
}

export const Top = defineEntity({
    wheel: Wheel,
    body: new Physics3D.Body({ maxAngularVelocity: 7 }),
    round: new Physics3D.SphereCollider(),
});
