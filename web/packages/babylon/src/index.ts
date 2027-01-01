// @purrnet/babylon: a PurrNet Cheetah game shown with Babylon.js. Which entity has which model,
// its parents and its place each frame are @purrnet/cheetah/binding's ModelSimulation, the same for every renderer. What's
// here is Babylon.js's own: its nodes, its scene and the scene's end, and its camera. The match is right-handed, as glTF
// is, and so must the scene be: nothing is mirrored then, neither here nor in what the page places itself.
//
//   scene.useRightHandedSystem = true;
//   const sim = await Simulation.load(game, { scene });
//   sim.models(Runner, () => MeshBuilder.CreateCapsule("runner", {}, scene));
//   engine.runRenderLoop(() => { sim.frame(); scene.render(); });

import type { Camera } from "@babylonjs/core/Cameras/camera.js";
import { Matrix, Quaternion } from "@babylonjs/core/Maths/math.vector.js";
import type { Mesh } from "@babylonjs/core/Meshes/mesh.js";
import { TransformNode } from "@babylonjs/core/Meshes/transformNode.js";
import type { Scene } from "@babylonjs/core/scene.js";
import {
    Simulation as Core, type Component, type DefinedEntity, type Entity, type EntityDefinition, type Game, type LoadOptions, type Simulated,
} from "@purrnet/cheetah";
import { described, inMeters, ModelSimulation, PurrError, type PurrPage, type Schema, type Shows } from "@purrnet/cheetah/binding";
import { ThinInstances } from "./instances.js";

/** Options for `Simulation.load`, with the scene the game's models are in. */
export interface BabylonLoadOptions extends LoadOptions {
    /** The scene that shows the match, with `useRightHandedSystem` set. The match closes when it's disposed. */
    readonly scene: Scene;
}

/** Makes the model for one entity. Runs once, when the entity first shows. */
export type ModelFactory = (entity: Entity) => TransformNode;

/** Runs the game and shows its entities with Babylon.js meshes. A model is disposed with its entity. */
export class Simulation extends ModelSimulation<TransformNode> {
    /** The scene that shows the match. */
    readonly scene: Scene;
    /** Stands for the scene, where a model with no parent is. */
    private readonly top = {} as TransformNode;
    private sceneOver = false;

    /** @internal Made by load(). */
    protected constructor(game: Game, page: PurrPage, schema: Schema, options: BabylonLoadOptions) {
        super(game, page, schema, options);
        this.scene = options.scene;
        this.scene.onDisposeObservable.addOnce(() => {
            this.sceneOver = true;
            this.close();
        });
    }

    /** @internal */
    static override readonly optionNames: readonly string[] = [...Core.optionNames, "scene"];

    /** @internal */
    static override checkOwnOptions(options: BabylonLoadOptions, game?: Game): void {
        inMeters(game, "Babylon.js");
        const scene = (options as Partial<BabylonLoadOptions>).scene;
        if (!scene || typeof scene !== "object" || !("useRightHandedSystem" in scene)) {
            throw new PurrError("PWB0011", "Simulation.load from @purrnet/babylon needs a scene, " +
                `\`Simulation.load(game, { scene })\`, not ${described(scene)}`);
        }
        if (!scene.useRightHandedSystem) {
            throw new PurrError("PWB0011", "Simulation.load was given a left-handed Babylon.js scene, and the match is right-handed. " +
                "Set `scene.useRightHandedSystem = true` right after `new Scene(engine)`, before you make its cameras and meshes.");
        }
    }

    /** @internal */
    static override create(game: Game, page: PurrPage, schema: Schema, options: BabylonLoadOptions): Simulation {
        const canvas = options.canvas ?? options.scene.getEngine().getRenderingCanvas();
        return new Simulation(game, page, schema, canvas ? { ...options, canvas } : options);
    }

    protected readonly modelKind = "a Babylon.js TransformNode, like a Mesh or a loaded model's root";
    protected get root(): TransformNode { return this.top; }
    protected isModel(value: unknown): value is TransformNode { return value instanceof TransformNode; }
    protected makeGroup(): TransformNode { return new TransformNode("group", this.scene); }

    protected modelParent(model: TransformNode): TransformNode | null {
        if (model === this.top) return null;
        return (model.parent as TransformNode | null) ?? this.top; // Without one it's in the scene
    }

    protected attach(parent: TransformNode, model: TransformNode): void {
        if (model.isDisposed()) return; // By the page
        model.parent = parent === this.top ? null : parent;
    }

    protected detach(model: TransformNode): void { model.parent = null; }

    /** Its materials and textures stay: other models may have them too. */
    protected override discard(model: TransformNode): void { model.dispose(); }
    protected override destroyed(model: TransformNode): boolean { return model.isDisposed(); }

