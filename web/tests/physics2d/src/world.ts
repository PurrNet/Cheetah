// C09_physics_2d (Box2D) conformance simulation: 2D bodies, polygons, tilemaps, kinematics parity,
// solid & sensor touch/part events, inside(), raycast/raycastAll/overlap/overlapPoint queries,
// distance & revolute joints, collision layers/masks, localized instance methods, and static ECS systems.
import {
    after,
    before,
    defineEntity,
    Events,
    on,
    Physics2D,
    simulate,
    view,
    Simulated,
    Stages,
    Quat,
    Vec2,
    Vec3,
    type f32,
    type i32,
} from "@purrnet/cheetah";

export class CrateState extends Simulated {
    ticks: i32 = 0;
    solidTouches: i32 = 0;

    @simulate
    @after(Stages.Physics)
    countTick() {
        this.ticks += 1;
    }

    @on(Physics2D.Touched)
    onTouched(e: Physics2D.Touched) {
        if (!e.trigger) this.solidTouches += 1;
    }
}

export class BallState extends Simulated {
    solidTouches: i32 = 0;
    solidParts: i32 = 0;

    @on(Physics2D.Touched)
    onTouched(e: Physics2D.Touched) {
        if (!e.trigger) this.solidTouches += 1;
    }

    @on(Physics2D.Parted)
    onParted(e: Physics2D.Parted) {
        if (!e.trigger) this.solidParts += 1;
    }
}

export class WedgeState extends Simulated {
    solidTouches: i32 = 0;

    @on(Physics2D.Touched)
    onTouched(e: Physics2D.Touched) {
        if (!e.trigger) this.solidTouches += 1;
    }
}

export class FreeFallerState extends Simulated {
    steps: i32 = 0;
}

export class MoverState extends Simulated {
    steps: i32 = 0;
}

export class SensorState extends Simulated {
    entered: i32 = 0;
    exited: i32 = 0;
    maxInside: i32 = 0;
    lastInside: i32 = -1;

    @on(Physics2D.Touched)
    onEnter(e: Physics2D.Touched) {
        if (e.trigger) this.entered += 1;
    }

    @on(Physics2D.Parted)
    onExit(e: Physics2D.Parted) {
        if (e.trigger) this.exited += 1;
    }

    @simulate
    @after(Stages.Physics)
    pollInside() {
        const visitors = Physics2D.inside(this);
        if (visitors.length > this.maxInside) this.maxInside = visitors.length;
        this.lastInside = visitors.length;
    }
}

export class PendulumState extends Simulated {
    minY: f32 = 100;
    maxDistErr: f32 = 0;
}

export class ArmState extends Simulated {
    maxAbsAngle: f32 = 0;
}

export class LanderState extends Simulated {
    solidTouches: i32 = 0;

    @on(Physics2D.Touched)
    onTouched(e: Physics2D.Touched) {
        if (!e.trigger) this.solidTouches += 1;
    }
}

export const TileFloor = defineEntity({
    body: new Physics2D.Body({ type: "static", layer: 1, mask: 5 }),
    tiles: new Physics2D.TilemapCollider({
        columns: 10,
        rows: 2,
        tileSize: new Vec2(1, 1),
        offset: new Vec2(-5, -2),
        solid: [
            1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
            1, 1, 1, 1, 0, 0, 1, 1, 1, 1,
        ],
    }),
});

export const Crate = defineEntity({
    state: CrateState,
    body: new Physics2D.Body({ type: "dynamic", layer: 1, mask: 1 }),
    box: new Physics2D.BoxCollider({ size: new Vec2(1, 1) }),
});

export const Ball = defineEntity({
    state: BallState,
    body: new Physics2D.Body({ type: "dynamic", layer: 1, mask: 1 }),
    circle: new Physics2D.CircleCollider({ radius: 0.4, bounce: 0.3 }),
});

export const Wedge = defineEntity({
    state: WedgeState,
    body: new Physics2D.Body({ type: "dynamic", layer: 1, mask: 1 }),
    poly: new Physics2D.PolygonCollider({
        points: [new Vec2(-0.5, -0.5), new Vec2(0.5, -0.5), new Vec2(0, 0.5)],
    }),
});

