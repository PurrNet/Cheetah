// Procedural geometry & runtime mesh colliders for simulated TypeScript (packages/geometry, Box3D.MeshCollider).

import type { EntityTarget } from "./authoring.js";
import type { f32, i32 } from "./math.js";
import { Quat, Vec2, Vec3 } from "./math.js";
import { simulatedOnly } from "./simulated-only.js";

/** Builds meshes in simulated code, the same on every machine. */
export namespace Geometry {
    /** Axis-aligned bounding box of a Geometry.Mesh. */
    export class Bounds {
        /** Its lowest corner. */
        readonly min: Vec3 = Vec3.zero;
        /** Its highest corner. */
        readonly max: Vec3 = Vec3.zero;
        /** Whether there was nothing to put a box around. */
        readonly empty: boolean = true;

        /** The middle of the box, or zero if it's empty. */
        center(): Vec3 {
            return this.empty ? Vec3.zero : this.min.add(this.max).scale(0.5);
        }

        /** Half of the box's size, or zero if it's empty. */
        extents(): Vec3 {
            return this.empty ? Vec3.zero : this.max.sub(this.min).scale(0.5);
        }
    }

    /** Procedural mesh built deterministically in simulated code. */
    export class Mesh {
        /** The points of the mesh. */
        vertices: Vec3[] = [];
        /** The way each vertex faces: one for each vertex, or empty. */
        normals: Vec3[] = [];
        /** Where each vertex is in the texture: one for each vertex, or empty. */
        uvs: Vec2[] = [];
        /** The triangles, as three indices into `vertices` each. */
        indices: i32[] = [];

        /** Removes everything from the mesh. */
        clear(): void {
            this.vertices = [];
            this.normals = [];
            this.uvs = [];
            this.indices = [];
        }

        /** Adds a box around a center, with hard edges. Only in simulated code. */
        addBox(_center: Vec3, _size: Vec3): void { throw simulatedOnly("Geometry.Mesh.addBox"); }
        /**
         * Adds flat ground, cut into squares each way. Heights raise its points, one for each corner: row by row along
         * x, then the next z. Only in simulated code.
         */
        addGrid(_cellsX: i32, _cellsZ: i32, _size: Vec2, _heights?: f32[] | null): void;
        addGrid(_center: Vec3, _size: Vec2, _cellsX: i32, _cellsZ: i32, _heights?: f32[] | null): void;
        addGrid(..._args: unknown[]): void { throw simulatedOnly("Geometry.Mesh.addGrid"); }
        /**
         * Adds a sphere, with segments around it (3 or more) and rings from top to bottom (2 or more). Only in
         * simulated code.
         */
        addSphere(_center: Vec3, _radius: f32, _segments: i32, _rings: i32): void { throw simulatedOnly("Geometry.Mesh.addSphere"); }
        /**
         * Adds an upright cylinder with both ends closed, with 3 to 1,024 segments around it. Only in simulated code.
         */
        addCylinder(_center: Vec3, _radius: f32, _height: f32, _segments: i32): void { throw simulatedOnly("Geometry.Mesh.addCylinder"); }
        /** Adds another mesh's vertices and triangles to this one. Only in simulated code. */
        append(_other: Mesh): void { throw simulatedOnly("Geometry.Mesh.append"); }
        /**
         * Makes vertices that are closer than the tolerance into one, if their normals and UVs are the same too. Only
         * in simulated code.
         */
        weld(_tolerance: f32 = 0): void { throw simulatedOnly("Geometry.Mesh.weld"); }
        /**
         * Works out each vertex's normal from its triangles. Vertices that weren't welded keep a hard edge. Only in
         * simulated code.
         */
        recalculateNormals(): void { throw simulatedOnly("Geometry.Mesh.recalculateNormals"); }
        /**
         * Works out each vertex's tangent from its UV and normal. Nothing changes if either is missing. Only in
         * simulated code.
         */
        recalculateTangents(): void { throw simulatedOnly("Geometry.Mesh.recalculateTangents"); }
        /** Scales every vertex, then turns it, then moves it. Only in simulated code. */
        transform(_offset: Vec3, _rotation: Quat, _scale: Vec3): void { throw simulatedOnly("Geometry.Mesh.transform"); }
        /** Turns every triangle and normal over, so the front becomes the back. Only in simulated code. */
        flipWinding(): void { throw simulatedOnly("Geometry.Mesh.flipWinding"); }
        /** How many triangles the mesh has. */
        triangleCount(): i32 { return Math.floor(this.indices.length / 3); }
        /** The smallest box around every vertex. Only in simulated code. */
        getBounds(): Bounds { throw simulatedOnly("Geometry.Mesh.getBounds"); }
        /**
         * Whether the mesh is whole: every index is a vertex's, every point is a real number, and each list has one
         * value for each vertex or is empty. Only in simulated code.
         */
        valid(): boolean { throw simulatedOnly("Geometry.Mesh.valid"); }
    }
}

/** Runtime procedural 3D triangle mesh collider (Box3D.MeshCollider) in simulated code. */
export const PurrMeshCollider = {
    set(_target: EntityTarget, _meshOrVertices: Geometry.Mesh | Vec3[], _indices?: i32[]): void {
        throw simulatedOnly("PurrMeshCollider.set");
    },
    clear(_target: EntityTarget): void {
        throw simulatedOnly("PurrMeshCollider.clear");
    },
} as const;
