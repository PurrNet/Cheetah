// PurrNavMeshObstacle: what defineEntity and spawn say of one, set and read by its own entity's code, by another's and by a
// helper, and the ones code gives and takes away
import {
    command, defineEntity, Events, Geometry, Match, Navigation, NavMeshObstacleShape, on, Physics3D, PurrNavMeshAgent, PurrNavMeshObstacle, Simulated, simulate, Vec2, Vec3, view,
    type i32, type PurrNavMeshObstacleOptions, type Sender,
} from "@purrnet/cheetah";

const HOLE = { carving: true, carvingTimeToStationary: 0 };

export class Floor extends Simulated {
    @on(Events.Spawned) lay() {
        const mesh = new Geometry.Mesh();
        mesh.addGrid(Vec3.zero, new Vec2(12, 12), 6, 6);
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(mesh), 0.3);
    }

    /** For someone wider. */
    @simulate widen() { Navigation.setGround(this, new Navigation.NavMesh(), this.position.x); }
}

/** A door: shut, it's in the way. */
export class Door extends Simulated {
    open = false;
    size = new Vec3(2, 2, 0.3);

    @command toggle(sender: Sender) { this.open = !this.open; }

    @simulate block(obstacle: PurrNavMeshObstacle) { obstacle.enabled = !this.open; }

    @simulate change(obstacle: PurrNavMeshObstacle) {
        obstacle.center = new Vec3(0, obstacle.height / 2, 0);
        obstacle.size = obstacle.size.scale(2);
        obstacle.size = this.size;
        obstacle.radius += 0.5;
        obstacle.height = Math.max(obstacle.height, 1);
        obstacle.shape = this.open ? NavMeshObstacleShape.Capsule : NavMeshObstacleShape.Box;
        obstacle.carving = !obstacle.carving;
        obstacle.carveOnlyStationary = obstacle.shape === NavMeshObstacleShape.Box;
        obstacle.carvingMoveThreshold *= 2;
        obstacle.carvingTimeToStationary = 1;
        if (obstacle.velocity.length() > 1) this.stop(obstacle);
        switch (obstacle.shape) {
            case NavMeshObstacleShape.Box: this.size = obstacle.size; break;
        }
    }

    /** A helper is given the obstacle itself, whichever entity's it is. */
    stop(obstacle: PurrNavMeshObstacle) {
        obstacle.enabled = false;
        obstacle.height -= 1;
    }

    @on(Events.Spawned) start(obstacle: PurrNavMeshObstacle) { obstacle.radius = 0.5; }

    @view show(obstacle: PurrNavMeshObstacle) { document.title = `${obstacle.enabled} ${obstacle.radius} ${obstacle.size.x} ${obstacle.velocity.x} ${obstacle.shape}`; }
}

export class Thing extends Simulated {
    kind: NavMeshObstacleShape = NavMeshObstacleShape.Box;
}

/** What's as it is unless said: a box a meter wide. */
export const Block = defineEntity({ thing: Thing, obstacle: new PurrNavMeshObstacle() });
export const DoorEntity = defineEntity({ door: Door, obstacle: new PurrNavMeshObstacle({ size: new Vec3(2, 2, 0.3), center: new Vec3(0, 1, 0), carving: true, carvingTimeToStationary: 0 }) });
/** Said by a radius, it's round. */
export const Barrel = defineEntity({ thing: Thing, obstacle: new PurrNavMeshObstacle({ radius: 0.5, carving: true }) });
export const Pillar = defineEntity({ thing: Thing, obstacle: new PurrNavMeshObstacle({ radius: 0.4, height: 3, carving: true, carveOnlyStationary: false, carvingMoveThreshold: 0.5 }) });
/** ...unless it says it's a box. */
export const Post = defineEntity({ thing: Thing, obstacle: new PurrNavMeshObstacle({ shape: NavMeshObstacleShape.Box, radius: 0.2, height: 4 }) });
export const Tall = defineEntity({ thing: Thing, obstacle: new PurrNavMeshObstacle({ height: 4, enabled: false }) });
export const Cylinder = defineEntity({ thing: Thing, obstacle: new PurrNavMeshObstacle({ shape: NavMeshObstacleShape.Capsule, size: new Vec3(2, 1, 2) }) });
/** One who walks, and is in the way while it stands. */
export const Guard = defineEntity({ thing: Thing, body: new Physics3D.Body({ type: "kinematic" }), agent: new PurrNavMeshAgent({ autoRepath: false }), obstacle: new PurrNavMeshObstacle({ ...HOLE, enabled: false }) });

