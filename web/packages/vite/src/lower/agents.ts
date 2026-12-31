// PurrNavMeshAgent in simulated TypeScript, on the Navigation package's Agent, and what it has in common with what's in its way
// (obstacles.ts) and what leads it over (links.ts): what each member is in the package's words, as
// compiler/csharp/Lowering/Lowerer.Unity.Agents.cs has them of Unity's names.
//
// A method's own entity's agent is that component, handed to it as a component is. Any other is a reference to the entity
// that has it, `Entity<Navigation.Agent>`, wherever it comes from (`dog.agent`, a variable, a list, a helper's parameter):
// its settings are read through the World and changed in an Edit, and what the package works out of it and where it is, is asked
// in a function of its own (navReferenced). An obstacle and a link are the same.

import { LINK_PART } from "./links.js";
import { BOOL, FLOAT, INT, LINK_DATA, NAV_AVOIDANCE, NAV_PATH_STATUS, VEC3, VOID, purrType, type NavKind, type PType } from "./model.js";
import { OBSTACLE_PART } from "./obstacles.js";

/** Texts have the agent, the obstacle or the link as {0}, the entity it's on as {1}, and what's given as {2}. */
export interface NavMember {
    readonly type: PType;
    /** The component's field it is, read and set as it. */
    readonly field?: string;
    /** That field is true where this is false. */
    readonly opposite?: true;
    /** The function of SUPPORT its texts call. */
    readonly support?: string;
    /** What is read of the component, where it's no field. */
    readonly read?: string;
    /** What a set of it is, where it's no field (absent: read-only). */
    readonly set?: string;
    /** The Walker's field it sets, for a spawn, which has no Agent yet. */
    readonly way?: string;
    /** ...or the Agent's own for it, which one that's spawned goes by as it comes. */
    readonly made?: string;
    /** Why it can't be set, where there's more to say than that. */
    readonly why?: string;
    /** It's how large it is: nothing where that isn't above 0. */
    readonly large?: true;
    /** The least and the most a field can be, and how a message says it. What the match works out is kept between the two, or where it's `asGiven` the package says what's wrong with it. */
    readonly range?: { readonly least: number; readonly most: number; readonly said: string; readonly asGiven?: true };
}

export interface NavMethod {
    readonly takes?: readonly [string, PType];
    readonly gives: PType;
    readonly call: string;
    /** It changes nothing of the component itself. */
    readonly reads?: true;
}

/** A component of the package's that an entity has one of, by the name TypeScript has it. */
export interface NavPart {
    readonly name: string;
    readonly component: string;
    readonly members: Readonly<Record<string, NavMember>>;
    /** What `new PurrNavMeshAgent({ ... })` takes. */
    readonly options: readonly string[];
    /** Its methods, every one of which changes the match. */
    readonly methods: Readonly<Record<string, NavMethod>>;
    /** Why what Unity's has besides is refused, with what to write. */
    readonly refused: Readonly<Record<string, string>>;
    /** A method that asks for this entity's own, as a message shows it. */
    readonly like: string;
}

const field = (name: string, type: PType): NavMember => ({ type, field: name });

const AGENT_MEMBERS: Readonly<Record<string, NavMember>> = {
    speed: field("speed", FLOAT),
    angularSpeed: field("angularSpeed", FLOAT),
    acceleration: field("acceleration", FLOAT),
    stoppingDistance: field("stoppingDistance", FLOAT),
    autoBraking: field("autoBraking", BOOL),
    autoRepath: { ...field("way.repaths", BOOL), way: "repaths" },
    autoTraverseOffMeshLink: field("crossesLinks", BOOL),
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
    isPathStale: { type: BOOL, read: "{0}.way.route.stale" },
    pathStatus: { type: NAV_PATH_STATUS, read: "Navigation.StatusOf({0})" },
    remainingDistance: { type: FLOAT, read: "Navigation.Remaining({0})" },
    corners: { type: { k: "list", of: VEC3 }, read: "Navigation.CornersOf({0})" },
    isOnNavMesh: { type: BOOL, read: "Navigation.IsOnGround({0}, {1})" },
    steeringTarget: { type: VEC3, read: "Navigation.SteeringTarget({0}, {1})" },
    pathEndPosition: { type: VEC3, read: "Navigation.PathEnd({0}, {1})" },
    isOnOffMeshLink: { type: BOOL, read: "Navigation.OnLink({0})" },
    currentOffMeshLinkData: { type: LINK_DATA, read: "purrLinkData(Navigation.LinkOf({0}))", support: "purrLinkData" },
    nextOffMeshLinkData: { type: LINK_DATA, read: "purrLinkData(Navigation.NextLink({0}))", support: "purrLinkData" },
};

