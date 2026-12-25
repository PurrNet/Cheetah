// What can't be done with a wheel, and what each line is told to do instead.
import {
    Events, MatchEvent, Physics3D, Quat, Simulated, Vec3, View, defineEntity, local, on, simulate, view, viewCall,
    type f32,
} from "@purrnet/cheetah";

declare function beep(...values: unknown[]): void;

export class Popped extends MatchEvent {
    wheel: Physics3D.WheelCollider | null = null; // expect: PTS0001
}

export class CarState extends Simulated {
    gas: f32 = 0;
    at: Physics3D.WheelPose = { position: Vec3.zero, rotation: Quat.identity };
    kept: Physics3D.WheelCollider | null = null; // expect: PTS0001 includes: Ask for it by its name where you use it, like drive(frontLeft: Physics3D.WheelCollider), or keep the car and use car.frontLeft.
    every: Physics3D.WheelCollider[] = []; // expect: PTS0001
    named = new Map<string, Physics3D.WheelCollider>(); // expect: PTS0001
    last: Physics3D.WheelHit | null = null; // expect: PTS0001 includes: Keep what you need of it, like slip: f32 = 0
    axles: Axle[] = [];

    @simulate
    ask(
        frontleft: Physics3D.WheelCollider, // expect: PTS0004 includes: Car has no wheel named frontleft. Car's wheels are frontLeft, rearLeft. Name the parameter as one of them.
        body: Physics3D.WheelCollider, // expect: PTS0004 includes: Car.body is a Physics3D.Body, not a wheel. Car's wheels are frontLeft, rearLeft.
        box: Physics3D.WheelCollider, // expect: PTS0004 includes: Car.box is a Physics3D.BoxCollider, not a wheel.
    ) {
        frontleft.steerAngle = body.rpm + box.rpm;
    }

    @simulate
    write(frontLeft: Physics3D.WheelCollider, body: Physics3D.Body) {
        frontLeft.rpm = 10; // expect: PTS0010 PTS0002
        frontLeft.isGrounded = true; // expect: PTS0010 PTS0002
        frontLeft.mesh = "WheelFR"; // expect: PTS0010 PTS0002
        frontLeft.trigger = true; // expect: PTS0010 PTS0002
        frontLeft.offset = Vec3.zero; // expect: PTS0010 PTS0002
        frontLeft.density = 2; // expect: PTS0010 PTS0002
        frontLeft.friction = 1; // expect: PTS0010 PTS0002
        frontLeft.bounce = 1; // expect: PTS0010 PTS0002
        frontLeft.steer = 20; // expect: PTS0010 PTS0002
        frontLeft.sidewaysFriction.grip = 2; // expect: PTS0010 PTS0002
        frontLeft.center.y = 1; // expect: PTS0010 PTS0002
        frontLeft.sidewaysFriction = { stiffness: 2 }; // expect: PTS0010 PTS0002
        frontLeft.getGroundHit(); // expect: PTS0010 PTS0002
        if (frontLeft.configureVehicleSubsteps(5, 12, 15)) return; // expect: PTS0010 PTS0002
        this.at = frontLeft.worldPose; // expect: PTS0010 PTS0002
        const grip = frontLeft.sidewaysFriction; // expect: PTS0002
        grip.stiffness = 2;
        const other = body;
        other.velocity = Vec3.zero; // expect: PTS0002 includes: car.body.velocity = ...
        this.slow(body);
    }

    slow(body: Physics3D.Body) {
        body.velocity = Vec3.zero; // expect: PTS0002 includes: Return the value from slow
    }

    @simulate
    show(frontLeft: Physics3D.WheelCollider) {
        View(() => beep(frontLeft)); // expect: PTS0001 includes: like frontLeft.rpm
        View(() => { frontLeft.steerAngle = 2; }); // expect: PTS0009
        View(() => { frontLeft.sidewaysFriction.stiffness++; }); // expect: PTS0009
        View(() => beep(frontLeft.groundHit())); // expect: PTS0007
        const hit = frontLeft.groundHit();
        View(() => beep(hit)); // expect: PTS0001 includes: like hit.point
    }

    @simulate
    static queued() {
        const car = Car.spawn({ body: { mass: 1200 } });
        car.frontLeft.motorTorque = 100; // expect: PTS0002 includes: Set it in Car.spawn({ frontLeft: { motorTorque: ... } }) instead.
        car.frontLeft.sidewaysFriction.stiffness = 2; // expect: PTS0002
        car.frontLeft.resetSprungMasses(); // expect: PTS0002 includes: Call it once Car is there, in @on(Events.Spawned)
        car.body.velocity = Vec3.zero; // expect: PTS0002
        // What a refused spawn gives is not said again of each line that uses it
        const other = Car.spawn({ frontLeft: { mesh: "WheelFR" } }); // expect: PTS0010 PTS0002
        other.frontLeft.motorTorque = other.frontLeft.rpm;
        Car.spawn({ frontLeft: { steer: 3, sidewaysFriction: { grip: 1 } } }); // expect: PTS0010 PTS0002
        Car.spawn({ body: { type: "static" } }); // expect: PTS0004
    }

    @viewCall
    puff(frontLeft: Physics3D.WheelCollider) { // expect: PTS0001
        beep(frontLeft);
    }

    @view
    own(_model: unknown, frontLeft: Physics3D.WheelCollider) { // expect: PTS0004 includes: @view static own(carState: CarState, frontLeft: Physics3D.WheelCollider)
        beep(frontLeft);
    }

    @view
    static turned(car: CarState, frontLeft: Physics3D.WheelCollider) {
        frontLeft.steerAngle = car.gas; // expect: PTS0009
        frontLeft.sidewaysFriction.stiffness = 1; // expect: PTS0009
        frontLeft.resetSprungMasses(); // expect: PTS0007
    }

    @on(Popped) @local
    static popped() {
        for (const car of Car.findAll()) car.frontLeft.brakeTorque = 1; // expect: PTS0009
    }
}

export type Axle = { left: Physics3D.WheelCollider; steers: boolean }; // expect: PTS0001

export const Car = defineEntity({
    car: CarState,
    body: new Physics3D.Body({ type: "dynamic", mass: 1500 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1.6, 0.4, 3.6) }),
    frontLeft: new Physics3D.WheelCollider({ center: new Vec3(0.8, -0.1, 1.3), radius: 0.4 }),
    rearLeft: new Physics3D.WheelCollider({ center: new Vec3(0.8, -0.1, -1.3), radius: 0.4 }),
});
