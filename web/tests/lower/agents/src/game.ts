// PurrNavMeshAgent: sent by its own entity's code, by another's and by a helper, on ground that code gives objects, and what
// asks that ground for the way
import {
    command, defineEntity, Events, Geometry, Navigation, ObstacleAvoidanceType, on, PathStatus, Physics3D, PurrNavMeshAgent, Simulated, simulate, Vec2, Vec3, view, withOwnership,
    type i32, type Sender,
} from "@purrnet/cheetah";

export class Floor extends Simulated {
    size = 12;

    @on(Events.Spawned) lay() {
        const mesh = new Geometry.Mesh();
        mesh.addGrid(Vec3.zero, new Vec2(this.size, this.size), 6, 6);
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(mesh));
    }

    @command clear(sender: Sender) { if (sender === this.owner) this.lift(); }
    lift() { Navigation.setGround(this, new Navigation.NavMesh()); }
}

export class Prey extends Simulated {}

export class Dog extends Simulated {
    goal = Vec3.zero;
    prey: Prey | null = null;
    arrived = false;
    turns: i32 = 0;
    way: PathStatus = PathStatus.Complete;
    left = 0;

    /** Asked the same goal tick after tick, it goes on. */
    @simulate chase(agent: PurrNavMeshAgent) {
        if (this.prey !== null) agent.setDestination(this.prey.position);
        else if (!agent.setDestination(this.goal)) agent.resetPath();
        this.arrived = agent.hasPath && !agent.pathPending && agent.remainingDistance <= agent.stoppingDistance;
        this.way = agent.pathStatus;
        this.left = agent.remainingDistance;
        this.turns = agent.corners.length;
    }

    @simulate sprint(agent: PurrNavMeshAgent) {
        agent.speed += 1;
        agent.speed = Math.min(agent.speed, 9);
        agent.areaMask |= 1 << 3;
        agent.areaMask = 1;
        agent.autoBraking = !agent.isStopped && agent.isOnNavMesh;
        agent.velocity = agent.desiredVelocity.scale(0.5);
        if (agent.pathStatus === PathStatus.Partial && agent.steeringTarget.distance(agent.pathEndPosition) < 1) agent.isStopped = true;
    }

    /** It moves by itself, and the agent goes where it got to. */
    @simulate shove(agent: PurrNavMeshAgent) {
        agent.updatePosition = false;
        agent.nextPosition = agent.nextPosition.add(Vec3.forward);
        agent.destination = agent.destination.add(Vec3.right);
        agent.move(new Vec3(0, 0, 0.1));
        this.halt(agent);
    }

    /** A helper is given the agent itself, whichever entity's it is. */
    halt(agent: PurrNavMeshAgent) {
        agent.isStopped = true;
        agent.velocity = Vec3.zero;
    }

    enraged = false;
    rank: i32 = 200;
    quality: ObstacleAvoidanceType = ObstacleAvoidanceType.MedQualityObstacleAvoidance;
    ways = new Map<PathStatus, i32>();

    /** Who goes around whom. A priority that's known is set as it is, and one worked out here is kept from 0 to 99. */
    @simulate push(agent: PurrNavMeshAgent) {
        agent.avoidancePriority = this.enraged ? 0 : CALM;
        if (this.rank > 5) agent.avoidancePriority = this.rank;
        else agent.avoidancePriority = this.enraged ? Rank.Boss : this.rank * 10;
        agent.avoidancePriority -= 5;
        agent.avoidancePriority++;
        agent.obstacleAvoidanceType = this.enraged ? ObstacleAvoidanceType.NoObstacleAvoidance : this.quality;
        if (agent.obstacleAvoidanceType !== ObstacleAvoidanceType.HighQualityObstacleAvoidance) this.quality = agent.obstacleAvoidanceType;
        if (this.quality >= ObstacleAvoidanceType.GoodQualityObstacleAvoidance) this.ways.set(agent.pathStatus, this.rank);
        this.rank = agent.avoidancePriority;
        switch (this.quality) {
            case ObstacleAvoidanceType.LowQualityObstacleAvoidance:
            case Navigation.ObstacleAvoidanceType.MedQualityObstacleAvoidance:
                this.quality = ObstacleAvoidanceType.GoodQualityObstacleAvoidance;
                break;
            default:
                agent.isStopped = false;
        }
        switch (agent.pathStatus) {
            case PathStatus.Invalid: agent.resetPath(); break;
        }
    }

