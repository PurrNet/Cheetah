// @purrnet/phaser: a PurrNet Cheetah game shown with Phaser. Which entity has which model, its
// parents and its place each frame are @purrnet/cheetah/binding's ModelSimulation, the same for every renderer. What's
// here is Phaser's own: its scene and the scene's end, game objects that hold no children, pixels with y down, and its
// main camera. Phaser itself is imported for its types alone: everything is reached through the page's own scene.
//
//   async create() {
//       this.sim = await Simulation.load(game, { scene: this, pixelsPerUnit: 48 });
//       this.sim.models(Player, () => this.add.sprite(0, 0, "player"));
//   }
//   update() { this.sim?.frame(); }

import type * as Phaser from "phaser";
import { Simulation as Core, type Entity, type Game, type LoadOptions } from "@purrnet/cheetah";
import { described, ModelSimulation, PurrError, type PurrPage, type Schema } from "@purrnet/cheetah/binding";

/** What can show an entity: a game object with a place, like a Sprite, a Container, a Rectangle or a Text. */
export type Model = Phaser.GameObjects.GameObject & Phaser.GameObjects.Components.Transform;

/** Options for `Simulation.load`, with the scene the game's models are in. */
export interface PhaserLoadOptions extends LoadOptions {
    /** The scene that shows the match: `this`, in its `create()`. The match closes when the scene shuts down. */
    readonly scene: Phaser.Scene;
    /** How many of the scene's pixels one unit of the match is. Default: 100. Leave it out with `purr({ pixels: true })`, where the match counts in pixels itself. */
    readonly pixelsPerUnit?: number;
}

/** Makes the model for one entity. Runs once, when the entity first shows. */
export type ModelFactory = (entity: Entity) => Model;

/** What a game object has where its kind has it (a Container has a list, a Layer's child its Layer). */
type Drawn = Model & { list?: unknown; visible?: boolean; alpha?: number; depth?: number };

const isContainer = (model: Model): model is Model & Phaser.GameObjects.Container =>
    Array.isArray((model as Drawn).list) && typeof (model as Partial<Phaser.GameObjects.Container>).addAt === "function";

/**
 * Runs the game and shows its entities with Phaser's game objects. The match has y up and counts in units, and Phaser has
 * y down and counts in pixels: places are turned over and multiplied here, so a sprite stays upright and is drawn in
 * pixels. With `purr({ pixels: true })` the match counts as Phaser does, and they go as they are. Phaser frees nothing by itself, so a model is destroyed with its entity.
 */
export class Simulation extends ModelSimulation<Model> {
    /** The scene that shows the match. */
    readonly scene: Phaser.Scene;
    /** How many of the scene's pixels one unit of the match is. */
    readonly pixelsPerUnit: number;
    /** Which way the match's y goes on the page: 1 is down, in one that counts in pixels (`purr({ pixels: true })`). */
    private readonly down: number;
    /** Stands for the scene, where a model with no parent is. It's never drawn. */
    private readonly top = {} as Model;
    /** A Container beside each model that is a parent and can't hold children itself (a Sprite), which does it for it. */
    private readonly carriers = new Map<Model, Phaser.GameObjects.Container>();
    private readonly carried = new Map<Phaser.GameObjects.Container, Model>();
    private sceneOver = false;

    /** @internal Made by load(). */
    protected constructor(game: Game, page: PurrPage, schema: Schema, options: PhaserLoadOptions) {
        super(game, page, schema, options);
        this.scene = options.scene;
        this.pixelsPerUnit = game.pixels ? 1 : options.pixelsPerUnit ?? 100;
        this.down = game.pixels ? 1 : -1;
        this.scene.events.once("shutdown", this.endWithScene, this);
        this.scene.events.once("destroy", this.endWithScene, this);
    }

    /** @internal */
    static override readonly optionNames: readonly string[] = [...Core.optionNames, "scene", "pixelsPerUnit"];

    /** @internal */
    static override checkOwnOptions(options: PhaserLoadOptions, game?: Game): void {
        const { scene, pixelsPerUnit = 100 } = options as Partial<PhaserLoadOptions>;
        if (!scene || typeof scene !== "object" || !("sys" in scene)) {
            throw new PurrError("PWB0011", "Simulation.load from @purrnet/phaser needs a scene, " +
                `\`Simulation.load(game, { scene: this })\` in a Phaser scene's create(), not ${described(scene)}`);
        }
        if (!scene.cameras?.main || !scene.add) {
            throw new PurrError("PWB0011", "Simulation.load was given a Phaser scene that hasn't started. Call it in its create().");
        }
        if (game?.pixels && options.pixelsPerUnit !== undefined) {
            throw new PurrError("PWB0010", "The match counts in pixels already. Remove pixelsPerUnit from Simulation.load.");
        }
        if (!(pixelsPerUnit > 0 && pixelsPerUnit < Infinity)) {
            throw new PurrError("PWB0010", `pixelsPerUnit is how many pixels one unit of the match is, a number over 0, not ${described(pixelsPerUnit)}`);
        }
    }

    /** @internal */
    static override create(game: Game, page: PurrPage, schema: Schema, options: PhaserLoadOptions): Simulation {
        return new Simulation(game, page, schema, { ...options, canvas: options.canvas ?? options.scene.game.canvas });
    }

