// The match's agent as the page has it (`dog.agent`, a @view's parameter): a PurrNavMeshAgent whose members are the last
// frame's. How far it has to go and where its path's corners are is worked out as the package's functions do
// (packages/navigation/agent.purr: Remaining, StatusOf, CornersOf, SteeringTarget, Destination). What changes it is the match's
// (nav-agent.ts).

import type { SimulatedHost } from "./authoring.js";
import { ObstacleAvoidanceType } from "./avoidance.js";
import { PurrError } from "./errors.js";
import { Quat, Vec3 } from "./math.js";
import { PurrNavMeshAgent } from "./nav-agent.js";
import { PathStatus } from "./navigation.js";

export const AGENT = "Navigation.Agent";

const OF: unique symbol = Symbol("purr.agent");
interface PageAgent extends PurrNavMeshAgent {
    readonly [OF]: { readonly host: SimulatedHost; readonly entity: object };
}

/** agent.purr's Agent, and walker.purr's Walker and Route in it: the fields read here. Those with a ? are there in a game with obstacles. */
interface Route {
    readonly any: boolean; readonly status: PathStatus; readonly corners: readonly Vec3[]; readonly next: number; readonly goal: Vec3;
    readonly stale: boolean; readonly beyond?: number;
}
interface Walker {
    readonly mask: number; readonly wants: boolean; readonly destination: Vec3; readonly route: Route; readonly placed: boolean;
    readonly at: Vec3; readonly position: Vec3; readonly groundPosition: Vec3; readonly groundRotation: Quat;
    readonly repaths: boolean; readonly out?: boolean; readonly exit?: Vec3;
}
interface Row {
    readonly way: Walker; readonly speed: number; readonly angularSpeed: number; readonly acceleration: number; readonly stoppingDistance: number;
    readonly autoBraking: boolean; readonly baseOffset: number; readonly radius: number; readonly height: number;
    readonly avoidance: ObstacleAvoidanceType; readonly priority: number; readonly updatePosition: boolean; readonly updateRotation: boolean;
    readonly stopped: boolean; readonly enabled: boolean; readonly velocity: Vec3; readonly desired: Vec3;
}

/** The largest f32: how far it is to where no way leads. */
const ENDLESS = Math.fround(3.4028235e38);
const NO_CORNERS: readonly Vec3[] = Object.freeze([]);

function rowOf(agent: PageAgent): Row | undefined {
    const { host, entity } = agent[OF];
    return host.valuesByName(entity, AGENT) as unknown as Row | undefined;
}

/** A point of its ground's space in the world. */
const outOf = (way: Walker, p: Vec3): Vec3 => way.groundRotation.rotate(p).add(way.groundPosition);

/** Its path, where it has one with a corner to walk to. */
const pathOf = ({ route }: Walker): Route | undefined => route.any && route.next >= 0 && route.next < route.corners.length ? route : undefined;

/** Where its entity is. */
const entityAt = (agent: PageAgent): Vec3 => agent[OF].host.positionOf(agent[OF].entity) ?? Vec3.zero;

/** How far above the ground its entity's own place is. */
function lift(agent: PageAgent, row: Row): Vec3 {
    if (row.baseOffset === 0) return Vec3.zero;
    const { host, entity } = agent[OF];
    let scale = 1;
    for (let at: object | null = entity; at; at = host.parentOf(at)) scale *= host.localScaleOf(at)?.y ?? 1;
    return new Vec3(0, row.baseOffset * scale, 0);
}

/** Where it stands on the ground: its entity's feet, before it stands on any. */
const stands = (agent: PageAgent, row: Row): Vec3 => row.way.placed ? row.way.position : entityAt(agent).sub(lift(agent, row));

/** The end of its path, or where it stands. */
function pathEnd(agent: PageAgent, row: Row): Vec3 {
    const path = pathOf(row.way);
    return path ? outOf(row.way, path.corners[path.corners.length - 1]!) : stands(agent, row);
}

function remaining({ way }: Row): number {
    const path = pathOf(way);
    if (!path) return way.placed && !way.wants ? 0 : ENDLESS;
    const from = way.out ? way.exit! : way.at; // (Out of the hole that was cut around it first)
    let left = way.at.distance(from) + path.corners[path.next]!.distance(from) + (path.beyond ?? 0);
    for (let i = path.next + 1; i < path.corners.length; i++) left += path.corners[i]!.sub(path.corners[i - 1]!).length();
    return left;
}

