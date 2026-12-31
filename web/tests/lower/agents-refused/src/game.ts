import {
    defineEntity, Events, Geometry, Navigation, ObstacleAvoidanceType, on, Physics3D, PurrNavMeshAgent, Simulated, simulate, Vec3, view,
} from "@purrnet/cheetah";

export class Floor extends Simulated {
    @on(Events.Spawned) lay() { Navigation.setGround(this, Navigation.NavMesh.fromMesh(new Geometry.Mesh())); }
}

export class Dog extends Simulated {
    agent: PurrNavMeshAgent | null = null; // expect: PTS0001 includes: agent can't keep an agent
    goal = Vec3.zero;

    @simulate chase(agent: PurrNavMeshAgent) {
        agent.remainingDistance = 2; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshAgent.remainingDistance is read-only
        agent.setPath(this.goal); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: Use setDestination, which finds the path in the same tick
        agent.avoidancePriority = 120; // expect: PTS0002 includes: PurrNavMeshAgent.avoidancePriority goes from 0, which matters most, to 99, and this is 120. Use 99
        agent.avoidancePriority = this.goal.y > 1 ? 50 : LAST; // expect: PTS0002 includes: and this is 100. Use 99
        agent.avoidancePriority = this.goal.y; // expect: PTS0005 includes: Use Math.trunc(this.goal.y)
        agent.obstacleAvoidanceType = ObstacleAvoidanceType.High; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: ObstacleAvoidanceType has no High. Use NoObstacleAvoidance, LowQualityObstacleAvoidance, MedQualityObstacleAvoidance, GoodQualityObstacleAvoidance or HighQ
        agent.obstacleAvoidanceType = "high"; // expect: PTS0010 PTS0001 // expect: PTS0001 includes: Expected one of ObstacleAvoidanceType's names (NoObstacleAvoidance, LowQ
        switch (agent.obstacleAvoidanceType) {
            case agent.obstacleAvoidanceType: break; // expect: PTS0002 includes: A case must be one of ObstacleAvoidanceType's names
        }
        agent.stop(); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshAgent has no method stop. It has setDestination, resetPath, warp, move, completeOffMeshLink, activateCurrentOffMeshLink
        if (agent.agentTypeID > 0) return; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: Use areaMask to keep one out of an area
        agent.hasPath(); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshAgent.hasPath is no method. Read it
        this.goal = agent.warp; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: warp is a method. Call it: agent.warp(newPosition)
        agent.destination += this.goal; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: += only works on numbers
        agent.velocity.x = 2; // expect: PTS0010 PTS0002
        const way = Navigation.path(this.goal, this.goal); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: Navigation has no path. Use setGround, setObstacle, removeObstacle, setLinks, findPath, nearest or raycast
        Navigation.removeObstacle(this); // expect: PTS0004 includes: Navigation.removeObstacle takes nothing away: nothing in the match has an obstacle
    }

    @simulate twice(a: PurrNavMeshAgent, b: PurrNavMeshAgent) {} // expect: PTS0008 includes: takes PurrNavMeshAgent twice

    @simulate all(agents: PurrNavMeshAgent[]) {} // expect: PTS0004 includes: @simulate can't take agents

    @view show(agent: PurrNavMeshAgent) {
        agent.speed = 3; // expect: PTS0009 includes: speed is read-only here
        agent.setDestination(Vec3.zero); // expect: PTS0007 includes: Call setDestination in @simulate: it changes the agent
    }
}

const LAST = 99 + 1;

export class Crate extends Simulated {
    @simulate far(sender: Dog) {
        for (const one of Movable.findAll()) if (one.crate !== this) one.agent.resetPath();
        const made = Movable.spawn({});
        made.agent.remainingDistance = 2; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshAgent.remainingDistance is read-only
        made.agent.avoidancePriority = -1; // expect: PTS0002 includes: and this is -1. Use 0
        Movable.spawn({ agent: { avoidancePriority: -1 } }); // expect: PTS0002 includes: and this is -1. Use 0
        Movable.spawn({ agent: { obstacleAvoidanceType: 7 } }); // expect: PTS0010 PTS0001
        Movable.spawn({ body: { type: "dynamic" } }); // expect: PTS0004 includes: is a dynamic Body, which the physics moves
        Movable.spawn({ body: { type: "dynamic" }, agent: { updatePosition: false } });
    }
}

export const Movable = defineEntity({ crate: Crate, body: new Physics3D.Body({ type: "kinematic" }), agent: new PurrNavMeshAgent() });
export const Falls = defineEntity({
    crate: Crate, body: new Physics3D.Body(),
    agent: new PurrNavMeshAgent(), // expect: PTS0004 includes: Give the Body type: "kinematic", or give the agent updatePosition: false
});
export const Pushed = defineEntity({ crate: Crate, body: new Physics3D.Body(), agent: new PurrNavMeshAgent({ updatePosition: false }) });
export const Two = defineEntity({
    crate: Crate, agent: new PurrNavMeshAgent(),
    second: new PurrNavMeshAgent(), // expect: PTS0008 includes: can only have one PurrNavMeshAgent
});
export const Wide = defineEntity({ dog: Dog, agent: new PurrNavMeshAgent({ width: 2 }) }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshAgent has no option width. It has speed
export const Sent = defineEntity({ dog: Dog, agent: new PurrNavMeshAgent({ velocity: Vec3.zero }) }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: Set it in a method that asks for the agent
export const Last = defineEntity({ dog: Dog, agent: new PurrNavMeshAgent({ avoidancePriority: LAST }) }); // expect: PTS0002 includes: and this is 100. Use 99

export class Maker extends Simulated {
    @on(Events.Spawned) make() {
        Wide.spawn({});
        Sent.spawn({});
        Last.spawn({});
    }
}