    @on(Events.Spawned) start(agent: PurrNavMeshAgent) { agent.avoidancePriority = Rank.Boss; }

    @command @withOwnership home(agent: PurrNavMeshAgent, rank: i32) {
        if (agent.enabled) agent.warp(Vec3.zero);
        agent.avoidancePriority = rank;
    }

    @view show(agent: PurrNavMeshAgent) { document.title = `${agent.speed} ${agent.remainingDistance} ${agent.corners.length} ${agent.avoidancePriority}`; }
}

const CALM = 50;
enum Rank { Boss = 3, Pup = 99 }

export const DogEntity = defineEntity({ dog: Dog, agent: new PurrNavMeshAgent({ speed: 5, stoppingDistance: 1.5, areaMask: 7, avoidancePriority: 10 }) });
export const Cart = defineEntity({ prey: Prey, body: new Physics3D.Body({ type: "kinematic" }), box: new Physics3D.BoxCollider(), agent: new PurrNavMeshAgent({ obstacleAvoidanceType: ObstacleAvoidanceType.LowQualityObstacleAvoidance }) });

export class Kennel extends Simulated {
    out: i32 = 0;
    near = Vec3.zero;
    sees = false;
    calm: ObstacleAvoidanceType = ObstacleAvoidanceType.NoObstacleAvoidance;

    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) {
        Floor.spawn({});
        DogEntity.spawn({ owner: e.player, position: new Vec3(1, 0, 1), agent: { speed: 2, areaMask: 3, avoidancePriority: 0 } });
        Cart.spawn({ agent: { angularSpeed: 360, isStopped: true, destination: new Vec3(2, 0, 3) } });
        Kennel.spawn({});
    }

    /** Another entity's: read, set, told, kept in a variable and in a list. */
    @simulate call() {
        const agents: PurrNavMeshAgent[] = [];
        this.out = 0;
        for (const one of DogEntity.findAll()) {
            const agent = one.agent;
            agents.push(agent);
            if (agent.isStopped || !agent.isOnNavMesh) continue;
            agent.speed *= 1.5;
            agent.areaMask |= 2;
            agent.avoidancePriority = one.dog.enraged ? 0 : 50;
            agent.avoidancePriority += this.out;
            if (one.agent.avoidancePriority < 10) this.calm = agent.obstacleAvoidanceType;
            else agent.obstacleAvoidanceType = this.calm;
            agent.velocity = agent.desiredVelocity;
            if (one.agent.setDestination(this.position)) this.out += 1;
            agent.destination = one.agent.steeringTarget;
            one.agent.resetPath();
        }
        for (const agent of agents) agent.move(Vec3.right);
    }

    /** One made with what's worked out here. */
    @command @withOwnership breed(rank: i32) {
        DogEntity.spawn({ agent: { avoidancePriority: rank, obstacleAvoidanceType: this.calm } });
    }

    /** One's as it's made: set, sent, asked how far it has to go and put elsewhere, by any name it has. */
    @simulate makes() {
        const made = DogEntity.spawn({ position: this.position });
        made.agent.speed = this.out + 1;
        if (made.agent.setDestination(this.near)) made.dog.left = made.agent.remainingDistance;
        const agent = Cart.spawn({ agent: { destination: this.near } }).agent;
        this.sees = agent.pathPending;
        agent.isStopped = true;
        if (agent.warp(Vec3.zero)) this.near = agent.nextPosition;
    }

    @simulate looks() {
        const way = Navigation.findPath(this.position, Vec3.zero);
        const ground = Navigation.nearest(this.position, 1);
        if (ground.found && way.status !== PathStatus.Invalid) this.near = way.corners.length > 1 ? way.corners[1] : ground.point;
        this.sees = !Navigation.raycast(this.position, Vec3.zero).hit;
    }
}