/** Each member as it's read of the row, and what it is where the match has none of its entity any more. */
const READS: Readonly<Record<string, readonly [(row: Row, agent: PageAgent) => unknown, unknown]>> = {
    speed: [row => row.speed, 3.5],
    angularSpeed: [row => row.angularSpeed, 120],
    acceleration: [row => row.acceleration, 8],
    stoppingDistance: [row => row.stoppingDistance, 0],
    autoBraking: [row => row.autoBraking, true],
    autoRepath: [row => row.way.repaths, true],
    baseOffset: [row => row.baseOffset, 0],
    radius: [row => row.radius, 0.5],
    height: [row => row.height, 2],
    areaMask: [row => row.way.mask, -1],
    obstacleAvoidanceType: [row => row.avoidance, ObstacleAvoidanceType.HighQualityObstacleAvoidance],
    avoidancePriority: [row => row.priority, 50],
    updatePosition: [row => row.updatePosition, true],
    updateRotation: [row => row.updateRotation, true],
    enabled: [row => row.enabled, false],
    isStopped: [row => row.stopped, false],
    velocity: [row => row.velocity, Vec3.zero],
    destination: [(row, agent) => {
        const path = pathOf(row.way);
        if (!path) return row.way.wants ? row.way.destination : stands(agent, row);
        return path.status === PathStatus.Complete ? outOf(row.way, path.goal) : pathEnd(agent, row);
    }, Vec3.zero],
    nextPosition: [(row, agent) => row.way.placed ? row.way.position.add(lift(agent, row)) : entityAt(agent), Vec3.zero],
    desiredVelocity: [row => row.desired, Vec3.zero],
    hasPath: [row => row.way.route.any, false],
    pathPending: [({ way }) => way.route.stale && way.repaths, false],
    isPathStale: [row => row.way.route.stale, false],
    pathStatus: [row => row.way.route.any && row.way.placed ? row.way.route.status
        : row.way.placed && !row.way.wants ? PathStatus.Complete : PathStatus.Invalid, PathStatus.Invalid],
    remainingDistance: [remaining, 0],
    corners: [({ way }) => {
        const path = pathOf(way);
        if (!path) return way.placed ? Object.freeze([way.position]) : NO_CORNERS;
        const corners = [way.position];
        for (const corner of path.corners.slice(path.next)) {
            const p = outOf(way, corner);
            if (corners[corners.length - 1]!.sub(p).lengthSq() >= 1e-12) corners.push(p); // (Not the one it stands on)
        }
        return Object.freeze(corners);
    }, NO_CORNERS],
    isOnNavMesh: [row => row.way.placed, false],
    steeringTarget: [(row, agent) => {
        if (row.way.out) return outOf(row.way, row.way.exit!);
        const path = pathOf(row.way);
        return path ? outOf(row.way, path.corners[path.next]!) : stands(agent, row);
    }, Vec3.zero],
    pathEndPosition: [(row, agent) => pathEnd(agent, row), Vec3.zero],
};

/** Said where the page changes one: the match's code alone does. */
const matchs = (what: string): PurrError => new PurrError("PWB0015", `The page can't ${what}: the agent is the match's. ` +
    "Change it in a @simulate or @command method that asks for the PurrNavMeshAgent, and call that command from here.");

const PAGE_AGENT = Object.create(PurrNavMeshAgent.prototype, {
    ...Object.fromEntries(Object.entries(READS).map(([name, [read, without]]) => [name, {
        enumerable: true,
        get(this: PageAgent) {
            const row = rowOf(this);
            return row ? read(row, this) : without;
        },
        set() { throw matchs(`set agent.${name}`); },
    }])),
    ...Object.fromEntries(["setDestination", "resetPath", "warp", "move"].map(name => [name, {
        value() { throw matchs(`call agent.${name}(...)`); },
    }])),
}) as PageAgent;

const agents = new WeakMap<object, PageAgent>();

/** An entity's PurrNavMeshAgent, the same object for as long as it's there; undefined where it has none. */
export function agentView(host: SimulatedHost, entity: object): PurrNavMeshAgent | undefined {
    if (host.componentField(entity, AGENT, "speed") === undefined) return undefined;
    let agent = agents.get(entity);
    if (!agent || agent[OF].host !== host) {
        agents.set(entity, agent = Object.create(PAGE_AGENT, { [OF]: { value: { host, entity } } }) as PageAgent);
    }
    return agent;
}