export class Room extends Simulated {
    stale: i32 = 0;
    shut: i32 = 0;
    wide = 1;
    kind: NavMeshObstacleShape = NavMeshObstacleShape.Capsule;

    @on(Events.PlayerJoined) static joined() {
        Floor.spawn({});
        Room.spawn({});
        WalkerEntity.spawn({});
        Block.spawn({ obstacle: { size: new Vec3(3, 1, 1) } });
        DoorEntity.spawn({ position: new Vec3(4, 0, 4) });
        DoorEntity.spawn({ obstacle: { enabled: false, height: 5 } });
        Barrel.spawn({ obstacle: { radius: 2 } });
        Barrel.spawn({ obstacle: { size: new Vec3(2, 2, 0.3) } });
        Pillar.spawn({ obstacle: { height: 1, carving: false } });
        Block.spawn({ obstacle: { radius: 1 } });
        Guard.spawn({});
        Guard.spawn({ agent: { enabled: false }, obstacle: { enabled: true } });
    }

    /** Another entity's: read, set, kept in a variable and in a list. */
    @simulate doors() {
        const shut: PurrNavMeshObstacle[] = [];
        this.shut = 0;
        for (const one of DoorEntity.findAll()) {
            const obstacle = one.obstacle;
            if (obstacle.enabled) shut.push(obstacle);
            obstacle.enabled = one.door.open;
            obstacle.size = new Vec3(this.wide, 2, 0.3);
            one.obstacle.radius = this.wide;
            obstacle.height += 1;
            obstacle.carvingMoveThreshold += 0.1;
            obstacle.shape = this.kind;
            this.kind = one.obstacle.shape;
            this.wide = obstacle.radius + obstacle.velocity.x;
        }
        for (const obstacle of shut) obstacle.carving = false;
        this.shut = shut.length;
    }

    /** One's as it's made, with what's worked out here. */
    @command build(wide: number, sender: Sender) {
        const made = Block.spawn({ position: this.position, obstacle: { size: new Vec3(wide, 1, wide), shape: this.kind } });
        made.obstacle.carving = true;
        made.obstacle.radius = wide;
        this.wide = made.obstacle.size.x;
        Barrel.spawn({ obstacle: { radius: wide, enabled: wide > 1 } });
    }

    /** What has no obstacle is given one, whose settings are these alone however often it's said, and has it taken away. */
    @simulate gives() {
        Navigation.setObstacle(this, { size: new Vec3(2, 2, 0.3), carving: true });
        Navigation.setObstacle(this, { radius: this.wide, ...HOLE });
        Navigation.setObstacle(this, HOLE);
        Navigation.setObstacle(this, {});
        for (const thing of Thing.findAll()) {
            Navigation.setObstacle(thing, { shape: thing.kind, center: Vec3.up, height: this.wide, enabled: this.shut > 1 });
            if (this.shut === 0) Navigation.removeObstacle(thing);
        }
        Navigation.removeObstacle(this);
    }

    /** The settings by a name: here, by what's so, and as a helper is given them. */
    @simulate names() {
        const shape = { radius: this.wide, height: 2 };
        Navigation.setObstacle(this, shape);
        const wall = new PurrNavMeshObstacle({ size: new Vec3(this.wide, 1, 1) });
        Navigation.setObstacle(this, this.wide > 2 ? wall : { radius: 1 });
        const hole: PurrNavMeshObstacleOptions = HOLE;
        this.put(hole);
        this.put({ ...HOLE, radius: 3 });
    }

    put(shape: PurrNavMeshObstacleOptions) { Navigation.setObstacle(this, shape); }

    @command wait(sender: Sender) { this.later(); }

    async later() {
        const shape = { radius: 1 };
        Navigation.setObstacle(this, shape);
        await Match.wait(1);
        Navigation.removeObstacle(this);
    }

    /** With autoRepath off, code says when to look for the way again. */
    @simulate repath() {
        this.stale = 0;
        for (const one of Guard.findAll()) {
            const agent = one.agent;
            if (!agent.isPathStale) continue;
            this.stale++;
            agent.autoRepath = !agent.autoRepath;
        }
    }
}

export class Walker extends Simulated {
    @simulate go(agent: PurrNavMeshAgent) {
        if (agent.isPathStale && !agent.autoRepath) agent.resetPath();
        agent.autoRepath = true;
    }
}
export const WalkerEntity = defineEntity({ walker: Walker, agent: new PurrNavMeshAgent() });
