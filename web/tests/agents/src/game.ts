import {
    command, defineEntity, Events, Geometry, Navigation, on, PathStatus, PurrNavMeshAgent, Quat, Simulated, simulate, Vec3, withOwnership, type i32,
} from "@purrnet/cheetah";

/** What simulated code has of an agent, kept for the page to hold its own reading against. */
export class Dog extends Simulated {
    ticks: i32 = 0;
    goal = Vec3.zero;
    stopAt: i32 = 0;
    halted = false;
    given = false;

    left = 0;
    status: PathStatus = PathStatus.Invalid;
    corners: Vec3[] = [];
    has = false;
    stands = false;
    to = Vec3.zero;
    next = Vec3.zero;
    turn = Vec3.zero;
    end = Vec3.zero;

    @simulate walk(agent: PurrNavMeshAgent) {
        this.ticks += 1;
        if (this.ticks === 2) this.given = agent.setDestination(this.goal);
        if (this.ticks === this.stopAt) {
            this.stop(agent);
            this.halted = agent.isStopped; // What the helper did to it is seen here
        }
        this.left = agent.remainingDistance;
        this.status = agent.pathStatus;
        this.corners = agent.corners;
        this.has = agent.hasPath;
        this.stands = agent.isOnNavMesh;
        this.to = agent.destination;
        this.next = agent.nextPosition;
        this.turn = agent.steeringTarget;
        this.end = agent.pathEndPosition;
    }

    stop(agent: PurrNavMeshAgent) {
        agent.isStopped = true;
        agent.velocity = Vec3.zero;
    }

    @command @withOwnership go(agent: PurrNavMeshAgent) { agent.isStopped = false; }
}

/** Ground with a gap in it and an island no way leads to, turned and off the origin, so a path bends and its places aren't the mesh's own. */
export class Yard extends Simulated {
    @on(Events.Spawned) lay() {
        const mesh = new Geometry.Mesh();
        mesh.vertices = [new Vec3(0, 0, 0), new Vec3(4, 0, 0), new Vec3(4, 0, 12), new Vec3(0, 0, 12),
            new Vec3(8, 0, 0), new Vec3(8, 0, 12), new Vec3(4, 0, 8), new Vec3(8, 0, 8),
            new Vec3(0, 0, 20), new Vec3(4, 0, 20), new Vec3(4, 0, 24), new Vec3(0, 0, 24)];
        mesh.indices = [0, 3, 1, 1, 3, 6, 6, 3, 2, 6, 2, 7, 7, 2, 5, 8, 11, 9, 9, 11, 10];
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(mesh));
    }
}

export const DogEntity = defineEntity({ dog: Dog, agent: new PurrNavMeshAgent({ speed: 3, baseOffset: 0.5, radius: 0.25 }) });

/** One whose own code never names its agent: what spawns it says where it goes. */
export class Pup extends Simulated {
    age: i32 = 0;
    @simulate grow() { this.age += 1; }
}
export const PupEntity = defineEntity({ pup: Pup, agent: new PurrNavMeshAgent({ speed: 2, radius: 0.25 }) });

const TURN = 0.5;

export class Shepherd extends Simulated {
    age: i32 = 0;
    sent = false;
    far = 0;

    /** One is sent on the line after its spawn, and has its path on the next. */
    @simulate send() {
        this.age += 1;
        if (this.age !== 10) return;
        const last = PupEntity.spawn({ position: Shepherd.out(1, 2) });
        last.agent.speed = 1;
        this.sent = last.agent.setDestination(Shepherd.out(1, 6)) && last.agent.hasPath;
        this.far = last.agent.remainingDistance;
    }

    /** Another entity's agent, read and told from here. */
    @simulate herd() {
        for (const one of DogEntity.findAll()) {
            if (one.dog.ticks !== 1) continue;
            one.agent.speed = 4;
            one.agent.areaMask |= 1;
        }
    }

    /** A place on the yard. */
    static out(x: number, z: number): Vec3 { return new Vec3(3, 1, -2).add(Quat.axisAngle(Vec3.up, TURN).rotate(new Vec3(x, 0, z))); }

    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) {
        Shepherd.spawn({});
        Yard.spawn({ position: Shepherd.out(0, 0), rotation: Quat.axisAngle(Vec3.up, TURN) });
        DogEntity.spawn({ owner: e.player, position: Shepherd.out(1, 1), dog: { goal: Shepherd.out(7, 11), stopAt: 50 } });
        DogEntity.spawn({ owner: e.player, position: Shepherd.out(3, 1), dog: { goal: Shepherd.out(1, 22), stopAt: 40 }, agent: { baseOffset: 0 } });
        // Sent as it's made, in the tick its ground is laid. The second waits to be let go
        PupEntity.spawn({ position: Shepherd.out(1, 2), agent: { speed: 6, destination: Shepherd.out(1, 6) } });
        PupEntity.spawn({ position: Shepherd.out(3, 2), agent: { isStopped: true, destination: Shepherd.out(3, 6) } });
    }
}