    // What a model has already isn't given to it again: most stand still in a frame, and Babylon.js works out the matrix
    // of what was set, whatever it was set to. The model itself is asked, so one the page moved goes back.
    protected move(model: TransformNode, x: number, y: number, z: number, qx: number, qy: number, qz: number, qw: number): void {
        const position = model.position, turn = model.rotationQuaternion;
        if (position.x !== x || position.y !== y || position.z !== z) position.set(x, y, z);
        if (!turn) model.rotationQuaternion = new Quaternion(qx, qy, qz, qw);
        else if (turn.x !== qx || turn.y !== qy || turn.z !== qz || turn.w !== qw) turn.set(qx, qy, qz, qw);
    }

    protected resize(model: TransformNode, x: number, y: number, z: number): void {
        const scaling = model.scaling;
        if (scaling.x !== x || scaling.y !== y || scaling.z !== z) scaling.set(x, y, z);
    }

    /** The joints of a loaded glTF are nodes in it, with their names. */
    protected override bonesOf(model: TransformNode): ReadonlyMap<string, TransformNode> {
        const bones = new Map<string, TransformNode>();
        const visit = (at: TransformNode): void => {
            if (at.name && !bones.has(at.name)) bones.set(at.name, at);
            for (const child of at.getChildTransformNodes(true)) if (!this.standsForEntity(child)) visit(child);
        };
        visit(model);
        return bones;
    }

    /**
     * Shows every entity of `component` with one mesh, all in one draw call: for hundreds or thousands that look the same,
     * where `models` has a mesh of each. They're Babylon.js's thin instances, which the match places: instance `i` is
     * `sim.entities(component)[i]`, for a color (`thinInstanceSetAttributeAt`) and for a pick (`pick.thinInstanceIndex`).
     * There's no model of each, so a `@view` that takes one is refused, and `modelOf` gives none. If an entity matches two
     * calls of this or of `models`, the first one shows it. The mesh is disposed as the match closes.
     */
    instances<D extends EntityDefinition>(def: DefinedEntity<D>, mesh: Mesh): Mesh;
    instances<T extends Simulated>(type: abstract new (...args: never[]) => T, mesh: Mesh): Mesh;
    instances<V>(component: Component<V>, mesh: Mesh): Mesh;
    instances(given: Shows, mesh: Mesh): Mesh {
        this.instanced(given, name => new ThinInstances(name, mesh));
        return mesh;
    }

    /** Runs a frame. Call it before `scene.render()`. Once the scene has been disposed it does nothing. */
    override frame(): void {
        if (this.sceneOver) return;
        if (this.scene.activeCamera) this.sceneCamera(this.scene.activeCamera);
        super.frame();
    }

    private readonly lens = new Matrix();
    private readonly toLens = new Matrix();
    private readonly toWorld = new Matrix();
    private readonly eye = { x: 0, y: 0, z: 0 };
    private readonly look = { x: 0, y: 0, z: 0 };

    /**
     * The scene's active camera: what the player saw when they pointed. Babylon.js keeps a matrix's numbers in the order
     * Three.js does, and its right-handed cameras look down their own -z too.
     */
    private sceneCamera(camera: Camera): void {
        if (this.namedCamera) return;
        const view = camera.getWorldMatrix(), p = camera.getProjectionMatrix().m;
        // WebGPU's depths and a reversed depth buffer's differ from the ones the match reads a lens by
        const near = camera.minZ, far = camera.maxZ || 100000, deep = far - near, flat = p[15] === 1;
        Matrix.FromValuesToRef(p[0]!, p[1]!, 0, p[3]!, p[4]!, p[5]!, 0, p[7]!, p[8]!, p[9]!, flat ? -2 / deep : -(far + near) / deep, p[11]!,
            p[12]!, p[13]!, flat ? -(far + near) / deep : -2 * far * near / deep, p[15]!, this.lens);
        this.lens.invertToRef(this.toLens);
        this.toLens.multiplyToRef(view, this.toWorld); // The lens, then the camera's place: Babylon.js multiplies from the left
        const m = view.m, length = Math.hypot(m[8]!, m[9]!, m[10]!) || 1, { eye, look } = this;
        eye.x = m[12]!; eye.y = m[13]!; eye.z = m[14]!;
        look.x = -m[8]! / length; look.y = -m[9]! / length; look.z = -m[10]! / length;
        this.pageCamera(this.toWorld.m, eye, look, { matrixWorld: { elements: m }, projectionMatrixInverse: { elements: this.toLens.m } });
    }
}

export { PurrError, Session } from "@purrnet/cheetah";
export type { Component, Entity, Game, LoadOptions, Status } from "@purrnet/cheetah";
