// Wheels where they could hold nothing up, and methods that ask for wheels nobody has.
import { Physics3D, Simulated, Vec3, defineEntity, simulate } from "@purrnet/cheetah";

export class Cart extends Simulated {
    @simulate
    roll(front: Physics3D.WheelCollider) {
        front.motorTorque = 1;
    }
}

export const Bodiless = defineEntity({
    cart: Cart,
    front: new Physics3D.WheelCollider({ radius: 0.4 }), // expect: PTS0004 includes: Add body: new Physics3D.Body({ mass: 1500 }) to Bodiless.
});

export const Walker = defineEntity({
    controller: new Physics3D.CharacterController(),
    front: new Physics3D.WheelCollider({ radius: 0.4 }), // expect: PTS0004 includes: Walker.controller is a CharacterController, which moves by itself.
});

const FIXED = "static";
export const Parked = defineEntity({
    body: new Physics3D.Body({ type: FIXED }), // expect: PTS0004 includes: A static body never moves, so Parked's wheels (front, räder) would do nothing.
    front: new Physics3D.WheelCollider({ radius: 0.4, trigger: true, size: new Vec3(1, 1, 1), offset: Vec3.zero }), // expect: PTS0010
    räder: new Physics3D.WheelCollider({ radius: 0.4, sidewaysFriction: { grip: 1 } }), // expect: PTS0006 PTS0010
});

export class Sled extends Simulated {
    @simulate
    slide(front: Physics3D.WheelCollider) { // expect: PTS0004 includes: Bobsled has no wheels. Add front: new Physics3D.WheelCollider(
        front.motorTorque = 1;
    }
}

export const Bobsled = defineEntity({
    sled: Sled,
    body: new Physics3D.Body(),
    box: new Physics3D.BoxCollider(),
});

export class Loose extends Simulated {
    @simulate
    roll(front: Physics3D.WheelCollider) { // expect: PTS0004 includes: no defineEntity has Loose. Put it in one with its wheels
        front.motorTorque = 1;
    }
}
