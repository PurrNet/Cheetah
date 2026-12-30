// PurrNavMeshAgent in simulated TypeScript, on the Navigation package's Agent: what each of its members
// is in the package's words, as compiler/csharp/Lowering/Lowerer.Unity.Agents.cs has them of Unity's names.
//
// A method's own entity's agent is that component, handed to it as a component is. Any other is a reference to the entity
// that has it, `Entity<Navigation.Agent>`, wherever it comes from (`dog.agent`, a variable, a list, a helper's parameter):
// its settings are read through the World and changed in an Edit, and what the package works out of it and where it is, is asked
// in a function of its own (agentReferenced).

import { BOOL, FLOAT, INT, NAV_AVOIDANCE, NAV_PATH_STATUS, VEC3, VOID, purrType, type PType } from "./model.js";

export const AGENT_COMPONENT = "Navigation.Agent";

/** Texts have the agent as {0}, the entity it's on as {1}, and what's given as {2}. */
export interface AgentMember {
    readonly type: PType;
    /** The Agent's field it is, read and set as it. */
    readonly field?: string;
    /** What is read of the Agent, where it's no field. */
    readonly read?: string;
    /** What a set of it is, where it's no field (absent: read-only). */
    readonly set?: string;
    /** The Walker's field it sets, for a spawn, which has no Agent yet. */
    readonly way?: string;
    /** ...or the Agent's own for it, which one that's spawned goes by as it comes. */
    readonly made?: string;
    /** The least and the most a field can be, and how a message says it. What the match works out is kept between the two. */
    readonly range?: { readonly least: number; readonly most: number; readonly said: string };
}

const field = (name: string, type: PType): AgentMember => ({ type, field: name });

export const AGENT_MEMBERS: Readonly<Record<string, AgentMember>> = {
    speed: field("speed", FLOAT),
    angularSpeed: field("angularSpeed", FLOAT),
    acceleration: field("acceleration", FLOAT),
    stoppingDistance: field("stoppingDistance", FLOAT),
    autoBraking: field("autoBraking", BOOL),
    baseOffset: field("baseOffset", FLOAT),
    radius: field("radius", FLOAT),
    height: field("height", FLOAT),
    areaMask: { type: INT, read: "{0}.way.mask", set: "Navigation.SetMask({0}.way, {2})", way: "mask" },
    obstacleAvoidanceType: field("avoidance", NAV_AVOIDANCE),
    avoidancePriority: { ...field("priority", INT), range: { least: 0, most: 99, said: "from 0, which matters most, to 99" } },
    updatePosition: field("updatePosition", BOOL),
    updateRotation: field("updateRotation", BOOL),
    enabled: field("enabled", BOOL),
    isStopped: field("stopped", BOOL),
    velocity: field("velocity", VEC3),
    destination: { type: VEC3, read: "Navigation.Destination({0}, {1})", set: "Navigation.SetDestination({0}, {1}, {2})", made: "sent" },
    nextPosition: { type: VEC3, read: "Navigation.NextPosition({0}, {1})", set: "Navigation.SetPosition({0}, {1}, {2})" },
    desiredVelocity: { type: VEC3, read: "{0}.desired" },
    hasPath: { type: BOOL, read: "{0}.way.route.any" },
    pathPending: { type: BOOL, read: "Navigation.PathPending({0})" },
    pathStatus: { type: NAV_PATH_STATUS, read: "Navigation.StatusOf({0})" },
    remainingDistance: { type: FLOAT, read: "Navigation.Remaining({0})" },
    corners: { type: { k: "list", of: VEC3 }, read: "Navigation.CornersOf({0})" },
    isOnNavMesh: { type: BOOL, read: "Navigation.IsOnGround({0}, {1})" },
    steeringTarget: { type: VEC3, read: "Navigation.SteeringTarget({0}, {1})" },
    pathEndPosition: { type: VEC3, read: "Navigation.PathEnd({0}, {1})" },
};

/** What `new PurrNavMeshAgent({ ... })` takes: its settings, and where it's to go. */
export const AGENT_OPTIONS: readonly string[] = ["speed", "angularSpeed", "acceleration", "stoppingDistance", "autoBraking", "baseOffset", "radius",
    "height", "areaMask", "obstacleAvoidanceType", "avoidancePriority", "updatePosition", "updateRotation", "enabled", "isStopped", "destination"];

