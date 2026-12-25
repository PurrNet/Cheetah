// A method's own components as values, handed to helpers and to super; and an entity's second collider of a kind, which
// is an entity of its own (Box3D.Part), asked for by the name defineEntity gives it.
import { Events, Physics3D, Simulated, Vec3, View, command, defineEntity, on, simulate, view, type f32, type Sender } from "@purrnet/cheetah";

declare function show(...values: unknown[]): void;

export class Cargo extends Simulated {
    weight: f32 = 0;
    next: Cargo | null = null;

    load(by: f32) {
        this.weight += by;
    }
}

export abstract class Truck extends Simulated {
    speed: f32 = 0;
    cargo: Cargo | null = null;
    all: Cargo[] = [];

    // A class of this entity's is a reference like any: kept, compared, called and handed on
    @simulate
    pack(cargo: Cargo) {
        this.cargo = cargo;
        if (this.all.length === 0) this.all.push(cargo);
        if (cargo.next === cargo) cargo.next = null;
        const same = cargo;
        same.weight = 1;
        cargo.load(2);
        this.empty(cargo);
    }

    empty(cargo: Cargo) {
        cargo.weight = 0;
    }

    // What super.drive() changes, the override's own parameters are changed by
    @simulate
    drive(body: Physics3D.Body, cargo: Cargo, box: Physics3D.BoxCollider, roof: Physics3D.BoxCollider, frontLeft: Physics3D.WheelCollider) {
        body.velocity = new Vec3(this.fast(body), 0, 0);
        cargo.weight += box.friction;
        roof.friction = 0.2;
        frontLeft.motorTorque = 100;
    }

    fast(body: Physics3D.Body): f32 {
        return body.velocity.length() + 1;
    }
}

export abstract class Racer extends Truck {
    @simulate
    override drive(body: Physics3D.Body, cargo: Cargo, box: Physics3D.BoxCollider, roof: Physics3D.BoxCollider, frontLeft: Physics3D.WheelCollider) {
        super.drive(body, cargo, box, roof, frontLeft);
        frontLeft.motorTorque *= 2;
    }
}

export class Champion extends Racer {
    @simulate
    override drive(body: Physics3D.Body, cargo: Cargo, box: Physics3D.BoxCollider, roof: Physics3D.BoxCollider, frontLeft: Physics3D.WheelCollider) {
        super.drive(body, cargo, box, roof, frontLeft);
    }

    @on(Events.Started)
    static begin() {
        Lorry.spawn({ position: Vec3.zero, roof: { friction: 0.9, size: new Vec3(1, 2, 1) }, frontLeft: { motorTorque: 5 } });
    }
}

export const Lorry = defineEntity({
    truck: Champion,
    cargo: Cargo,
    body: new Physics3D.Body({ mass: 3000 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(2, 1, 5) }),
    roof: new Physics3D.BoxCollider({ size: new Vec3(2, 1, 2), offset: new Vec3(0, 1, 1), friction: 0.5 }),
    hitch: new Physics3D.SphereCollider({ radius: 0.2 }),
    // No code names it, so the match doesn't keep which it is
    bumper: new Physics3D.BoxCollider({ size: new Vec3(2, 0.2, 0.2), offset: new Vec3(0, 0, 2.6) }),
    frontLeft: new Physics3D.WheelCollider({ center: new Vec3(1, 0, 2), radius: 0.5 }),
});

export class Yard extends Simulated {
    slip: f32 = 0;

    // Another entity's parts, and what a View() copies of them and of a method's own
    @simulate
    static inspect() {
        for (const lorry of Lorry.findAll()) {
            lorry.roof.friction = lorry.box.friction * 2;
            const wheels: Physics3D.WheelCollider[] = [lorry.frontLeft];
            View(() => show(lorry.roof.friction, lorry.body.velocity.x, lorry.frontLeft.rpm, wheels[0]!.isGrounded, lorry.position.y));
        }
    }

    @simulate
    static report(truck: Truck, body: Physics3D.Body, frontLeft: Physics3D.WheelCollider) {
        const hit = frontLeft.groundHit();
        View(() => show(frontLeft.sidewaysFriction.stiffness, body.velocity.length(), body.velocity.y, truck.speed));
        if (hit !== null) View(() => show(hit.point, hit.sidewaysSlip, hit.entity));
    }

    @command
    static polish(roof: Physics3D.BoxCollider, _sender: Sender) {
        roof.friction = 0;
    }

    @on(Events.Spawned)
    static made(frontLeft: Physics3D.WheelCollider, roof: Physics3D.BoxCollider) {
        frontLeft.configureVehicleSubsteps(5, 8, 4);
        roof.bounce = 0.5;
    }

    @view
    static draw(truck: Truck, roof: Physics3D.BoxCollider, frontLeft: Physics3D.WheelCollider) {
        show(truck.speed, roof.size.x, frontLeft.worldPose().position);
    }
}
