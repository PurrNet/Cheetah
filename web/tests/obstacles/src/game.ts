import {
    command, defineEntity, Events, Geometry, Match, Navigation, NavMeshObstacleShape, on, PathStatus, PurrNavMeshAgent, PurrNavMeshObstacle, Simulated, simulate, Vec2, Vec3, View,
    type i32, type Sender,
} from "@purrnet/cheetah";

/** Open ground: 24 m each way. */
export class Floor extends Simulated {
    @on(Events.Spawned) lay() {
        const mesh = new Geometry.Mesh();
        mesh.addGrid(Vec3.zero, new Vec2(24, 24), 2, 2);
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(mesh), 0.4);
    }
}

/** A wall across a floor, which code puts in the way: it has no obstacle in its defineEntity. */
export class Wall extends Simulated {
    wide = 1;
    @on(Events.Spawned) stand() { Navigation.setObstacle(this, { size: new Vec3(0.4, 2, this.wide), carving: true }); }
    @command fall(_sender: Sender) { Navigation.removeObstacle(this); }
}

/** What simulated code has of an obstacle, kept for the page to hold its own reading against. */
type Seen = { enabled: boolean; shape: NavMeshObstacleShape; center: Vec3; size: Vec3; radius: number; height: number; carving: boolean; only: boolean; threshold: number; time: number; velocity: Vec3 };

/** A door in the wall's gap: shut, no way leads through. */
export class Door extends Simulated {
    open = false;
    @command toggle(_sender: Sender) { this.open = !this.open; }
    @simulate block(obstacle: PurrNavMeshObstacle) { obstacle.enabled = !this.open; }
}
export const DoorEntity = defineEntity({ door: Door, obstacle: new PurrNavMeshObstacle({ size: new Vec3(0.3, 2, 3), center: new Vec3(0, 1, 0), carving: true }) });

/** Something round in the way, and whatever is asked of it. */
export class Crate extends Simulated {
    pace = 0;
    seen: Seen = { enabled: false, shape: NavMeshObstacleShape.Box, center: Vec3.zero, size: Vec3.zero, radius: 0, height: 0, carving: false, only: false, threshold: 0, time: 0, velocity: Vec3.zero };

    @simulate slide(obstacle: PurrNavMeshObstacle) {
        this.position = this.position.add(new Vec3(0, 0, this.pace * Match.deltaTime));
        this.seen = {
            enabled: obstacle.enabled, shape: obstacle.shape, center: obstacle.center, size: obstacle.size, radius: obstacle.radius, height: obstacle.height, carving: obstacle.carving,
            only: obstacle.carveOnlyStationary, threshold: obstacle.carvingMoveThreshold, time: obstacle.carvingTimeToStationary, velocity: obstacle.velocity,
        };
    }
    @command push(obstacle: PurrNavMeshObstacle, pace: number, _sender: Sender) {
        this.pace = pace;
        obstacle.carveOnlyStationary = false;
        obstacle.carvingMoveThreshold = 0.25;
        obstacle.carvingTimeToStationary = 2;
        obstacle.center = new Vec3(0, 0.5, 0);
    }
    @command grow(obstacle: PurrNavMeshObstacle, radius: number, height: number, _sender: Sender) {
        obstacle.radius = radius;
        obstacle.height = height;
    }
    @command square(obstacle: PurrNavMeshObstacle, size: Vec3, _sender: Sender) {
        obstacle.shape = NavMeshObstacleShape.Box;
        obstacle.size = size;
    }
}
export const Barrel = defineEntity({ crate: Crate, obstacle: new PurrNavMeshObstacle({ radius: 1, carving: true }) });
/** One that cuts no hole: who comes near goes around it. */
export const Post = defineEntity({ crate: Crate, obstacle: new PurrNavMeshObstacle({ radius: 0.5, height: 2 }) });
export const Box = defineEntity({ crate: Crate, obstacle: new PurrNavMeshObstacle() });

/** What a View on the page was given of a walker's obstacle. */
export const shown: string[] = [];

/** One who goes somewhere, and counts how it went. */
export class Walker extends Simulated {
    name: i32 = 0;
    goal = Vec3.zero;
    middle = Vec3.zero;
    ticks: i32 = 0;
    /** How near it came to the middle of its floor, and how far from the straight way it went. */
    nearest = 100;
    aside = 0;
    partial = false;
    again = false;

    left = 0;
    status: PathStatus = PathStatus.Invalid;
    corners: Vec3[] = [];
    stale = false;
    pending = false;
    has = false;
    to = Vec3.zero;
    turn = Vec3.zero;
    end = Vec3.zero;

