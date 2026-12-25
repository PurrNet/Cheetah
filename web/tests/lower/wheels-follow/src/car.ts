// A car whose body's layer and mask code sets: its wheels follow, but for what a wheel has of its own, from the definition,
// a spawn, or a line of code.
import { defineEntity, Physics3D, simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class Drives extends Simulated {
    ticks = 0;

    @simulate
    leave(body: Physics3D.Body, rear: Physics3D.WheelCollider) {
        this.ticks += 1;
        if (this.ticks === 60) body.mask = 2;
        if (this.ticks === 90) {
            rear.mask = 1;
            rear.layer |= 4;
        }
        if (this.ticks === 1) Car.spawn({ position: Vec3.zero, front: { layer: 2 } });
    }
}

export const Car = defineEntity({
    drives: Drives,
    body: new Physics3D.Body({ mass: 1000 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1.6, 0.4, 3.6) }),
    front: new Physics3D.WheelCollider({ center: new Vec3(0, 0, 1) }),
    rear: new Physics3D.WheelCollider({ center: new Vec3(0, 0, -1) }),
    spare: new Physics3D.WheelCollider({ center: new Vec3(0, 0, 0), layer: 8, mask: 1 }),
});
