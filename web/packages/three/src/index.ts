// @purrnet/three: a PurrNet Cheetah game shown with Three.js. Which entity has which model, its
// parents and its place each frame are @purrnet/cheetah/binding's ModelSimulation, the same for every renderer.
// What's here is Three.js's own: its scene, its objects and the camera it draws with.
//
//   const sim = await Simulation.load(game, { scene });
//   sim.models(Runner, () => runnerModel.clone());
//   renderer.setAnimationLoop(() => { sim.frame(); renderer.render(scene, camera); });

import {
    Camera, Group, Matrix4, Object3D, Scene, SkinnedMesh, Vector3, type BufferGeometry, type InstancedMesh, type Material,
} from "three";
import {
    Simulation as Core, type Component, type DefinedEntity, type Entity, type EntityDefinition, type Game, type LoadOptions, type Simulated,
} from "@purrnet/cheetah";
import {
    described, inMeters, ModelSimulation, PurrError, type ModelParts, type ModelPartsHost, type PurrPage, type Schema, type Shows,
} from "@purrnet/cheetah/binding";
import { InstancedModels } from "./instances.js";
import { ModelWheels, visitModel } from "./wheels.js";

/** Options for `Simulation.load`, with the scene for the game's models. */
export interface ThreeLoadOptions extends LoadOptions {
    /** Where the game's models go: the scene or any object in it. */
    readonly scene: Object3D;
}

/** Makes the model for one entity. Runs once, when the entity first shows. */
export type ModelFactory = (entity: Entity) => Object3D;

/** Runs the game and shows its entities with Three.js models. */
export class Simulation extends ModelSimulation<Object3D> {
    /** Where the game's models go. */
    readonly scene: Object3D;

    /** @internal Made by load(). */
    protected constructor(game: Game, page: PurrPage, schema: Schema, options: ThreeLoadOptions) {
        super(game, page, schema, options);
        this.scene = options.scene;
    }

    /** @internal */
    static override readonly optionNames: readonly string[] = [...Core.optionNames, "scene"];

    /** @internal */
    static override checkOwnOptions(options: ThreeLoadOptions, game?: Game): void {
        inMeters(game, "Three.js");
        const scene = (options as Partial<ThreeLoadOptions>).scene;
        if (!(scene instanceof Object3D)) {
            throw new PurrError("PWB0011", "Simulation.load from @purrnet/three needs a scene, " +
                `\`Simulation.load(game, { scene })\`, not ${described(scene)}` + (scene && typeof scene === "object" && "isObject3D" in scene
                    ? " from another copy of three. Make the page and @purrnet/three share one (your bundler's dedupe)." : ""));
        }
    }

    /** @internal */
    static override create(game: Game, page: PurrPage, schema: Schema, options: ThreeLoadOptions): Simulation {
        return new Simulation(game, page, schema, options);
    }

    protected readonly modelKind = "a Three.js Object3D, like a Mesh, a Group or model.clone()";
    protected get root(): Object3D { return this.scene; }
    protected isModel(value: unknown): value is Object3D { return value instanceof Object3D; }
    protected makeGroup(): Object3D { return new Group(); }
    protected modelParent(model: Object3D): Object3D | null { return model.parent; }
    protected attach(parent: Object3D, model: Object3D): void { parent.add(model); }
    protected detach(model: Object3D): void { model.removeFromParent(); }

    // What a model has already isn't given to it again: most models stand still in a frame, and Three.js works out an
    // Euler for each turn it's given. The model itself is asked, so one the page moved goes back.
    protected move(model: Object3D, x: number, y: number, z: number, qx: number, qy: number, qz: number, qw: number): void {
        const position = model.position, turn = model.quaternion;
        if (position.x !== x || position.y !== y || position.z !== z) position.set(x, y, z);
        if (turn.x !== qx || turn.y !== qy || turn.z !== qz || turn.w !== qw) turn.set(qx, qy, qz, qw);
    }

    protected resize(model: Object3D, x: number, y: number, z: number): void {
        const scale = model.scale;
        if (scale.x !== x || scale.y !== y || scale.z !== z) scale.set(x, y, z);
    }