/** Its settings, and where it's to go. */
const AGENT_OPTIONS: readonly string[] = ["speed", "angularSpeed", "acceleration", "stoppingDistance", "autoBraking", "autoRepath", "autoTraverseOffMeshLink", "baseOffset", "radius",
    "height", "areaMask", "obstacleAvoidanceType", "avoidancePriority", "updatePosition", "updateRotation", "enabled", "isStopped", "destination"];

const AGENT_METHODS: Readonly<Record<string, NavMethod>> = {
    setDestination: { takes: ["target", VEC3], gives: BOOL, call: "Navigation.SetDestination({0}, {1}, {2})" },
    resetPath: { gives: VOID, call: "Navigation.ResetPath({0})" },
    warp: { takes: ["newPosition", VEC3], gives: BOOL, call: "Navigation.Warp({0}, {1}, {2})" },
    move: { takes: ["offset", VEC3], gives: VOID, call: "Navigation.Move({0}, {1}, {2})" },
    completeOffMeshLink: { gives: VOID, call: "Navigation.CompleteLink({0}, {1})" },
    activateCurrentOffMeshLink: { takes: ["activated", BOOL], gives: VOID, call: "Navigation.CloseLink(Navigation.LinkOf({0}), !({2}))", reads: true },
};

const AGENT_REFUSED: Readonly<Record<string, string>> = {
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

export const NAV_PARTS: Readonly<Record<NavKind, NavPart>> = {
    agent: {
        name: "PurrNavMeshAgent", component: "Navigation.Agent", members: AGENT_MEMBERS, options: AGENT_OPTIONS, methods: AGENT_METHODS, refused: AGENT_REFUSED,
        like: "chase(agent: PurrNavMeshAgent)",
    },
    obstacle: OBSTACLE_PART,
    link: LINK_PART,
};

/** Which of the three is called `name`, as ownName has it. */
export function navNamed(name: string | undefined): NavKind | undefined {
    return (Object.keys(NAV_PARTS) as NavKind[]).find(kind => NAV_PARTS[kind].name === name);
}

/** `value`, kept in the member's range. */
export function navHeld({ range }: NavMember, value: string): string {
    return range && !range.asGiven ? `Math.Clamp(${value}, ${range.least}, ${range.most})` : value;
}

export function navText(text: string, part: string, entity: string, value = ""): string {
    return text.replaceAll("{0}", part).replaceAll("{1}", entity).replaceAll("{2}", value);
}

/** The function that asks or changes another entity's agent, obstacle or link, and its lines: `text`, of what a member or a method gives. */
export function navReferenced(kind: NavKind, name: string, text: string, gives: PType, changes: boolean, takes?: readonly [string, PType], reads = false): [string, readonly string[]] {
    const { component } = NAV_PARTS[kind], fn = `purr${component.replace("Navigation.", "")}_${name}`, type = purrType(gives);
    if (reads) {
        return [fn, [
            `${type} ${fn}(mut World world, Entity<${component}> entity${takes ? `, ${purrType(takes[1])} to` : ""})`,
            "{",
            `    ${gives.k === "void" ? "" : "return "}${navText(text, `world.Get<${component}>(entity)`, "entity", "to")};`,
            "}",
        ]];
    }
    if (!changes) {
        return [fn, [
            `${type} ${fn}(World world, Entity<${component}> entity)`,
            "{",
            `    return ${navText(text, `world.Get<${component}>(entity)`, "entity")};`,
            "}",
        ]];
    }
    const said = gives.k !== "void", call = navText(text, kind, "entity", "to");
    return [fn, [
        `${type} ${fn}(mut World world, Entity<${component}> entity${takes ? `, ${purrType(takes[1])} to` : ""})`,
        "{",
        ...said ? [`    mut ${type} said = default;`] : [],
        `    world.Edit<${component}>(entity, ${kind})`,
        "    {",
        `        ${said ? "said = " : ""}${call};`,
        "    }",
        ...said ? ["    return said;"] : [],
        "}",
    ]];
}
