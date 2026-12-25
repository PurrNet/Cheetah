// Procedural geometry & runtime mesh colliders for simulated TypeScript (packages/geometry, Box3D.MeshCollider).

import type { EntityTarget } from "./authoring.js";
import type { f32, i32 } from "./math.js";
import { Quat, Vec2, Vec3 } from "./math.js";
import { simulatedOnly } from "./simulated-only.js";

export namespace Geometry {
    /** Axis-aligned bounding box of a Geometry.Mesh. */
    export class Bounds {
        readonly min: Vec3 = Vec3.zero;
        readonly max: Vec3 = Vec3.zero;
        readonly empty: boolean = true;

        center(): Vec3 {
            return this.empty ? Vec3.zero : this.min.add(this.max).scale(0.5);
        }

        extents(): Vec3 {
            return this.empty ? Vec3.zero : this.max.sub(this.min).scale(0.5);
        }
    }

    /** Procedural mesh built deterministically in simulated code. */
    export class Mesh {
        vertices: Vec3[] = [];
        normals: Vec3[] = [];
        uvs: Vec2[] = [];
        indices: i32[] = [];

        clear(): void {
            this.vertices = [];
            this.normals = [];
            this.uvs = [];
            this.indices = [];
        }

        addBox(_center: Vec3, _size: Vec3): void { throw simulatedOnly("Geometry.Mesh.addBox"); }
        addGrid(_cellsX: i32, _cellsZ: i32, _size: Vec2, _heights?: f32[] | null): void;
        addGrid(_center: Vec3, _size: Vec2, _cellsX: i32, _cellsZ: i32, _heights?: f32[] | null): void;
        addGrid(..._args: unknown[]): void { throw simulatedOnly("Geometry.Mesh.addGrid"); }
        addSphere(_center: Vec3, _radius: f32, _segments: i32, _rings: i32): void { throw simulatedOnly("Geometry.Mesh.addSphere"); }
        addCylinder(_center: Vec3, _radius: f32, _height: f32, _segments: i32): void { throw simulatedOnly("Geometry.Mesh.addCylinder"); }
        append(_other: Mesh): void { throw simulatedOnly("Geometry.Mesh.append"); }
        weld(_tolerance: f32 = 0): void { throw simulatedOnly("Geometry.Mesh.weld"); }
        recalculateNormals(): void { throw simulatedOnly("Geometry.Mesh.recalculateNormals"); }
        recalculateTangents(): void { throw simulatedOnly("Geometry.Mesh.recalculateTangents"); }
        transform(_offset: Vec3, _rotation: Quat, _scale: Vec3): void { throw simulatedOnly("Geometry.Mesh.transform"); }
        flipWinding(): void { throw simulatedOnly("Geometry.Mesh.flipWinding"); }
        triangleCount(): i32 { return Math.floor(this.indices.length / 3); }
        getBounds(): Bounds { throw simulatedOnly("Geometry.Mesh.getBounds"); }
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
