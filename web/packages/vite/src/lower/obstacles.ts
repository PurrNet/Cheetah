// PurrNavMeshObstacle in simulated TypeScript, on the Navigation package's Obstacle: what each of its members is in the package's
// words, and one that's made. It's read, set and referred to as an agent is (agents.ts).

import type { NavMember, NavPart } from "./agents.js";
import { BOOL, FLOAT, NAV_OBSTACLE_SHAPE, VEC3, type PType } from "./model.js";

const field = (name: string, type: PType): NavMember => ({ type, field: name });

// Unity's has one size, whatever its shape: its `size`, `radius` and `height` say the same three ways, and the package keeps them so
const MEMBERS: Readonly<Record<string, NavMember>> = {
    enabled: field("enabled", BOOL),
    shape: field("shape", NAV_OBSTACLE_SHAPE),
    center: field("center", VEC3),
    size: { type: VEC3, read: "{0}.size", set: "Navigation.SetObstacleSize({0}, {2})", large: true },
    radius: { type: FLOAT, read: "{0}.radius", set: "Navigation.SetObstacleRadius({0}, {2})", large: true },
    height: { type: FLOAT, read: "{0}.height", set: "Navigation.SetObstacleHeight({0}, {2})", large: true },
    carving: field("carves", BOOL),
    carveOnlyStationary: field("onlyStationary", BOOL),
    carvingMoveThreshold: field("moveThreshold", FLOAT),
    carvingTimeToStationary: field("timeToStationary", FLOAT),
    velocity: { type: VEC3, read: "{0}.velocity", why: "The match works out how fast it moves from where its entity goes. Remove this line." },
};

export const OBSTACLE_PART: NavPart = {
    name: "PurrNavMeshObstacle", component: "Navigation.Obstacle", members: MEMBERS,
    options: Object.keys(MEMBERS).filter(name => name !== "velocity"), methods: {}, refused: {}, like: "block(obstacle: PurrNavMeshObstacle)",
};

/** The options that only one with a hole goes by. */
export const CARVING_OPTIONS: readonly string[] = ["carveOnlyStationary", "carvingMoveThreshold", "carvingTimeToStationary"];

/** The functions that make one of a size, as those of the package change one there is (code.ts: obstacleMade). */
export const OBSTACLE_SIZES = {
    size: ["purrObstacleOfSize", "float3", "SetObstacleSize"],
    radius: ["purrObstacleOfRadius", "float", "SetObstacleRadius"],
    height: ["purrObstacleOfHeight", "float", "SetObstacleHeight"],
} as const;

export const OBSTACLE_SUPPORT: Readonly<Record<string, readonly string[]>> = Object.fromEntries(Object.entries(OBSTACLE_SIZES).map(([name, [fn, type, sets]]) => [fn, [
    `Navigation.Obstacle ${fn}(Navigation.Obstacle obstacle, ${type} ${name})`,
    "{",
    "    mut Navigation.Obstacle made = obstacle;",
    `    Navigation.${sets}(made, ${name});`,
    "    return made;",
    "}",
]]));
