// Each member of a wheel, set and read; and wheels in variables, lists, helpers and other entities' code.
import { Physics3D, Quat, Simulated, Vec3, command, on, simulate, Events, type f32, type i32, type Sender } from "@purrnet/cheetah";
import { Car, CarState } from "./car.js";

export class Tuning extends Simulated {
    grip: Physics3D.WheelFrictionCurve = { extremumSlip: 0.2, extremumValue: 1, asymptoteSlip: 0.5, asymptoteValue: 0.75, stiffness: 1 };
    spring: Physics3D.WheelSpring = { spring: 30000, damper: 4000, targetPosition: 0.5 };
    read: f32 = 0;
    layers: i32 = 0;
    standing = false;
    at: Vec3 = Vec3.zero;
    turned: Quat = Quat.identity;
    on: Simulated | null = null;
    cars: CarState[] = [];

    @on(Events.Started)
    static park() {
        Car.spawn({ position: new Vec3(0, 2, 0), frontLeft: { radius: 0.35, sidewaysFriction: { stiffness: 3 }, enabled: false } });
    }

    // Every member, set
    @simulate
    tune(car: CarState, rearRight: Physics3D.WheelCollider, frontRight: Physics3D.WheelCollider) {
        rearRight.center = new Vec3(0.8, 0, -1.3);
        rearRight.rotation = Quat.identity;
        rearRight.radius = car.gas;
        rearRight.mass = 25;
        rearRight.wheelDampingRate += 0.5;
        rearRight.suspensionDistance = 0.2;
        rearRight.suspensionSpring = { ...this.spring };
        rearRight.suspensionSpring.damper = 5000;
        rearRight.suspensionSpring.targetPosition -= 0.1;
        rearRight.forceAppPointDistance = 0.2;
        rearRight.forwardFriction = { ...this.grip };
        rearRight.sidewaysFriction = { extremumSlip: 0.2, extremumValue: 1, asymptoteSlip: 0.5, asymptoteValue: 0.75, stiffness: 2 };
        rearRight.sidewaysFriction.stiffness *= 0.5;
        rearRight.suspensionExpansionLimited = false;
        rearRight.brakeTorque = 3000;
        rearRight.steerAngle -= 10;
        rearRight.enabled = !rearRight.enabled;
        rearRight.layer = 3;
        rearRight.mask |= 8;
        rearRight.sprungMass = 400;
        rearRight.rotationSpeed = 720;
        rearRight.configureVehicleSubsteps(5, 12, 15);
        frontRight.resetSprungMasses();
    }

    // ...and read, with a curve changed as in Unity: read, changed and set again
    @simulate
    gauge(rearRight: Physics3D.WheelCollider) {
        this.read = rearRight.rpm + rearRight.rotationSpeed + rearRight.sprungMass + rearRight.motorTorque + rearRight.center.y + rearRight.radius
            + rearRight.suspensionSpring.damper + rearRight.forwardFriction.stiffness;
        this.layers = rearRight.layer & rearRight.mask;
        this.standing = rearRight.isGrounded && !rearRight.suspensionExpansionLimited;
        this.spring = { ...rearRight.suspensionSpring };
        this.grip = { ...rearRight.sidewaysFriction };
        const grip: Physics3D.WheelFrictionCurve = { ...rearRight.sidewaysFriction };
        grip.stiffness = 2;
        rearRight.sidewaysFriction = { ...grip };
        const pose = rearRight.worldPose();
        this.at = pose.position;
        this.turned = pose.rotation;
        const hit = rearRight.groundHit();
        this.on = hit ? hit.entity : null;
        if (!hit) return;
        this.on = hit.part;
        this.at = hit.point.add(hit.normal).add(hit.forwardDir).add(hit.sidewaysDir);
        this.read = hit.force + hit.forwardSlip;
    }

    // Any car's: through a loop, a list and helpers
    @simulate
    static brakeAll() {
        for (const car of Car.findAll()) {
            const wheels: Physics3D.WheelCollider[] = [car.frontLeft, car.frontRight, car.rearLeft, car.rearRight];
            for (const wheel of wheels) wheel.brakeTorque = Tuning.isUp(wheel) ? 100 : 0;
            car.rearLeft.sidewaysFriction.stiffness = 1;
            const best = Tuning.fastest(wheels);
            if (best !== null && best !== car.frontLeft) best.motorTorque = 0;
            const at = car.frontLeft.worldPose().position;
            if (at.y < 0 || car.frontLeft.groundHit() === null) car.frontLeft.enabled = false;
        }
    }

    // What's set through an object in a list is the object's: no variable changes
    @simulate
    idle() {
        for (const car of this.cars) car.gas = 0;
    }

    static isUp(wheel: Physics3D.WheelCollider): boolean {
        return wheel.worldPose().position.y > 1 || wheel.groundHit() === null;
    }

    static fastest(wheels: Physics3D.WheelCollider[]): Physics3D.WheelCollider | null {
        let best: Physics3D.WheelCollider | null = null;
        let rpm: f32 = 0;
        for (const wheel of wheels) {
            if (wheel.rpm <= rpm) continue;
            best = wheel;
            rpm = wheel.rpm;
        }
        return best;
    }

    @command
    pop(rearLeft: Physics3D.WheelCollider, _sender: Sender) {
        this.flatten(rearLeft);
    }

    flatten(wheel: Physics3D.WheelCollider) {
        wheel.radius = 0.2;
    }

    @on(Events.PlayerJoined)
    static greet(car: CarState, frontLeft: Physics3D.WheelCollider) {
        car.slip = frontLeft.rpm;
        frontLeft.motorTorque = 10;
    }
}
