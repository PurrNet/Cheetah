// The one mesh `sim.instances` draws a kind of entity with: the page's own, by Babylon.js's thin instances, with room made
// as the match has more of them. Where each instance is comes from @purrnet/cheetah/binding (ModelSimulation.instanced).

import "@babylonjs/core/Meshes/thinInstanceMesh.js"; // Gives Mesh its thinInstance methods
import { VertexBuffer } from "@babylonjs/core/Buffers/buffer.js";
import { Matrix, Quaternion, Vector3 } from "@babylonjs/core/Maths/math.vector.js";
import { Mesh } from "@babylonjs/core/Meshes/mesh.js";
import type { TransformNode } from "@babylonjs/core/Meshes/transformNode.js";
import { described, PurrError, type InstanceBounds, type ModelInstances } from "@purrnet/cheetah/binding";

/** Room for these many at first: twice as many each time it's full. */
const ROOM = 64;

export class ThinInstances implements ModelInstances<TransformNode> {
    matrices = new Float32Array(ROOM * 16);
    private count = 0;
    /**
     * With no instance, Babylon.js draws the mesh itself, and a ray hits it. So the first is then one of no size, and this is
     * what the match had there. With any, this is the one of no size.
     */
    private readonly aside = new Float32Array(16);
    private readonly min = new Vector3();
    private readonly max = new Vector3();
    private readonly stopHearing: () => void;

    constructor(name: string, readonly object: Mesh) {
        checkDrawn(name, object);
        this.matrices[15] = 1;
        object.makeGeometryUnique(); // It holds the instances' buffers, and a clone's is its original's
        object.isVisible = true; // Also one the page hid, as what it copies from
        object.setEnabled(true);
        object.thinInstanceEnablePicking = true;
        object.doNotSyncBoundingInfo = true; // Kept right by `moved`, with no pass over the matrices
        this.give();
        object.thinInstanceRefreshBoundingInfo(true); // Has it know the mesh's own box from the instances'
        // A browser that takes the GPU away gives it back with nothing in it, and Babylon.js keeps no copy of what is sent in parts
        const { onContextRestoredObservable } = object.getEngine(), restored = onContextRestoredObservable.add(() => this.give());
        this.stopHearing = () => { onContextRestoredObservable.remove(restored); };
    }

    show(count: number): void {
        const was = this.count;
        this.count = count;
        if (!was !== !count) this.swap();
        const room = this.matrices.length / 16;
        if (count > room) {
            const matrices = new Float32Array(Math.max(count, room * 2) * 16);
            matrices.set(this.matrices);
            this.matrices = matrices;
            this.give();
        } else if (count !== was) {
            this.object.thinInstanceCount = Math.max(count, 1);
            this.send(0, !was !== !count ? 1 : 0);
        }
        this.growOwn();
    }

    /** Puts the first matrix aside for the one there, as the last instance goes or the first one comes. */
    private swap(): void {
        const { aside, matrices } = this;
        for (let i = 0; i < 16; i++) {
            const kept = aside[i]!;
            aside[i] = matrices[i]!;
            matrices[i] = kept;
        }
    }

    /** Gives the mesh the matrices, all of them, in a GPU buffer made for them. */
    private give(): void {
        const mesh = this.object;
        if (mesh.isDisposed()) return; // By the page
        mesh.thinInstanceSetBuffer("matrix", this.matrices, 16, false);
        mesh.thinInstanceCount = Math.max(this.count, 1);
        // What a motion blur compares them with is as large as they were. Babylon.js makes it again as it next draws
        if (!mesh.isVerticesDataPresent("previousWorld0")) return;
        mesh.thinInstanceSetBuffer("previousMatrix", null);
        for (let i = 0; i < 4; i++) mesh.removeVerticesData(`previousWorld${i}`);
    }

    /** Sends the GPU the matrices from `first` to before `end`, which may be none where only how many there are changed. */
    private send(first: number, end: number): void {
        const mesh = this.object;
        if (end > first) mesh.thinInstancePartialBufferUpdate("matrix", this.matrices.subarray(first * 16, end * 16), first * 16);
        mesh._thinInstanceDataStorage.worldMatrices = null; // Copies made as last asked for, which 9.0 casts rays by
    }

    /** What the page gives each instance (`thinInstanceRegisterAttribute`) has room for them all: a draw past its end draws nothing. */
    private growOwn(): void {
        const mesh = this.object, own = mesh._userThinInstanceBuffersStorage;
        if (!own || mesh.isDisposed()) return;
        for (const kind in own.data) {
            const data = own.data[kind]!, stride = own.strides[kind]!;
            if (data.length >= this.count * stride) continue;
            const larger = new Float32Array(this.matrices.length / 16 * stride);
            if (kind === VertexBuffer.ColorInstanceKind) larger.fill(1); // The mesh's own color, until the page gives it one
            larger.set(data);
            mesh.thinInstanceSetBuffer(kind, larger, stride, false);
        }
    }