export const FreeFaller = defineEntity({
    state: FreeFallerState,
    body: new Physics2D.Body({ type: "dynamic", layer: 8, mask: 0, linearDamping: 0 }),
    circle: new Physics2D.CircleCollider({ radius: 0.25 }),
});

export const Mover = defineEntity({
    state: MoverState,
    body: new Physics2D.Body({ type: "kinematic", layer: 1, mask: 1, velocity: new Vec2(3, 0) }),
    box: new Physics2D.BoxCollider({ size: new Vec2(1, 0.5) }),
});

export const SensorZone = defineEntity({
    state: SensorState,
    body: new Physics2D.Body({ type: "static", layer: 1, mask: 1 }),
    circle: new Physics2D.CircleCollider({ radius: 1.0, trigger: true }),
});

export const PinAnchor = defineEntity({
    body: new Physics2D.Body({ type: "static", layer: 16, mask: 0 }),
    circle: new Physics2D.CircleCollider({ radius: 0.2 }),
});

export const Pendulum = defineEntity({
    state: PendulumState,
    body: new Physics2D.Body({ type: "dynamic", layer: 16, mask: 0 }),
    circle: new Physics2D.CircleCollider({ radius: 0.3 }),
});

export const MotorHub = defineEntity({
    body: new Physics2D.Body({ type: "static", layer: 16, mask: 0 }),
    circle: new Physics2D.CircleCollider({ radius: 0.2 }),
});

export const Arm = defineEntity({
    state: ArmState,
    body: new Physics2D.Body({ type: "dynamic", layer: 16, mask: 0 }),
    box: new Physics2D.BoxCollider({ size: new Vec2(1.5, 0.3) }),
});

export const Ghost = defineEntity({
    body: new Physics2D.Body({ type: "dynamic", layer: 2, mask: 2 }),
    box: new Physics2D.BoxCollider({ size: new Vec2(1, 1) }),
});

export const Lander = defineEntity({
    state: LanderState,
    body: new Physics2D.Body({ type: "dynamic", layer: 4, mask: 1 }),
    box: new Physics2D.BoxCollider({ size: new Vec2(1, 1) }),
});

/** Two panels, of which its own code turns the left one off at tick 60, and back on once the marble is through it. */
export class TrapdoorState extends Simulated {
    ticks: i32 = 0;

    @simulate @before(Stages.Physics) work(left: Physics2D.BoxCollider) {
        this.ticks += 1;
        left.enabled = this.ticks < 60 || this.ticks >= 100;
    }
}

/** A ledge whose own code makes it narrow at tick 60, and lowers the step beside it a metre by its offset. */
export class LedgeState extends Simulated {
    ticks: i32 = 0;

    @simulate @before(Stages.Physics) work(top: Physics2D.BoxCollider, step: Physics2D.BoxCollider) {
        this.ticks += 1;
        if (this.ticks !== 60) return;
        top.size = new Vec2(1, top.size.y);
        step.offset = step.offset.sub(new Vec2(0, 1));
    }
}

/** Two panels whose body, which says nothing of layers, is put on layer 2 at tick 60. */
export class ShelfState extends Simulated {
    ticks: i32 = 0;

    @simulate @before(Stages.Physics) work(body: Physics2D.Body) {
        this.ticks += 1;
        if (this.ticks === 60) body.layer = 2;
    }
}

export class MarbleState extends Simulated {
    lane: i32 = 0;
}

export const Trapdoor = defineEntity({
    state: TrapdoorState,
    body: new Physics2D.Body({ type: "static" }),
    left: new Physics2D.BoxCollider({ size: new Vec2(2, 0.5) }),
    right: new Physics2D.BoxCollider({ size: new Vec2(2, 0.5), offset: new Vec2(5, 0) }),
});

/** A floor of tiles in two pieces, off at tick 60 and on again at 100, beside a panel of its own that stays. */
export class HatchState extends Simulated {
    ticks: i32 = 0;
    wasOff = false;

