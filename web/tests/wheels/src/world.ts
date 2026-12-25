// A car on four wheels that stands, drives, steers and brakes, each for a while, and keeps what it found on the way for
// web/tests/wheels.mjs to compare: in a browser and natively, to the bit.
import {
    Events, Physics3D, Simulated, Vec3, View, command, defineEntity, on, simulate, view, type f32, type i32, type Sender,
} from "@purrnet/cheetah";

export const STAND = 60, DRIVE = 180, STEER = 260, BRAKE = 400;
export const seen = { frames: 0, rpm: 0, slip: -1, roof: -1, shown: 0, hitY: -1 };

export class CarState extends Simulated {
    ticks: i32 = 0;
    // Standing
    load: f32 = 0;
    sprung: f32 = 0;
    up: f32 = 0;
    ground: Simulated | null = null;
    // Driven, steered, stopped
    drove: Vec3 = Vec3.zero;
    speed: f32 = 0;
    rpm: f32 = 0;
    forwardSlip: f32 = 0;
    steered: Vec3 = Vec3.zero;
    stopped: Vec3 = Vec3.zero;
    left: f32 = 0;
    sideways: Vec3 = Vec3.zero;

    @simulate
    drive(
        frontLeft: Physics3D.WheelCollider, frontRight: Physics3D.WheelCollider,
        rearLeft: Physics3D.WheelCollider, rearRight: Physics3D.WheelCollider,
    ) {
        this.ticks += 1;
        const gas = this.ticks > STAND && this.ticks <= STEER ? 1 : 0;
        rearLeft.motorTorque = gas * 600;
        rearRight.motorTorque = gas * 600;
        const turn = this.ticks > DRIVE && this.ticks <= STEER ? 15 : 0;
        frontLeft.steerAngle = turn;
        frontRight.steerAngle = turn;
        const wheels: Physics3D.WheelCollider[] = [frontLeft, frontRight, rearLeft, rearRight];
        for (const wheel of wheels) wheel.brakeTorque = this.ticks > STEER ? 2000 : 0;
    }

    @simulate
    measure(
        body: Physics3D.Body, frontLeft: Physics3D.WheelCollider, frontRight: Physics3D.WheelCollider,
        rearLeft: Physics3D.WheelCollider, rearRight: Physics3D.WheelCollider,
    ) {
        const wheels: Physics3D.WheelCollider[] = [frontLeft, frontRight, rearLeft, rearRight];
        if (this.ticks === STAND) {
            for (const wheel of wheels) {
                const hit = wheel.groundHit();
                if (hit === null) continue;
                this.load += hit.force;
                this.up += hit.normal.y;
                this.ground = hit.entity;
                this.sprung += wheel.sprungMass;
            }
        }
        if (this.ticks === DRIVE) {
            this.drove = body.position;
            this.speed = body.velocity.z;
            this.rpm = rearLeft.rpm;
            const hit = rearLeft.groundHit();
            if (hit !== null) this.forwardSlip = hit.forwardSlip;
        }
        if (this.ticks === STEER) this.steered = body.position;
        if (this.ticks === BRAKE) {
            this.stopped = body.position;
            this.left = body.velocity.length();
            const hit = frontLeft.groundHit();
            if (hit !== null) this.sideways = hit.sidewaysDir;
        }
    }

    // What the page is given of the wheels, in a @view and by a View()
    @view
    static draw(car: CarState, rearLeft: Physics3D.WheelCollider, roof: Physics3D.BoxCollider) {
        seen.frames++;
        if (car.ticks > STAND) seen.rpm = Math.max(seen.rpm, rearLeft.rpm);
        seen.roof = roof.size.y;
    }

    @simulate
    tell(rearLeft: Physics3D.WheelCollider) {
        if (this.ticks !== BRAKE) return;
        const hit = rearLeft.groundHit();
        if (hit !== null) View(() => { seen.shown++; seen.slip = rearLeft.sidewaysFriction.stiffness; seen.hitY = hit.point.y; });
    }

    @command
    flatten(radius: f32, frontLeft?: Physics3D.WheelCollider, _sender?: Sender) {
        if (frontLeft) frontLeft.radius = radius;
    }
}

export class GroundState extends Simulated { }

export const Ground = defineEntity({
    state: GroundState,
    body: new Physics3D.Body({ type: "static" }),
    box: new Physics3D.BoxCollider({ size: new Vec3(200, 1, 200) }),
});

const WHEEL = {
    radius: 0.35, mass: 20, suspensionDistance: 0.3, suspensionSpring: { spring: 35000, damper: 4500, targetPosition: 0.5 },
} as const;

export const Car = defineEntity({
    state: CarState,
    body: new Physics3D.Body({ mass: 1500 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1.8, 0.5, 4) }),
    roof: new Physics3D.BoxCollider({ size: new Vec3(1.6, 0.4, 2), offset: new Vec3(0, 0.45, 0) }),
    frontLeft: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(0.8, -0.1, 1.3), mesh: "WheelFL" }),
    frontRight: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(-0.8, -0.1, 1.3), mesh: "WheelFR" }),
    rearLeft: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(0.8, -0.1, -1.3), mesh: "WheelRL", sidewaysFriction: { stiffness: 1.5 } }),
    rearRight: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(-0.8, -0.1, -1.3), mesh: "WheelRR", layer: 4, mask: 3 }),
});

/** Held in the air: its wheel is on nothing. */
export class HeldState extends Simulated {
    hit = true;

    @simulate
    look(wheel: Physics3D.WheelCollider) {
        this.hit = wheel.groundHit() !== null || wheel.isGrounded;
    }
}

export const Held = defineEntity({
    state: HeldState,
    body: new Physics3D.Body({ type: "kinematic" }),
    box: new Physics3D.BoxCollider(),
    wheel: new Physics3D.WheelCollider({ radius: 0.3 }),
});

export class WalkerState extends Simulated {
    @simulate
    stand(controller: Physics3D.CharacterController) {
        controller.simpleMove(Vec3.zero);
    }
}

export const Walker = defineEntity({
    state: WalkerState,
    controller: new Physics3D.CharacterController({ radius: 0.4, height: 1.8 }),
});

export class Setup extends Simulated {
    @on(Events.Started)
    static start() {
        Ground.spawn({ position: new Vec3(0, -0.5, 0) });
        Car.spawn({ position: new Vec3(0, 1, 0) });
        Held.spawn({ position: new Vec3(20, 10, 0) });
        Walker.spawn({ position: new Vec3(-20, 1, 0) });
    }
}