    // move and resize, by numbers read where the packet has them: a crowd that walks would leave some of its own on the
    // heap each frame otherwise.
    protected override placeAt(model: Object3D, f: Float32Array, p: number, r: number, s: number): void {
        const position = model.position, turn = model.quaternion, scale = model.scale;
        if (position.x !== f[p] || position.y !== f[p + 1] || position.z !== f[p + 2]) position.fromArray(f, p);
        if (turn.x !== f[r] || turn.y !== f[r + 1] || turn.z !== f[r + 2] || turn.w !== f[r + 3]) turn.fromArray(f, r);
        if (s >= 0 && (scale.x !== f[s] || scale.y !== f[s + 1] || scale.z !== f[s + 2])) scale.fromArray(f, s);
    }

    protected override bonesOf(model: Object3D): ReadonlyMap<string, Object3D> {
        const bones = new Map<string, Object3D>();
        const add = (child: Object3D) => {
            if (child.name && !bones.has(child.name)) bones.set(child.name, child);
            if (child instanceof SkinnedMesh && child.skeleton) {
                for (const bone of child.skeleton.bones) {
                    if (bone.name) bones.set(bone.name, bone);
                }
            }
        };
        add(model);
        visitModel(model, object => this.standsForEntity(object), add);
        return bones;
    }

    /**
     * Shows every entity of `component` with one geometry and material, all in one draw call: for hundreds or thousands that
     * look the same, where `models` makes a Mesh of each. The match places them, and instance `i` is
     * `sim.entities(component)[i]`: color it by that number (`setColorAt`), and a ray's hit names it (`hit.instanceId`).
     * There's no model of each, so a `@view` that takes one is refused, and `modelOf` gives none. If an entity matches two
     * calls of this or of `models`, the first one shows it.
     */
    instances<D extends EntityDefinition>(def: DefinedEntity<D>, geometry: BufferGeometry, material: Material | Material[]): InstancedMesh;
    instances<T extends Simulated>(type: abstract new (...args: never[]) => T, geometry: BufferGeometry, material: Material | Material[]): InstancedMesh;
    instances<V>(component: Component<V>, geometry: BufferGeometry, material: Material | Material[]): InstancedMesh;
    instances(given: Shows, geometry: BufferGeometry, material: Material | Material[]): InstancedMesh {
        let made: InstancedModels | undefined;
        this.instanced(given, name => made = new InstancedModels(name, geometry, material));
        return made!.object;
    }

    protected override makeParts(host: ModelPartsHost<Object3D>): ModelParts<Object3D> { return new ModelWheels(host); }

    /** The scene the camera is taken from as it's drawn (Three.js calls a Scene's onBeforeRender with it), and what it had. */
    private drawn: { scene: Scene; before: Scene["onBeforeRender"] } | null = null;
    private readonly toWorld = new Matrix4();
    private readonly eye = new Vector3();
    private readonly look = new Vector3();

    /**
     * Runs a frame: reads the page's devices, runs the ticks that are due and updates the models. The camera the scene
     * was last drawn with (`renderer.render(scene, camera)`) is what `devices.camera` asks in an input's sample, unless
     * the page named one (`Simulation.load(game, { scene, camera })`, `sim.camera(camera)`).
     */
    override frame(): void {
        this.followDrawing();
        super.frame();
    }

    /** Hears the camera each time the Scene the models are in is drawn: the root of `scene`, once it has one. */
    private followDrawing(): void {
        let root: Object3D = this.scene;
        while (root.parent) root = root.parent;
        if (!(root instanceof Scene) || this.drawn?.scene === root) return;
        this.stopFollowing();
        const before = root.onBeforeRender;
        this.drawn = { scene: root, before };
        root.onBeforeRender = (renderer, scene, camera, ...rest) => {
            this.drawnWith(camera);
            before.call(root, renderer, scene, camera, ...rest);
        };
    }

    private stopFollowing(): void {
        if (this.drawn) this.drawn.scene.onBeforeRender = this.drawn.before;
        this.drawn = null;
    }

    private drawnWith(camera: Camera): void {
        // A camera the page named (load's `camera`, sim.camera(...)) is asked instead
        if (this.namedCamera) return;
        // Three.js updated the camera's world matrix before it called this
        this.toWorld.multiplyMatrices(camera.matrixWorld, camera.projectionMatrixInverse);
        camera.getWorldPosition(this.eye);
        camera.getWorldDirection(this.look);
        this.pageCamera(this.toWorld.elements, this.eye, this.look, camera);
    }

    override close(): void {
        this.stopFollowing();
        super.close();
    }
}

export { PurrError, Session } from "@purrnet/cheetah";
export type { Component, Entity, Game, LoadOptions, Status } from "@purrnet/cheetah";
