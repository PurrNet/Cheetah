// The match's obstacle as the page has it (`door.obstacle`, a @view's parameter): a PurrNavMeshObstacle whose members are the last
// frame's. What changes it is the match's (nav-obstacle.ts).

import type { SimulatedHost } from "./authoring.js";
import { PurrError } from "./errors.js";
import { Vec3 } from "./math.js";
import { NavMeshObstacleShape, PurrNavMeshObstacle } from "./nav-obstacle.js";

export const OBSTACLE = "Navigation.Obstacle";

const OF: unique symbol = Symbol("purr.obstacle");
interface PageObstacle extends PurrNavMeshObstacle {
    readonly [OF]: { readonly host: SimulatedHost; readonly entity: object };
}

/** obstacle.purr's Obstacle: the fields read here. */
interface Row {
    readonly enabled: boolean; readonly shape: NavMeshObstacleShape; readonly center: Vec3; readonly size: Vec3; readonly radius: number;
    readonly height: number; readonly carves: boolean; readonly onlyStationary: boolean; readonly moveThreshold: number;
    readonly timeToStationary: number; readonly velocity: Vec3;
}

/** Each member as it's read of the row, and what it is where the match has none of its entity any more. */
const READS: Readonly<Record<string, readonly [(row: Row) => unknown, unknown]>> = {
    enabled: [row => row.enabled, false],
    shape: [row => row.shape, NavMeshObstacleShape.Box],
    center: [row => row.center, Vec3.zero],
    size: [row => row.size, Vec3.one],
    radius: [row => row.radius, 0.5],
    height: [row => row.height, 1],
    carving: [row => row.carves, false],
    carveOnlyStationary: [row => row.onlyStationary, true],
    carvingMoveThreshold: [row => row.moveThreshold, 0.1],
    carvingTimeToStationary: [row => row.timeToStationary, 0.5],
    velocity: [row => row.velocity, Vec3.zero],
};

const PAGE_OBSTACLE = Object.create(PurrNavMeshObstacle.prototype, Object.fromEntries(Object.entries(READS).map(([name, [read, without]]) => [name, {
    enumerable: true,
    get(this: PageObstacle) {
        const { host, entity } = this[OF], row = host.valuesByName(entity, OBSTACLE) as unknown as Row | undefined;
        return row ? read(row) : without;
    },
    set() {
        throw new PurrError("PWB0015", `The page can't set obstacle.${name}: the obstacle is the match's. ` + (name === "velocity"
            ? "The match works out how fast it moves from where its entity goes."
            : "Change it in a @simulate or @command method that asks for the PurrNavMeshObstacle, and call that command from here."));
    },
}]))) as PageObstacle;

const obstacles = new WeakMap<object, PageObstacle>();

/** An entity's PurrNavMeshObstacle, the same object for as long as it's there; undefined where it has none. */
export function obstacleView(host: SimulatedHost, entity: object): PurrNavMeshObstacle | undefined {
    if (host.componentField(entity, OBSTACLE, "enabled") === undefined) return undefined;
    let obstacle = obstacles.get(entity);
    if (!obstacle || obstacle[OF].host !== host) {
        obstacles.set(entity, obstacle = Object.create(PAGE_OBSTACLE, { [OF]: { value: { host, entity } } }) as PageObstacle);
    }
    return obstacle;
}
