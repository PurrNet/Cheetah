// A car on Physics3D.WheelCollider: its wheels asked for by name, set, read, and reached from
// anywhere a reference goes.
import { Input, Physics3D, Quat, Simulated, Vec3, defineEntity, simulate, type f32 } from "@purrnet/cheetah";
import { Tuning } from "./garage.js";

export class Pedals extends Input {
    gas: f32 = 0;
    turn: f32 = 0;
    brake = false;
}

export class CarState extends Simulated {
    gas: f32 = 0;
    turn: f32 = 0;
    slip: f32 = 0;

    // The approved lines
    @simulate
    drive(frontLeft: Physics3D.WheelCollider, rearLeft: Physics3D.WheelCollider) {
        frontLeft.steerAngle = this.turn * 30;
        rearLeft.motorTorque = this.gas * 1500;
        const hit = rearLeft.groundHit();
        if (hit !== null) this.slip = hit.sidewaysSlip;
    }

    @simulate
    pedals(input: Pedals) {
        this.gas = input.gas;
        this.turn = input.turn;
    }
}

const WHEEL = { radius: 0.4, suspensionDistance: 0.25, suspensionSpring: { spring: 40000 } } as const;

export const Car = defineEntity({
    car: CarState,
    tuning: Tuning,
    body: new Physics3D.Body({ type: "dynamic", mass: 1500, layer: 4, mask: 9 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1.6, 0.4, 3.6) }),
    frontLeft: new Physics3D.WheelCollider({ center: new Vec3(-0.8, -0.1, 1.3), radius: 0.4, mesh: "WheelFL" }),
    frontRight: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(0.8, -0.1, 1.3), mesh: "WheelFR" }),
    rearLeft: new Physics3D.WheelCollider({
        ...WHEEL, center: new Vec3(-0.8, -0.1, -1.3), mesh: "WheelRL", mask: 1,
        sidewaysFriction: { stiffness: 1.5 }, forwardFriction: { extremumSlip: 0.3, stiffness: 2 },
    }),
    rearRight: new Physics3D.WheelCollider({
        ...WHEEL, center: new Vec3(0.8, -0.1, -1.3), mesh: "WheelRR", rotation: Quat.identity, sprungMass: 300, rotationSpeed: 360,
        steerAngle: -400, mass: 0, wheelDampingRate: 0, forceAppPointDistance: 0.1, suspensionExpansionLimited: true, enabled: true,
        layer: 2, motorTorque: 1, brakeTorque: 2,
    }),
});