    @simulate work(tiles: Physics2D.TilemapCollider) {
        this.ticks += 1;
        tiles.enabled = this.ticks < 60 || this.ticks >= 100;
        if (!tiles.enabled) this.wasOff = true;
    }
}

export const Hatch = defineEntity({
    state: HatchState,
    body: new Physics2D.Body({ type: "static" }),
    tiles: new Physics2D.TilemapCollider({ columns: 6, rows: 1, tileSize: new Vec2(1, 0.5), offset: new Vec2(-3, -0.25), solid: [1, 1, 0, 0, 1, 1] }),
    rim: new Physics2D.BoxCollider({ size: new Vec2(2, 0.5), offset: new Vec2(6, 0) }),
});

/** What PitState's view was handed last, for the page to read: a static field would be the match's, which no view sets. */
export const shown = { pit: "" };

/** A floor dug from under one marble at tick 60, and built under another before it lands. */
export class PitState extends Simulated {
    ticks: i32 = 0;

    @simulate dig(ground: Physics2D.TilemapCollider) {
        this.ticks += 1;
        if (this.ticks === 60) {   // two tiles, as a marble is as wide as one
            ground.setSolid(1, 0, false);
            ground.setSolid(2, 0, false);
        }
        if (this.ticks === 2) ground.setSolid(18, 0, !ground.isSolid(18, 0));
    }

    @view static draw(ground: Physics2D.TilemapCollider) {
        shown.pit = [0, 1, 18, 19].map(col => ground.isSolid(col, 0) ? 1 : 0).join("") + ground.enabled;
    }
}

export const Pit = defineEntity({
    state: PitState,
    body: new Physics2D.Body({ type: "static" }),
    ground: new Physics2D.TilemapCollider({ columns: 20, rows: 1, tileSize: new Vec2(1, 0.5), solid: [1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0] }),
});

export const Ledge = defineEntity({
    state: LedgeState,
    body: new Physics2D.Body({ type: "static" }),
    top: new Physics2D.BoxCollider({ size: new Vec2(4, 0.5) }),
    step: new Physics2D.BoxCollider({ size: new Vec2(2, 0.5), offset: new Vec2(5, 0) }),
});

export const Shelf = defineEntity({
    state: ShelfState,
    body: new Physics2D.Body({ type: "static" }),
    left: new Physics2D.BoxCollider({ size: new Vec2(2, 0.5) }),
    right: new Physics2D.BoxCollider({ size: new Vec2(2, 0.5), offset: new Vec2(5, 0) }),
});

export const Marble = defineEntity({
    state: MarbleState,
    body: new Physics2D.Body({ type: "dynamic", mask: 1 }),
    ball: new Physics2D.CircleCollider({ radius: 0.5 }),
});

/** A coin that starts faster than the world has bodies spin. */
export class CoinState extends Simulated {
    spin: f32 = 0;

    @simulate @after(Stages.Physics) look(body: Physics2D.Body) { this.spin = body.spin; }
}

export const Coin = defineEntity({
    state: CoinState,
    body: new Physics2D.Body({ type: "dynamic", gravityScale: 0, spin: 40 }),
    round: new Physics2D.CircleCollider({ radius: 0.5 }),
});

/** Its constructor says where it starts, and a helper that is handed its body moves it. */
export class ShuttleState extends Simulated {
    ticks: i32 = 0;
    started = Vec3.zero;
    left: f32 = 0;
    fastest: f32 = 0;
    turned = Quat.identity;

    constructor(x: f32 = 40) {
        super();
        this.position = new Vec3(x, 9, 0);
        this.rotation = Quat.axisAngle(Vec3.forward, 3);
    }

    @on(Events.Spawned) placed() { this.started = this.position; }

    @simulate go(body: Physics2D.Body) {
        this.ticks += 1;
        if (this.ticks === 60) {
            this.left = this.position.x;
            this.position = new Vec3(50, 3, 7);
        }
        this.turned = this.rotation;
        if (this.ticks === 30) this.rotation = Quat.axisAngle(Vec3.forward, 4); // 4 - 2 pi, as a body has it
        this.steer(body, this.ticks < 60 ? 3 : 0);
        this.fastest = Math.max(this.fastest, body.velocity.x); // What steer set
    }