    @on(Events.Spawned) start(agent: PurrNavMeshAgent) { agent.destination = this.goal; }

    @simulate walk(agent: PurrNavMeshAgent) {
        this.ticks += 1;
        this.nearest = Math.min(this.nearest, this.position.distance(this.middle));
        this.aside = Math.max(this.aside, Math.abs(this.position.z - this.goal.z));
        if (agent.pathStatus === PathStatus.Partial) this.partial = true;
        if (this.again && agent.isPathStale) agent.setDestination(this.goal);

        this.left = agent.remainingDistance;
        this.status = agent.pathStatus;
        this.corners = agent.corners;
        this.stale = agent.isPathStale;
        this.pending = agent.pathPending;
        this.has = agent.hasPath;
        this.to = agent.destination;
        this.turn = agent.steeringTarget;
        this.end = agent.pathEndPosition;
    }

    @command lead(goal: Vec3, agent: PurrNavMeshAgent, _sender: Sender) {
        this.goal = goal;
        this.nearest = 100;
        this.aside = 0;
        agent.destination = goal;
    }
    /** It goes nowhere, however it's sent. */
    @command pin(agent: PurrNavMeshAgent, _sender: Sender) { agent.speed = 0; }
    /** It looks for the way itself, each time what it has is stale. */
    @command ask(_sender: Sender) { this.again = true; }
}
export const WalkerEntity = defineEntity({ walker: Walker, agent: new PurrNavMeshAgent({ radius: 0.4 }) });

/** One who walks, and is in the way of others while it stands. */
export class Guard extends Simulated {
    @command stand(agent: PurrNavMeshAgent, obstacle: PurrNavMeshObstacle, _sender: Sender) {
        agent.enabled = false;
        obstacle.enabled = true;
        const x = this.position.x;
        View(() => { shown.push(`${obstacle.enabled} ${obstacle.radius} ${x}`); });
    }
}
export const GuardEntity = defineEntity({ guard: Guard, agent: new PurrNavMeshAgent(), obstacle: new PurrNavMeshObstacle({ radius: 0.5, enabled: false }) });

/** The floors are 100 m from each other. */
export class Yard extends Simulated {
    made = 0;
    held = false;

    /** One made and changed on the next line, by the entity it has, with what it has read back. */
    @on(Events.Spawned) make() {
        const box = Box.spawn({ position: new Vec3(0, 0, 400), obstacle: { size: new Vec3(2, 1, 4), carving: true } });
        box.obstacle.height = 3;
        this.made = box.obstacle.size.y + box.obstacle.radius;
        this.held = box.obstacle.carving && box.obstacle.shape === NavMeshObstacleShape.Box;
    }

    /** A box over whoever stands there. */
    @command drop(at: Vec3, _sender: Sender) { Box.spawn({ position: at, obstacle: { size: new Vec3(2, 1, 6), carving: true } }); }

    @on(Events.PlayerJoined) static joined() {
        for (let at = 0; at < 5; at++) Floor.spawn({ position: new Vec3(0, 0, at * 100) });
        Yard.spawn({});
        // A wall with a gap of 3 m, and the door that shuts it. One waits for it, and one has a path that isn't looked for again
        Wall.spawn({ position: new Vec3(0, 0, -6.75), wide: 10.5 });
        Wall.spawn({ position: new Vec3(0, 0, 6.75), wide: 10.5 });
        DoorEntity.spawn({});
        WalkerEntity.spawn({ position: new Vec3(-6, 0, 0), walker: { name: 1, goal: new Vec3(6, 0, 0) } });
        // A barrel that cuts a hole, and a post that doesn't, each in the middle of someone's way
        Barrel.spawn({ position: new Vec3(0, 0, 100) });
        WalkerEntity.spawn({ position: new Vec3(-5, 0, 100), walker: { name: 2, goal: new Vec3(5, 0, 100), middle: new Vec3(0, 0, 100) } });
        Post.spawn({ position: new Vec3(0, 0, 200) });
        WalkerEntity.spawn({ position: new Vec3(-5, 0, 200), walker: { name: 3, goal: new Vec3(5, 0, 200), middle: new Vec3(0, 0, 200) } });
        GuardEntity.spawn({ position: new Vec3(3, 0, 300) });
        WalkerEntity.spawn({ position: new Vec3(-6, 0, 404), walker: { name: 4, goal: new Vec3(-6, 0, 404) }, agent: { autoRepath: false } });
    }
}
