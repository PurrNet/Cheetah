// The one object `sim.instances` draws a kind of entity with: Three.js's InstancedMesh, with room made as the match has more
// of them. Where each instance is comes from @purrnet/cheetah/binding (ModelSimulation.instanced).

import { DynamicDrawUsage, InstancedBufferAttribute, InstancedMesh, Sphere, Vector3, type BufferGeometry, type Material, type Object3D } from "three";
import { described, PurrError, type InstanceBounds, type ModelInstances } from "@purrnet/cheetah/binding";
import { heardByOlderRenderers } from "./older_three.js";

/** Room for these many at first: twice as many each time it's full. */
const ROOM = 64;

export class InstancedModels implements ModelInstances<Object3D> {
    readonly object: InstancedMesh;
    private readonly sphere = new Sphere();
    /** The object's `instanceColor`. */
    private colors: InstancedBufferAttribute | null = null;

    constructor(name: string, geometry: BufferGeometry, material: Material | Material[]) {
        checkDrawn(name, geometry, material);
        this.object = new InstancedMesh(geometry, material, ROOM);
        this.object.count = 0;
        this.object.instanceMatrix.setUsage(DynamicDrawUsage);
        this.object.boundingSphere = this.sphere.makeEmpty();
        heardByOlderRenderers(this.object);
        // WebGPURenderer draws an object as it was when it first did, and never sees the colors a page gives one later
        Object.defineProperty(this.object, "instanceColor", {
            enumerable: true, configurable: true, get: () => this.colors,
            set: (given: InstancedBufferAttribute | null) => {
                if (given === this.colors) return;
                this.release();
                this.colors = given;
            },
        });
    }

    get matrices(): Float32Array { return this.object.instanceMatrix.array as Float32Array; }

    show(count: number): void {
        const room = this.object.instanceMatrix.count;
        if (count > room) this.grow(Math.max(count, room * 2));
        this.object.count = count;
    }

    private grow(room: number): void {
        const mesh = this.object, { colors } = this;
        this.release();
        const matrices = new Float32Array(room * 16);
        matrices.set(mesh.instanceMatrix.array);
        mesh.instanceMatrix = new InstancedBufferAttribute(matrices, 16).setUsage(DynamicDrawUsage);
        if (!colors) return;
        const { itemSize } = colors, larger = new Float32Array(room * itemSize).fill(1);
        larger.set(colors.array);
        this.colors = new InstancedBufferAttribute(larger, itemSize).setUsage(colors.usage);
    }

    /** The renderers let go of what they made of the object, and make it again as they next draw it. */
    private release(): void {
        const mesh = this.object, { morphTexture } = mesh; // Disposed with the rest, and the page's
        mesh.morphTexture = null;
        mesh.dispose();
        mesh.morphTexture = morphTexture;
    }

    moved(first: number, end: number, { min, max, scale }: InstanceBounds): void {
        const mesh = this.object, attribute = mesh.instanceMatrix;
        if (end > first) {
            // One range, with what the last frames wrote and no renderer has drawn yet: a renderer that draws clears it
            for (const range of attribute.updateRanges) {
                first = Math.min(first, range.start / 16);
                end = Math.max(end, (range.start + range.count) / 16);
            }
            attribute.clearUpdateRanges();
            attribute.addUpdateRange(first * 16, (end - first) * 16);
            attribute.needsUpdate = true;
        }
        // What Three.js culls and casts rays by, which it would otherwise work out of every matrix
        mesh.boundingBox = null;
        mesh.boundingSphere = this.sphere;
        if (min[0]! > max[0]!) {
            this.sphere.makeEmpty();
            return;
        }
        if (!mesh.geometry.boundingSphere) mesh.geometry.computeBoundingSphere();
        const { center, radius } = mesh.geometry.boundingSphere!;
        this.sphere.center.set((min[0]! + max[0]!) / 2, (min[1]! + max[1]!) / 2, (min[2]! + max[2]!) / 2);
        this.sphere.radius = Math.hypot(max[0]! - min[0]!, max[1]! - min[1]!, max[2]! - min[2]!) / 2 + (center.length() + radius) * scale;
    }

    settle(): void {
        const { position, quaternion, scale } = this.object;
        if (!position.equals(NONE)) position.set(0, 0, 0);
        if (quaternion.x || quaternion.y || quaternion.z || quaternion.w !== 1) quaternion.set(0, 0, 0, 1);
        if (!scale.equals(ONE)) scale.set(1, 1, 1);
    }

    dispose(): void { this.object.dispose(); }
}

const NONE = new Vector3(), ONE = new Vector3(1, 1, 1);

/** By Three.js's own marks: in its older versions what three/webgpu exports is a class of another copy. */
function checkDrawn(name: string, geometry: unknown, material: unknown): void {
    const asking = `instances(${name}, geometry, material)`;
    if (!(geometry as Partial<BufferGeometry> | null | undefined)?.isBufferGeometry) {
        const mesh = (geometry as { isMesh?: boolean } | null | undefined)?.isMesh;
        throw new PurrError("PWB0011", `${asking} needs a Three.js BufferGeometry, not ${described(geometry)}. ` + (mesh
            ? "Pass the mesh's parts: mesh.geometry, mesh.material."
            : typeof geometry === "function" ? "Every instance is drawn with the same one, so pass it and not a function that makes it."
            : `Like \`sim.instances(${name}, new BoxGeometry(), new MeshStandardMaterial())\`.`));
    }
    const materials: unknown[] = Array.isArray(material) ? material : [material];
    const wrong = materials.find(one => !(one as Partial<Material> | null | undefined)?.isMaterial);
    if (wrong !== undefined || !materials.length || material === undefined) {
        throw new PurrError("PWB0011", `${asking} needs a Three.js Material, or an array of them for the geometry's groups, not ${described(Array.isArray(material) ? wrong : material)}`);
    }
}
