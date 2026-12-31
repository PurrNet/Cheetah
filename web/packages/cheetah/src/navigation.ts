// Deterministic navigation meshes (`Navigation.NavMesh`, `PathStatus`) in simulated TypeScript, and the ground of the match,
// which entities are given (`Navigation.setGround`), agents walk (nav-agent.ts), obstacles are in the way on (nav-obstacle.ts) and
// links lead over (nav-link.ts).
// Lowers to packages/navigation (`Navigation.NavMesh`, `Navigation.SetGround`, `Navigation.SetObstacle`, `Navigation.SetLinks`).

import type { EntityHandle, Simulated } from "./authoring.js";
import { ObstacleAvoidanceType as AvoidanceType } from "./avoidance.js";
import type { Geometry } from "./geometry.js";
import type { f32, i32 } from "./math.js";
import { Vec3 } from "./math.js";
import type { PurrNavMeshLinkOptions } from "./nav-link.js";
import type { PurrNavMeshObstacleOptions } from "./nav-obstacle.js";
import { simulatedOnly } from "./simulated-only.js";

/** Result status of a navigation pathfinding query. */
enum NavPathStatus {
    Complete = 0,
    Partial = 1,
    Invalid = 2,
}

export { NavPathStatus as PathStatus };

/** Finds ways over the ground of the match, the same on every machine. */
export namespace Navigation {
    /** Whether a path leads all the way. */
    export import PathStatus = NavPathStatus;
    /** How well an agent goes around the others and what's in the way. */
    export import ObstacleAvoidanceType = AvoidanceType;

    /** Result of `Navigation.findPath(from, to, mask?)` and `NavMesh.findPath`. */
    export class Path {
        /** Whether it leads all the way. */
        readonly status: PathStatus = PathStatus.Invalid;
        /** The points to walk through in straight lines, both ends included. */
        readonly corners: Vec3[] = [];
    }

    /** Result of `Navigation.raycast(from, to, mask?)` and `NavMesh.raycast`. */
    export class Hit {
        /** True when the ray left the walkable surface before reaching `to`. */
        readonly hit: boolean = false;
        /** Where the ray hit the walkable boundary (or `to` if clear). */
        readonly point: Vec3 = Vec3.zero;
    }

    /** Result of `Navigation.nearest(point, mask?)`. */
    export class GroundPoint {
        /** True when the match has ground that `mask` walks. */
        readonly found: boolean = false;
        /** Closest point on it, or the point asked about if there's none. */
        readonly point: Vec3 = Vec3.zero;
    }

    /** Result of `NavMesh.nearest(point, mask?)`. */
    export class NearestPoint {
        /** True when a walkable triangle was found. */
        readonly found: boolean = false;
        /** Triangle index on the NavMesh, or -1 if none. */
        readonly triangle: i32 = -1;
        /** Closest point on the walkable surface. */
        readonly point: Vec3 = Vec3.zero;
    }

    /**
     * Gives an entity the ground that's walked on it, from the next tick on: `navMesh`, in the entity's own space. It moves
     * and turns with the entity and goes when the entity does. Agents (`PurrNavMeshAgent`) and the queries below walk it. A new
     * one replaces it, and an empty one (`new Navigation.NavMesh()`) takes it away. `radius` is that of those who walk it
     * (default `0.5`): by so much the hole of an obstacle is wider than the obstacle, and so far beside the ground a link may
     * end. `step` is how high they step up (default `0.4`), and how far above or below the ground a link may end. Only in
     * simulated code.
     */
    export function setGround(_entity: Simulated | EntityHandle, _navMesh: NavMesh, _radius?: f32, _step?: f32): void {
        throw simulatedOnly("Navigation.setGround(...)");
    }

    /**
     * Puts an obstacle on an entity: `Navigation.setObstacle(this, { size, carving: true })`, with the settings of a
     * `PurrNavMeshObstacle`. One it had is replaced. It moves and turns with the entity and goes when the entity does, and a
     * method that asks for the entity's `PurrNavMeshObstacle` has it. Only in simulated code.
     */
    export function setObstacle(_entity: Simulated | EntityHandle, _obstacle: PurrNavMeshObstacleOptions): void {
        throw simulatedOnly("Navigation.setObstacle(...)");
    }

    /** Takes an entity's obstacle away, and its hole with it. Only in simulated code. */
    export function removeObstacle(_entity: Simulated | EntityHandle): void {
        throw simulatedOnly("Navigation.removeObstacle(...)");
    }

    /**
     * Gives an entity its links: `Navigation.setLinks(this, [{ startPoint, endPoint }, ...])`, each with the settings of a
     * `PurrNavMeshLink`. They replace those it was given before, so an empty list takes them away, and they leave a
     * `PurrNavMeshLink` it has as it is. They move and turn with the entity and go when the entity does. Only in simulated code.
     */
    export function setLinks(_entity: Simulated | EntityHandle, _links: readonly PurrNavMeshLinkOptions[]): void {
        throw simulatedOnly("Navigation.setLinks(...)");
    }

    /** Shortest path over the ground of the match and its links, from the ground nearest `from`. Only in simulated code. */
    export function findPath(_from: Vec3, _to: Vec3, _mask?: i32): Path {
        throw simulatedOnly("Navigation.findPath(...)");
    }

    /** Nearest point of the ground of the match matching `mask` (default -1 = all areas). Only in simulated code. */
    export function nearest(_point: Vec3, _mask?: i32): GroundPoint {
        throw simulatedOnly("Navigation.nearest(...)");
    }

    /** Casts a ray along the ground nearest `from`, toward `to`. Only in simulated code. */
    export function raycast(_from: Vec3, _to: Vec3, _mask?: i32): Hit {
        throw simulatedOnly("Navigation.raycast(...)");
    }

    /** Deterministic triangle navigation mesh (up is +Y, triangles face up). */
    export class NavMesh {
        /** The points of the ground. */
        vertices: Vec3[] = [];
        /** The triangles, as three indices into `vertices` each. */
        indices: i32[] = [];
        /** The area of each triangle, 0 to 31, or empty: then they are all area 0. */
        areas: i32[] = [];
        /** What a meter costs in each area, 1 or more, or empty: then it is 1. */
        costs: f32[] = [];
        /** Whether it is ready to be asked: `build()` or `fromMesh` made it so. */
        readonly built: boolean = false;

        /** Builds a ready-to-query NavMesh from a `Geometry.Mesh` surface. */
        static fromMesh(_mesh: Geometry.Mesh): NavMesh {
            throw simulatedOnly("Navigation.NavMesh.fromMesh");
        }

        /** Number of triangles in the mesh. */
        triangleCount(): i32 {
            return Math.floor(this.indices.length / 3);
        }

        /** Builds triangle adjacency and spatial buckets. Returns false if invalid. */
        build(): boolean {
            throw simulatedOnly("Navigation.NavMesh.build");
        }

        /** Nearest point on a walkable triangle matching `mask` (default -1 = all areas). */
        nearest(_point: Vec3, _mask?: i32): NearestPoint {
            throw simulatedOnly("Navigation.NavMesh.nearest");
        }

        /** Shortest funneled path from `from` to `to` through walkable areas matching `mask`. */
        findPath(_from: Vec3, _to: Vec3, _mask?: i32): Path {
            throw simulatedOnly("Navigation.NavMesh.findPath");
        }

        /** Casts a ray along the walkable surface from `from` to `to`. */
        raycast(_from: Vec3, _to: Vec3, _mask?: i32): Hit {
            throw simulatedOnly("Navigation.NavMesh.raycast");
        }
    }
}
