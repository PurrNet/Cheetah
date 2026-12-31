// C08_physics_3d (Box3D) simulated TypeScript conformance world:
// dynamic/static/kinematic bodies, compound shapes (Box3D.Part), sensor & solid Touched/Parted events + inside(),
// raycast/raycastAll/overlap queries + ignore, distance & revolute joints, and collision layers + filtered raycasts.
import {
    after, before, defineEntity, Events, local, on, view, Physics3D, simulate, Simulated, Stages, Vec3,
    type f32, type i32,
} from "@purrnet/cheetah";

export class CrateState extends Simulated {
    ticks: i32 = 0;
    solidTouched: i32 = 0;
    ignoreSelfRayHit = false;
    ignoreSelfRayY: f32 = -999;

    /** Localized instance @simulate method exercising sibling Body access and `ignore: this`. */
    @simulate @after(Stages.Physics) monitor(body: Physics3D.Body) {
        this.ticks += 1;
        const pos = body.position;
        const hit = Physics3D.raycast(new Vec3(pos.x, 5, pos.z), new Vec3(pos.x, -2, pos.z), { ignore: this });
        if (hit !== null) {
            this.ignoreSelfRayHit = true;
            this.ignoreSelfRayY = hit.point.y;
        }
    }

    /** Localized instance @on(Physics3D.Touched) handler for solid contact on the crate. */
    @on(Physics3D.Touched) touched(e: Physics3D.Touched) {
        if (!e.trigger) this.solidTouched += 1;
    }
}

export const seen = { bodies: 0, crate: -1, shown: 0 };

export class MoverState extends Simulated {
    @view static bodies(rb: Physics3D.Body) { if (rb.position) seen.bodies++; }
    @view static crate(crate: CrateState, rb: Physics3D.Body) { if (crate.ticks > 0) seen.crate = rb.position.y; }
    @on(Events.Shown) @local static shown(crate: CrateState, rb: Physics3D.Body) {
        if (crate && rb.position) seen.shown++;
    }
    ticks: i32 = 0;

    /** Localized instance @simulate method driving kinematic velocity along +X. */
    @simulate @before(Stages.Physics) drive(body: Physics3D.Body) {
        this.ticks += 1;
        body.velocity = new Vec3(2, 0, 0);
    }
}

export class DumbbellState extends Simulated {
    ticks: i32 = 0;
}

export class SensorState extends Simulated {
    sensorTouched: i32 = 0;
    sensorParted: i32 = 0;
    maxInside: i32 = 0;
}

export class ProbeState extends Simulated {
    solidTouched: i32 = 0;
    solidParted: i32 = 0;
    sensorTouched: i32 = 0;
    sensorParted: i32 = 0;
}

export class PendulumBobState extends Simulated {
    minY: f32 = 100;
    maxDistError: f32 = 0;
}

export class DoorState extends Simulated {
    maxDistFromPost: f32 = 0;
}

export class GhostState extends Simulated {
    tag: i32 = 2;
}

export class LanderState extends Simulated {
    tag: i32 = 4;
}

// --------------------------------------------------------------------------- Entity definitions

/** Static floor covering X,Z in [-30, 30], top surface at y = 0; collides with layers 1 and 4 (mask = 5), NOT layer 2. */
export const Floor = defineEntity({
    body: new Physics3D.Body({ type: "static", layer: 1, mask: 5 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(60, 1, 60) }),
});

