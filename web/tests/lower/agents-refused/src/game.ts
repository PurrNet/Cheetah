import {
    defineEntity, Events, Geometry, Navigation, on, Physics3D, PurrNavMeshAgent, Simulated, simulate, Vec3, view,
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
        agent.avoidancePriority = 50; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: agents walk through each other. Remove this line
        agent.stop(); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshAgent has no method stop. It has setDestination, resetPath, warp, move
        if (agent.agentTypeID > 0) return; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: Use areaMask to keep one out of an area
        agent.hasPath(); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshAgent.hasPath is no method. Read it
        this.goal = agent.warp; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: warp is a method. Call it: agent.warp(newPosition)
        agent.destination += this.goal; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: += only works on numbers
        agent.velocity.x = 2; // expect: PTS0010 PTS0002
        const way = Navigation.path(this.goal, this.goal); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: Navigation has no path. Use setGround, findPath, nearest or raycast
    }

    @simulate twice(a: PurrNavMeshAgent, b: PurrNavMeshAgent) {} // expect: PTS0008 includes: takes PurrNavMeshAgent twice

    @simulate all(agents: PurrNavMeshAgent[]) {} // expect: PTS0004 includes: @simulate can't take agents

    @view show(agent: PurrNavMeshAgent) {
        agent.speed = 3; // expect: PTS0009 includes: speed is read-only here
        agent.setDestination(Vec3.zero); // expect: PTS0007 includes: Call setDestination in @simulate: it changes the agent
    }
}

export class Crate extends Simulated {
    @simulate far(sender: Dog) {
        for (const one of Movable.findAll()) if (one.crate !== this) one.agent.resetPath();
        const made = Movable.spawn({});
        made.agent.speed = 3; // expect: PTS0002 includes: This spawn is queued
        made.agent.setDestination(Vec3.zero); // expect: PTS0002 includes: Send it in Movable.spawn({ agent: { destination: ... } }) instead
        made.agent.isStopped = true; // expect: PTS0002 includes: Set it in Movable.spawn({ agent: { isStopped: ... } }) instead
        made.agent.warp(Vec3.zero); // expect: PTS0002 includes: Call it once Movable is there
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

export class Maker extends Simulated {
    @on(Events.Spawned) make() {
        Wide.spawn({});
        Sent.spawn({});
    }
}