/** Its methods, every one of which changes it. */
export const AGENT_METHODS: Readonly<Record<string, { readonly takes?: readonly [string, PType]; readonly gives: PType; readonly call: string }>> = {
    setDestination: { takes: ["target", VEC3], gives: BOOL, call: "Navigation.SetDestination({0}, {1}, {2})" },
    resetPath: { gives: VOID, call: "Navigation.ResetPath({0})" },
    warp: { takes: ["newPosition", VEC3], gives: BOOL, call: "Navigation.Warp({0}, {1}, {2})" },
    move: { takes: ["offset", VEC3], gives: VOID, call: "Navigation.Move({0}, {1}, {2})" },
};

/** Why what Unity's NavMeshAgent has besides is refused, with what to write. */
export const AGENT_REFUSED: Readonly<Record<string, string>> = {
    ...Object.fromEntries(["autoTraverseOffMeshLink", "isOnOffMeshLink", "currentOffMeshLinkData", "nextOffMeshLinkData", "completeOffMeshLink", "activateCurrentOffMeshLink"]
        .map(name => [name, "isn't the match's: agents don't cross NavMesh links. Remove this line."])),
    ...Object.fromEntries(["autoRepath", "isPathStale"].map(name => [name, "isn't needed: its path is always found again when the ground changes. Remove this line."])),
    updateUpAxis: "isn't the match's: its entity always stands upright. Remove this line.",
    navMeshOwner: "isn't the match's. Use isOnNavMesh for whether it stands on ground.",
    agentTypeID: "isn't the match's: every agent walks the ground Navigation.setGround gives. Use areaMask to keep one out of an area.",
    path: "is its corners and its pathStatus: use those. setDestination gives it a path, and resetPath takes it away.",
    setPath: "isn't the match's. Use setDestination, which finds the path in the same tick.",
    calculatePath: "isn't the match's. Use Navigation.findPath(agent.nextPosition, target).",
    raycast: "isn't the match's. Use Navigation.raycast(agent.nextPosition, target).",
    findClosestEdge: "isn't the match's. Use Navigation.raycast(agent.nextPosition, target), which finds the edge on the way to a point.",
    samplePathPosition: "isn't the match's. Use corners, its path's corners in order.",
    setAreaCost: "isn't an agent's: what an area costs is the ground's. Set costs on its Navigation.NavMesh, or keep the agent out with areaMask.",
    getAreaCost: "isn't an agent's: what an area costs is the ground's, in its Navigation.NavMesh's costs.",
};

/** `value`, kept in the member's range. */
export function agentHeld({ range }: AgentMember, value: string): string {
    return range ? `Math.Clamp(${value}, ${range.least}, ${range.most})` : value;
}

export function agentText(text: string, agent: string, entity: string, value = ""): string {
    return text.replaceAll("{0}", agent).replaceAll("{1}", entity).replaceAll("{2}", value);
}

/** The function that asks or changes another entity's agent, and its lines: `text`, of what a member or a method gives. */
export function agentReferenced(name: string, text: string, gives: PType, changes: boolean, takes?: readonly [string, PType]): [string, readonly string[]] {
    const fn = `purrAgent_${name}`, type = purrType(gives);
    if (!changes) {
        return [fn, [
            `${type} ${fn}(World world, Entity<${AGENT_COMPONENT}> entity)`,
            "{",
            `    return ${agentText(text, `world.Get<${AGENT_COMPONENT}>(entity)`, "entity")};`,
            "}",
        ]];
    }
    const said = gives.k !== "void", call = agentText(text, "agent", "entity", "to");
    return [fn, [
        `${type} ${fn}(mut World world, Entity<${AGENT_COMPONENT}> entity${takes ? `, ${purrType(takes[1])} to` : ""})`,
        "{",
        ...said ? [`    mut ${type} said = default;`] : [],
        `    world.Edit<${AGENT_COMPONENT}>(entity, agent)`,
        "    {",
        `        ${said ? "said = " : ""}${call};`,
        "    }",
        ...said ? ["    return said;"] : [],
        "}",
    ]];
}