    moved(first: number, end: number, { min, max, scale }: InstanceBounds): void {
        const mesh = this.object;
        if (mesh.isDisposed()) return;
        if (end > first) this.send(first, end);
        // What Babylon.js culls and casts rays by, which it would otherwise work out of every matrix
        if (min[0]! > max[0]!) {
            this.min.setAll(0);
            this.max.setAll(0);
        } else {
            const { center, radius } = mesh.getRawBoundingInfo().boundingSphere, around = (center.length() + radius) * scale;
            this.min.set(min[0]! - around, min[1]! - around, min[2]! - around);
            this.max.set(max[0]! + around, max[1]! + around, max[2]! + around);
        }
        mesh.getBoundingInfo().reConstruct(this.min, this.max);
    }

    settle(): void {
        const { position, rotationQuaternion, rotation, scaling } = this.object;
        if (position.x || position.y || position.z) position.setAll(0);
        if (rotationQuaternion && !rotationQuaternion.equals(STRAIGHT)) rotationQuaternion.copyFrom(STRAIGHT);
        if (rotation.x || rotation.y || rotation.z) rotation.setAll(0);
        if (scaling.x !== 1 || scaling.y !== 1 || scaling.z !== 1) scaling.setAll(1);
    }

    /** The mesh goes with the match, as a model does. Its materials and textures stay: other models may have them too. */
    dispose(): void {
        this.stopHearing();
        this.object.dispose();
    }
}

const STRAIGHT = Quaternion.Identity();

function checkDrawn(name: string, mesh: unknown): void {
    const asking = `instances(${name}, mesh)`;
    const refuse = (said: string): never => { throw new PurrError("PWB0011", `${asking} ${said}`); };
    if (!(mesh instanceof Mesh)) {
        const source = (mesh as { sourceMesh?: unknown } | null | undefined)?.sourceMesh;
        refuse(`needs a Babylon.js Mesh, not ${described(mesh)}. ` + (typeof mesh === "function"
            ? "Every instance is drawn with the same one, so pass it and not a function that makes it."
            : source instanceof Mesh ? "Pass a mesh of its own: instance.sourceMesh.clone()."
            : (mesh as Partial<TransformNode> | null | undefined)?.getChildMeshes ? mergeOf("node.getChildMeshes()")
            : `Like \`sim.instances(${name}, MeshBuilder.CreateBox("${name}", {}, scene))\`.`));
        return;
    }
    const shown = `"${mesh.name}"`;
    if (mesh.isDisposed()) refuse(`was given ${shown}, which is disposed, as a match that closes does with its meshes. Make another.`);
    if (mesh.getChildMeshes().length) {
        refuse(`was given ${shown}, which has other meshes in it, and only one is drawn for them all. ` + mergeOf("[mesh, ...mesh.getChildMeshes()]"));
    }
    if (!mesh.getTotalVertices()) refuse(`was given ${shown}, which has nothing to draw: no vertices. Pass a mesh that has, once it has loaded.`);
    if (mesh.hasThinInstances) {
        refuse(`was given ${shown}, which has thin instances already: another call's, or the page's. Pass a mesh of its own: mesh.clone().`);
    }
    if (mesh.hasInstances) {
        refuse(`was given ${shown}, which other meshes are instances of (createInstance), and Babylon.js would draw none of those. ` +
            "Pass a mesh of its own: mesh.clone().");
    }
    if (mesh.billboardMode) {
        refuse(`was given ${shown}, whose billboardMode turns it to the camera, and that would turn them all as one. Show them with sim.models(${name}, ...).`);
    }
    const { m } = mesh.computeWorldMatrix(true), none = Matrix.IdentityReadOnly.m;
    for (let i = 0; i < 16; i++) {
        if (Math.abs(m[i]! - none[i]!) <= 1e-5) continue;
        refuse(`was given ${shown}, which has a position, rotation or scale of its own, and the match says where each ${name} is. ` +
            "Take it out, or make it the mesh's own shape first: mesh.setParent(null); mesh.bakeCurrentTransformIntoVertices();");
    }
}

const mergeOf = (parts: string) => "Make one mesh of them, with their materials: " +
    `Mesh.MergeMeshes(${parts}.filter(part => part.getTotalVertices() > 0) as Mesh[], true, true, undefined, false, true).`;