    private steer(body: Physics2D.Body, by: f32) {
        body.velocity = new Vec2(by * 2, 0);
        this.slower(body);
    }

    private slower(body: Physics2D.Body) { body.velocity = body.velocity.scale(0.5); }
}

export const Shuttle = defineEntity({
    state: ShuttleState,
    body: new Physics2D.Body({ gravityScale: 0 }),
    round: new Physics2D.CircleCollider({ radius: 0.5 }),
});

export class Physics2DWorld extends Simulated {
    static ticks: i32 = 0;

    // Kinematics parity samples at exactly N = 60 physics ticks (t = 1.0s)
    static freeFallYAt60: f32 = 0;
    static moverXAt60: f32 = 0;

    // External static @on ECS event counters
    static globalSolidTouches: i32 = 0;
    static globalSolidParts: i32 = 0;
    static globalSensorTouches: i32 = 0;
    static globalSensorParts: i32 = 0;

    // Query results sampled at tick 100 after dynamic bodies settle
    static queriesRan: i32 = 0;
    static rayHitOk: i32 = 0;
    static rayHitY: f32 = 0;
    static rayHitNormalY: f32 = 0;
    static rayAllCount: i32 = 0;
    static overlapCount: i32 = 0;
    static overlapPointCount: i32 = 0;
    static overlapEmptyCount: i32 = -1;
    static filteredMissOk: i32 = 0;
    static filteredHitOk: i32 = 0;
    static filteredHitY: f32 = 0;

    @on(Events.Started)
    static start() {
        Physics2D.gravity = new Vec2(0, -10);
        Physics2D.maxSpin = 20;
        Coin.spawn({ position: new Vec2(30, 6) });
        Shuttle.spawn();
        Shuttle.spawn({ position: new Vec2(60, 1) });

        TileFloor.spawn({ position: new Vec2(0, 0) });
        Crate.spawn({ position: new Vec2(-2, 3) });
        Ball.spawn({ position: new Vec2(0, 3) });
        Wedge.spawn({ position: new Vec2(2.5, 3) });

        FreeFaller.spawn({ position: new Vec2(-10, 20) });
        Mover.spawn({ position: new Vec2(10, 4) });
        SensorZone.spawn({ position: new Vec2(12, 4) });

        const anchor = PinAnchor.spawn({ position: new Vec2(-8, 6) });
        const pendulum = Pendulum.spawn({ position: new Vec2(-6, 6) });
        Physics2D.distanceJoint(anchor, pendulum, { length: 2 });

        const hub = MotorHub.spawn({ position: new Vec2(8, 8) });
        const arm = Arm.spawn({ position: new Vec2(8, 8) });
        Physics2D.hingeJoint(hub, arm, {
            enableMotor: true,
            motorSpeed: 4,
            maxMotorTorque: 50,
        });

        Ghost.spawn({ position: new Vec2(3.5, 2) });
        Lander.spawn({ position: new Vec2(-3.5, 2) });

        Trapdoor.spawn({ position: new Vec2(-20, 6) });
        Shelf.spawn({ position: new Vec2(-8, 6) });
        Ledge.spawn({ position: new Vec2(-60, 6) });
        Marble.spawn({ position: new Vec2(-60, 6.75), state: { lane: 7 } });
        Marble.spawn({ position: new Vec2(-58.5, 6.75), state: { lane: 8 } });
        Marble.spawn({ position: new Vec2(-55, 6.75), state: { lane: 9 } });
        Marble.spawn({ position: new Vec2(-20, 6.75), state: { lane: 0 } });
        Marble.spawn({ position: new Vec2(-15, 6.75), state: { lane: 1 } });
        Marble.spawn({ position: new Vec2(-8, 6.75), state: { lane: 2 } });
        Marble.spawn({ position: new Vec2(-3, 6.75), state: { lane: 3 } });
        Hatch.spawn({ position: new Vec2(-40, 6) });
        Pit.spawn({ position: new Vec2(-90, 6) });
        Marble.spawn({ position: new Vec2(-88, 7), state: { lane: 10 } });
        Marble.spawn({ position: new Vec2(-71.5, 8), state: { lane: 11 } });
        Marble.spawn({ position: new Vec2(-80.5, 7), state: { lane: 12 } });
        Marble.spawn({ position: new Vec2(-42, 6.75), state: { lane: 4 } });
        Marble.spawn({ position: new Vec2(-38, 6.75), state: { lane: 5 } });
        Marble.spawn({ position: new Vec2(-34, 6.75), state: { lane: 6 } });
    }