    protected readonly modelKind = "a Phaser game object with a place, like this.add.sprite(...) or this.add.container()";
    protected get root(): Model { return this.top; }
    protected isModel(value: unknown): value is Model {
        return !!value && typeof value === "object" && "parentContainer" in value && "setPosition" in value && "setRotation" in value;
    }
    protected makeGroup(): Model { return this.scene.add.container(); }

    protected modelParent(model: Model): Model | null {
        if (model !== this.top && !model.scene) return this.top; // The page destroyed it. There's nothing to put anywhere
        const within = model.parentContainer;
        if (within) return this.carried.get(within) ?? within;
        return model.displayList ? this.top : null; // The scene's list, or a Layer the page put it in
    }

    protected attach(parent: Model, model: Model): void {
        if (!model.scene || (parent !== this.top && !parent.scene)) return;
        const into = parent === this.top ? null : isContainer(parent) ? parent : this.carrierOf(parent);
        this.put(model, into);
        const carrier = this.carriers.get(model);
        if (carrier) this.put(carrier, into);
    }

    private put(model: Model, into: Phaser.GameObjects.Container | null): void {
        if (into) into.add(model);
        else if (model.parentContainer) model.parentContainer.remove(model); // Which gives it back to the scene
        else if (!model.displayList) model.addToDisplayList();
    }

    private carrierOf(model: Model): Phaser.GameObjects.Container {
        let carrier = this.carriers.get(model);
        if (!carrier) {
            carrier = this.scene.add.container();
            this.carriers.set(model, carrier);
            this.carried.set(carrier, model);
            if (model.parentContainer) model.parentContainer.add(carrier);
        }
        return carrier;
    }

    protected detach(model: Model): void {
        if (!model.scene) return;
        model.parentContainer?.remove(model);
        model.removeFromDisplayList();
        const carrier = this.carriers.get(model);
        if (carrier) this.detach(carrier);
    }

    protected override discard(model: Model): void {
        const carrier = this.carriers.get(model);
        if (carrier) {
            this.carriers.delete(model);
            this.carried.delete(carrier);
            carrier.removeAll(); // The models in it are other entities'
            carrier.destroy();
        }
        model.destroy();
    }

    protected override destroyed(model: Model): boolean { return !model.scene; }

    protected move(model: Model, x: number, y: number, _z: number, qx: number, qy: number, qz: number, qw: number): void {
        model.x = x * this.pixelsPerUnit;
        model.y = y * this.pixelsPerUnit * this.down;
        model.rotation = this.down * Math.atan2(2 * (qw * qz + qx * qy), 1 - 2 * (qy * qy + qz * qz)); // Its turn about z
        if (this.carriers.size) this.carry(model);
    }

    protected resize(model: Model, x: number, y: number): void {
        model.setScale(x, y);
        if (this.carriers.size) this.carry(model);
    }

    /** What a model's children take from it, given to the Container that holds them for it. */
    private carry(model: Drawn): void {
        const carrier = this.carriers.get(model);
        if (!carrier) return;
        carrier.setPosition(model.x, model.y).setRotation(model.rotation).setScale(model.scaleX, model.scaleY);
        carrier.setVisible(model.visible ?? true).setAlpha(model.alpha ?? 1);
        if (carrier.depth !== (model.depth ?? 0)) carrier.setDepth(model.depth ?? 0); // Setting it sorts the scene
    }

    /** The parts of a Container, for the match's animator, are named with setName. */
    protected override bonesOf(model: Model): ReadonlyMap<string, Model> {
        const bones = new Map<string, Model>();
        const visit = (at: Model): void => {
            if (at.name && !bones.has(at.name)) bones.set(at.name, at);
            if (isContainer(at)) for (const child of at.list) if (this.isModel(child)) visit(child);
        };
        visit(model);
        return bones;
    }

    /** Runs a frame. Call it from the scene's `update()`. Once the scene has shut down it does nothing. */
    override frame(): void {
        if (this.sceneOver) return;
        this.mainCamera();
        super.frame();
    }

    private readonly middle = { x: 0, y: 0 } as Phaser.Math.Vector2;
    private readonly right = { x: 0, y: 0 } as Phaser.Math.Vector2;
    private readonly above = { x: 0, y: 0 } as Phaser.Math.Vector2;

    /** The scene's main camera, as it was last drawn: what the player saw when they pointed. */
    private mainCamera(): void {
        const camera = this.scene.cameras.main, { width, height } = this.scene.scale, unit = this.pixelsPerUnit, down = this.down * unit;
        if (!camera) return;
        const { middle, right, above } = this;
        camera.getWorldPoint(width / 2, height / 2, middle);
        camera.getWorldPoint(width, height / 2, right);
        camera.getWorldPoint(width / 2, 0, above);
        this.flatCamera(middle.x / unit, middle.y / down, right.x / unit, right.y / down, above.x / unit, above.y / down);
    }

    private endWithScene(): void {
        this.sceneOver = true;
        this.close();
    }

    override close(): void {
        this.scene.events.off("shutdown", this.endWithScene, this);
        this.scene.events.off("destroy", this.endWithScene, this);
        super.close();
    }
}

export { PurrError, Session } from "@purrnet/cheetah";
export type { Component, Entity, Game, LoadOptions, Status } from "@purrnet/cheetah";
