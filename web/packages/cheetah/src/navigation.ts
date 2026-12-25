// Deterministic navigation mesh (`Navigation.NavMesh`, `PathStatus`) in simulated TypeScript.
// Lowers to packages/navigation (`Navigation.NavMesh`, `Navigation.PathStatus`).

import type { Geometry } from "./geometry.js";
import type { f32, i32 } from "./math.js";
import { Vec3 } from "./math.js";
import { simulatedOnly } from "./simulated-only.js";

/** Result status of a navigation pathfinding query. */
enum NavPathStatus {
    Complete = 0,
    Partial = 1,
    Invalid = 2,
}

export { NavPathStatus as PathStatus };

export namespace Navigation {
    export import PathStatus = NavPathStatus;

    /** Result of `NavMesh.findPath(from, to, mask?)`. */
    export class Path {
        readonly status: PathStatus = PathStatus.Invalid;
        readonly corners: Vec3[] = [];
    }

    /** Result of `NavMesh.raycast(from, to, mask?)`. */
    export class Hit {
        /** True when the ray left the walkable surface before reaching `to`. */
        readonly hit: boolean = false;
        /** Where the ray hit the walkable boundary (or `to` if clear). */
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

    /** Deterministic triangle navigation mesh (up is +Y, triangles face up). */
    export class NavMesh {
        vertices: Vec3[] = [];
        indices: i32[] = [];
        areas: i32[] = [];
        costs: f32[] = [];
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