    @simulate
    @after(Stages.Physics)
    static tickWorld() {
        Physics2DWorld.ticks += 1;
        if (Physics2DWorld.ticks === 100) {
            Physics2DWorld.queriesRan = 1;

            const hit = Physics2D.raycast(new Vec2(-2, 3), new Vec2(-2, -1));
            if (hit !== null) {
                Physics2DWorld.rayHitOk = 1;
                Physics2DWorld.rayHitY = hit.point.y;
                Physics2DWorld.rayHitNormalY = hit.normal.y;
            }

            const allHits = Physics2D.raycastAll(new Vec2(-5, 0.4), new Vec2(4, 0.4));
            Physics2DWorld.rayAllCount = allHits.length;

            const overlapped = Physics2D.overlap(new Physics2D.CircleCollider({ radius: 1.5 }), new Vec2(-2, 0.5));
            Physics2DWorld.overlapCount = overlapped.length;

            const atCrate = Physics2D.overlapPoint(new Vec2(-2, 0.5));
            Physics2DWorld.overlapPointCount = atCrate.length;

            const atEmpty = Physics2D.overlapPoint(new Vec2(-2, 10));
            Physics2DWorld.overlapEmptyCount = atEmpty.length;

            const miss = Physics2D.raycast(new Vec2(-3.5, 3), new Vec2(-3.5, -1), { mask: 2 });
            if (miss === null) {
                Physics2DWorld.filteredMissOk = 1;
            }

            const layerHit = Physics2D.raycast(new Vec2(-3.5, 3), new Vec2(-3.5, -1), { mask: 4 });
            if (layerHit !== null) {
                Physics2DWorld.filteredHitOk = 1;
                Physics2DWorld.filteredHitY = layerHit.point.y;
            }
        }
    }

    @simulate
    @after(Stages.Physics)
    static trackFreeFaller(state: FreeFallerState, body: Physics2D.Body) {
        state.steps += 1;
        if (state.steps === 60) {
            Physics2DWorld.freeFallYAt60 = body.position.y;
        }
    }

    @simulate
    @after(Stages.Physics)
    static trackMover(state: MoverState, body: Physics2D.Body) {
        state.steps += 1;
        if (state.steps === 60) {
            Physics2DWorld.moverXAt60 = body.position.x;
        }
    }

    @simulate
    @after(Stages.Physics)
    static trackPendulum(state: PendulumState, body: Physics2D.Body) {
        if (body.position.y < state.minY) state.minY = body.position.y;
        const dx = body.position.x - -8;
        const dy = body.position.y - 6;
        const dist = Math.sqrt(dx * dx + dy * dy);
        const err = Math.abs(dist - 2);
        if (err > state.maxDistErr) state.maxDistErr = err;
    }

    @simulate
    @after(Stages.Physics)
    static trackArm(state: ArmState, body: Physics2D.Body) {
        const a = Math.abs(body.angle);
        if (a > state.maxAbsAngle) state.maxAbsAngle = a;
    }

    @on(Physics2D.Touched)
    static anyTouched(e: Physics2D.Touched, body: Physics2D.Body) {
        if (body.type === "static" || body.type === "dynamic" || body.type === "kinematic") {
            if (e.trigger) Physics2DWorld.globalSensorTouches += 1;
            else Physics2DWorld.globalSolidTouches += 1;
        }
    }

    @on(Physics2D.Parted)
    static anyParted(e: Physics2D.Parted, body: Physics2D.Body) {
        if (body.type === "static" || body.type === "dynamic" || body.type === "kinematic") {
            if (e.trigger) Physics2DWorld.globalSensorParts += 1;
            else Physics2DWorld.globalSolidParts += 1;
        }
    }
}