/** Dynamic 1x1x1 crate dropped onto the floor at (0, 3, 0). */
export const Crate = defineEntity({
    state: CrateState,
    body: new Physics3D.Body({ type: "dynamic", layer: 1, mask: 1 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
});

/** Kinematic mover advancing along +X at constant velocity (2, 0, 0). */
export const Mover = defineEntity({
    state: MoverState,
    body: new Physics3D.Body({ type: "kinematic", layer: 1, mask: 1 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
});

/** Dynamic compound body: lower 1x1x1 box + upper 0.6x0.6x0.6 box at offset (0, 1.2, 0) spawned as Box3D.Part. */
export const Dumbbell = defineEntity({
    state: DumbbellState,
    body: new Physics3D.Body({ type: "dynamic", layer: 1, mask: 1 }),
    lower: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
    upper: new Physics3D.BoxCollider({ size: new Vec3(0.6, 0.6, 0.6), offset: new Vec3(0, 1.2, 0) }),
});

/** Static spherical sensor zone at (-6, 3.0, 0) with radius 1.5 (y in [1.5, 4.5]). */
export const SensorZone = defineEntity({
    state: SensorState,
    body: new Physics3D.Body({ type: "static", layer: 1, mask: 1 }),
    sphere: new Physics3D.SphereCollider({ radius: 1.5, trigger: true }),
});

/** Dynamic bouncing sphere dropped from (-6, 5.5, 0) through SensorZone and onto Floor. */
export const Probe = defineEntity({
    state: ProbeState,
    body: new Physics3D.Body({ type: "dynamic", layer: 1, mask: 1 }),
    sphere: new Physics3D.SphereCollider({ radius: 0.35, bounce: 0.45 }),
});

/** Static anchor for the distance-joint pendulum at (8, 6, 0). */
export const Anchor = defineEntity({
    body: new Physics3D.Body({ type: "static", layer: 1, mask: 1 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(0.4, 0.4, 0.4) }),
});

/** Dynamic pendulum bob started at (10, 6, 0) at distance 2 from Anchor. */
export const PendulumBob = defineEntity({
    state: PendulumBobState,
    body: new Physics3D.Body({ type: "dynamic", layer: 1, mask: 1, linearDamping: 0.4 }),
    sphere: new Physics3D.SphereCollider({ radius: 0.4 }),
});

/** Static hinge post for the revolute-joint door at (14, 5, 0). */
export const HingePost = defineEntity({
    body: new Physics3D.Body({ type: "static", layer: 1, mask: 1 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(0.3, 1.5, 0.3) }),
});

/** Dynamic door attached to HingePost by a limited revolute joint. */
export const Door = defineEntity({
    state: DoorState,
    body: new Physics3D.Body({ type: "dynamic", layer: 1, mask: 1 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1.2, 1.0, 0.2) }),
});

/** Dynamic ghost on layer 2 (mask 2): passes straight through the floor (layer 1, mask 5). */
export const Ghost = defineEntity({
    state: GhostState,
    body: new Physics3D.Body({ type: "dynamic", layer: 2, mask: 2 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
});

/** Dynamic lander on layer 4 (mask 1): lands on floor (mask includes 4) and tests filtered raycasts. */
export const Lander = defineEntity({
    state: LanderState,
    body: new Physics3D.Body({ type: "dynamic", layer: 4, mask: 1 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
});

/** Two panels, of which its own code turns the left one off at tick 60, and back on once the marble is through it. */
export class TrapdoorState extends Simulated {
    ticks: i32 = 0;

    @simulate @before(Stages.Physics) work(left: Physics3D.BoxCollider) {
        this.ticks += 1;
        left.enabled = this.ticks < 60 || this.ticks >= 100;
    }
}

/** A ledge whose own code makes it narrow at tick 60, and lowers the step beside it a metre by its offset. */
export class LedgeState extends Simulated {
    ticks: i32 = 0;

    @simulate @before(Stages.Physics) work(top: Physics3D.BoxCollider, step: Physics3D.BoxCollider) {
        this.ticks += 1;
        if (this.ticks !== 60) return;
        top.size = new Vec3(1, top.size.y, 1);
        step.offset = step.offset.sub(Vec3.up);
    }
}

/** Two panels whose body, which says nothing of layers, is put on layer 2 at tick 60. */
export class ShelfState extends Simulated {
    ticks: i32 = 0;

    @simulate @before(Stages.Physics) work(body: Physics3D.Body) {
        this.ticks += 1;
        if (this.ticks === 60) body.layer = 2;
    }
}

/** A car that stands on the floor until its body's mask lets it through at tick 60: its wheels go with it, but one that has its own. */
export class SinkerState extends Simulated {
    ticks: i32 = 0;
    stood = false;
    lost = false;
    held = false;

    @simulate work(body: Physics3D.Body, front: Physics3D.WheelCollider, spare: Physics3D.WheelCollider) {
        this.ticks += 1;
        if (this.ticks === 60) {
            this.stood = front.isGrounded && spare.isGrounded;
            body.mask = 2;
        }
        if (this.ticks === 62) {
            this.lost = !front.isGrounded;
            this.held = spare.isGrounded;
        }
    }
}

export const Sinker = defineEntity({
    state: SinkerState,
    body: new Physics3D.Body({ mass: 1000, mask: 1 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1.6, 0.2, 3.6) }),
    front: new Physics3D.WheelCollider({ center: new Vec3(0, 0, 1.4), radius: 0.4 }),
    left: new Physics3D.WheelCollider({ center: new Vec3(0.8, 0, -1.4), radius: 0.4 }),
    right: new Physics3D.WheelCollider({ center: new Vec3(-0.8, 0, -1.4), radius: 0.4 }),
    spare: new Physics3D.WheelCollider({ center: new Vec3(0, 0, 0), radius: 0.4, mask: 1 }),
});

export class MarbleState extends Simulated {
    lane: i32 = 0;
}

export const Trapdoor = defineEntity({
    state: TrapdoorState,
    body: new Physics3D.Body({ type: "static" }),
    left: new Physics3D.BoxCollider({ size: new Vec3(2, 0.5, 2) }),
    right: new Physics3D.BoxCollider({ size: new Vec3(2, 0.5, 2), offset: new Vec3(5, 0, 0) }),
});

export const Ledge = defineEntity({
    state: LedgeState,
    body: new Physics3D.Body({ type: "static" }),
    top: new Physics3D.BoxCollider({ size: new Vec3(4, 0.5, 2) }),
    step: new Physics3D.BoxCollider({ size: new Vec3(2, 0.5, 2), offset: new Vec3(5, 0, 0) }),
});

export const Shelf = defineEntity({
    state: ShelfState,
    body: new Physics3D.Body({ type: "static" }),
    left: new Physics3D.BoxCollider({ size: new Vec3(2, 0.5, 2) }),
    right: new Physics3D.BoxCollider({ size: new Vec3(2, 0.5, 2), offset: new Vec3(5, 0, 0) }),
});

export const Marble = defineEntity({
    state: MarbleState,
    body: new Physics3D.Body({ type: "dynamic", mask: 1 }),
    ball: new Physics3D.SphereCollider({ radius: 0.5 }),
});

/** A body with no word of its settings, which a force set every tick holds up. */
export class FloaterState extends Simulated {
    @simulate @before(Stages.Physics) lift(body: Physics3D.Body) {
        body.force = Physics3D.gravity.scale(-body.mass);
        body.lockRotationX = true;
    }
}

export const Floater = defineEntity({
    state: FloaterState,
    body: new Physics3D.Body({ type: "dynamic", mass: 2 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
});

/** A top that starts faster than it may spin: seven radians a second, or as fast as the world has it. */
export class TopState extends Simulated {
    ticks: i32 = 0;
    spin: f32 = 0;

    @simulate @after(Stages.Physics) look(body: Physics3D.Body) {
        this.ticks += 1;
        this.spin = body.angularVelocity.y;
        if (this.ticks === 60 && body.maxAngularVelocity > 0) body.maxAngularVelocity = 3;
    }
}

export const Top = defineEntity({
    state: TopState,
    body: new Physics3D.Body({ type: "dynamic", gravityScale: 0, angularVelocity: new Vec3(0, 40, 0), maxAngularVelocity: 7 }),
    ball: new Physics3D.SphereCollider({ radius: 0.5 }),
});

// --------------------------------------------------------------------------- External static ECS systems & handlers

export class PhysicsWorld extends Simulated {
    static ticks: i32 = 0;

    // Raycast & overlap query results (updated every tick after physics)
    static crateRayHit = false;
    static crateRayY: f32 = -999;
    static crateRayNormalY: f32 = 0;
    static crateRayFraction: f32 = 0;
    static crateRayIgnoreY: f32 = -999;

    static dumbbellRayHit = false;
    static dumbbellRayY: f32 = -999;
    static dumbbellRayNormalY: f32 = 0;
    static dumbbellRayPartDiffers = false;

    static raycastAllCount: i32 = 0;
    static overlapCount: i32 = 0;

    static filteredRayMissLayer2 = false;
    static filteredRayHitLayer4 = false;
    static filteredRayLayer4Y: f32 = -999;
    static filteredRayLayer4NormalY: f32 = 0;

    // Aggregated touch/part/inside counters updated by static ECS handlers/systems
    static solidTouched: i32 = 0;
    static solidParted: i32 = 0;
    static sensorTouched: i32 = 0;
    static sensorParted: i32 = 0;
    static sensorMaxInside: i32 = 0;

    /** External static @on(Physics3D.Touched) ECS handler matching ProbeState entities. */
    @on(Physics3D.Touched) static onProbeTouched(e: Physics3D.Touched, state: ProbeState) {
        if (e.trigger) {
            state.sensorTouched += 1;
            PhysicsWorld.sensorTouched += 1;
        } else {
            state.solidTouched += 1;
            PhysicsWorld.solidTouched += 1;
        }
    }

    /** External static @on(Physics3D.Parted) ECS handler matching ProbeState entities. */
    @on(Physics3D.Parted) static onProbeParted(e: Physics3D.Parted, state: ProbeState) {
        if (e.trigger) {
            state.sensorParted += 1;
            PhysicsWorld.sensorParted += 1;
        } else {
            state.solidParted += 1;
            PhysicsWorld.solidParted += 1;
        }
    }

    /** External static @on(Physics3D.Touched) ECS handler matching SensorState entities. */
    @on(Physics3D.Touched) static onSensorTouched(e: Physics3D.Touched, state: SensorState) {
        if (e.trigger) state.sensorTouched += 1;
    }

    /** External static @on(Physics3D.Parted) ECS handler matching SensorState entities. */
    @on(Physics3D.Parted) static onSensorParted(e: Physics3D.Parted, state: SensorState) {
        if (e.trigger) state.sensorParted += 1;
    }

    /** External static @simulate ECS system polling Physics3D.inside(sensor) after physics. */
    @simulate @after(Stages.Physics) static checkSensors(state: SensorState, body: Physics3D.Body) {
        const insideList = Physics3D.inside(body);
        if (insideList.length > state.maxInside) state.maxInside = insideList.length;
        if (insideList.length > PhysicsWorld.sensorMaxInside) PhysicsWorld.sensorMaxInside = insideList.length;
    }

    /** External static @simulate ECS system tracking pendulum swing and distance-joint constraint error. */
    @simulate @after(Stages.Physics) static trackPendulum(state: PendulumBobState, body: Physics3D.Body) {
        if (body.position.y < state.minY) state.minY = body.position.y;
        const dist = body.position.distance(new Vec3(8, 6, 0));
        const err = Math.abs(dist - 2.0);
        if (err > state.maxDistError) state.maxDistError = err;
    }

    /** External static @simulate ECS system tracking revolute-joint door proximity to its hinge post. */
    @simulate @after(Stages.Physics) static trackDoor(state: DoorState, body: Physics3D.Body) {
        const dist = body.position.distance(new Vec3(14, 5, 0));
        if (dist > state.maxDistFromPost) state.maxDistFromPost = dist;
    }

    /** External static @simulate ECS system tracking dumbbell ticks. */
    @simulate @after(Stages.Physics) static trackDumbbell(state: DumbbellState) {
        state.ticks += 1;
    }

    /** External static @simulate @after(Stages.Physics) system running raycast, raycastAll, overlap & layer-filtered rays. */
    @simulate @after(Stages.Physics) static runQueries() {
        PhysicsWorld.ticks += 1;

        // 1. Raycast straight down onto Crate (0, 0.5, 0 -> top surface at y = 1.0)
        const crateHit = Physics3D.raycast(new Vec3(0, 5, 0), new Vec3(0, -2, 0));
        if (crateHit !== null) {
            PhysicsWorld.crateRayHit = true;
            PhysicsWorld.crateRayY = crateHit.point.y;
            PhysicsWorld.crateRayNormalY = crateHit.normal.y;
            PhysicsWorld.crateRayFraction = crateHit.fraction;
        } else {
            PhysicsWorld.crateRayHit = false;
        }

        // 2. Raycast with `ignore: crate` -> skips Crate, hits Floor at y = 0.0
        for (const crate of Crate.findAll()) {
            const ignoredHit = Physics3D.raycast(new Vec3(0, 5, 0), new Vec3(0, -2, 0), { ignore: crate });
            if (ignoredHit !== null) {
                PhysicsWorld.crateRayIgnoreY = ignoredHit.point.y;
            }
        }

        // 3. Raycast straight down onto Dumbbell (-3, 0.5, 0) -> hits upper Part box at y ~ 2.0
        const dumbHit = Physics3D.raycast(new Vec3(-3, 5, 0), new Vec3(-3, -1, 0));
        if (dumbHit !== null) {
            PhysicsWorld.dumbbellRayHit = true;
            PhysicsWorld.dumbbellRayY = dumbHit.point.y;
            PhysicsWorld.dumbbellRayNormalY = dumbHit.normal.y;
            PhysicsWorld.dumbbellRayPartDiffers = dumbHit.part !== null && dumbHit.part !== dumbHit.entity;
        } else {
            PhysicsWorld.dumbbellRayHit = false;
        }

        // 4. raycastAll through Crate + Floor at (0, 5, 0) -> (0, -2, 0)
        const allHits = Physics3D.raycastAll(new Vec3(0, 5, 0), new Vec3(0, -2, 0));
        PhysicsWorld.raycastAllCount = allHits.length;

        // 5. overlap sphere around Crate + Floor at (0, 0.5, 0)
        const overlapped = Physics3D.overlap(new Physics3D.SphereCollider({ radius: 2 }), new Vec3(0, 0.5, 0));
        PhysicsWorld.overlapCount = overlapped.length;

        // 6. Layer-filtered raycasts down onto Lander at (4, 0.5, 4) (layer 4, mask 1)
        const miss2 = Physics3D.raycast(new Vec3(4, 5, 4), new Vec3(4, 0.1, 4), { mask: 2 });
        PhysicsWorld.filteredRayMissLayer2 = miss2 === null;

        const hit4 = Physics3D.raycast(new Vec3(4, 5, 4), new Vec3(4, 0.1, 4), { mask: 4 });
        if (hit4 !== null) {
            PhysicsWorld.filteredRayHitLayer4 = true;
            PhysicsWorld.filteredRayLayer4Y = hit4.point.y;
            PhysicsWorld.filteredRayLayer4NormalY = hit4.normal.y;
        } else {
            PhysicsWorld.filteredRayHitLayer4 = false;
        }
    }

    @on(Events.Started) static start() {
        Floor.spawn({ position: new Vec3(0, -0.5, 0) });

        Crate.spawn({ position: new Vec3(0, 3, 0) });
        Mover.spawn({ position: new Vec3(0, 1.5, -5), body: { velocity: new Vec3(2, 0, 0) } });

        Dumbbell.spawn({ position: new Vec3(-3, 2, 0) });

        SensorZone.spawn({ position: new Vec3(-6, 3, 0) });
        Probe.spawn({ position: new Vec3(-6, 5.5, 0) });

        const anchor = Anchor.spawn({ position: new Vec3(8, 6, 0) });
        const bob = PendulumBob.spawn({ position: new Vec3(10, 6, 0) });
        Physics3D.distanceJoint(anchor, bob, { length: 2 });

        const post = HingePost.spawn({ position: new Vec3(14, 5, 0) });
        const door = Door.spawn({ position: new Vec3(14.75, 5, 0) });
        Physics3D.hingeJoint(post, door, {
            anchorA: new Vec3(0, 0, 0),
            anchorB: new Vec3(-0.75, 0, 0),
            enableLimit: true,
            lowerAngle: -0.5,
            upperAngle: 0.5,
        });

        Ghost.spawn({ position: new Vec3(4, 2, 0) });
        Lander.spawn({ position: new Vec3(4, 2, 4) });

        Trapdoor.spawn({ position: new Vec3(-20, 6, 12) });
        Shelf.spawn({ position: new Vec3(-8, 6, 12) });
        Ledge.spawn({ position: new Vec3(-60, 6, 12) });
        Marble.spawn({ position: new Vec3(-60, 6.75, 12), state: { lane: 7 } });
        Marble.spawn({ position: new Vec3(-58.5, 6.75, 12), state: { lane: 8 } });
        Marble.spawn({ position: new Vec3(-55, 6.75, 12), state: { lane: 9 } });
        Marble.spawn({ position: new Vec3(-20, 6.75, 12), state: { lane: 0 } });
        Marble.spawn({ position: new Vec3(-15, 6.75, 12), state: { lane: 1 } });
        Marble.spawn({ position: new Vec3(-8, 6.75, 12), state: { lane: 2 } });
        Marble.spawn({ position: new Vec3(-3, 6.75, 12), state: { lane: 3 } });
        Sinker.spawn({ position: new Vec3(20, 0.6, -20) });
        Floater.spawn({ position: new Vec3(18, 4, 12) });
        Physics3D.maxAngularVelocity = 20;
        Top.spawn({ position: new Vec3(30, 4, 12) });
        Top.spawn({ position: new Vec3(34, 4, 12), body: { maxAngularVelocity: -1 } });
    }
}
