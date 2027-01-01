// Shows a match with a renderer's own models, whichever renderer it is. Each entity of a
// component the page gives a model for gets one, made once when it's first seen, placed where the match has it every
// frame (its Transform, blended between ticks), under its parent's model where it has a parent, and taken away when it's
// gone. A renderer's binding (@purrnet/three) extends this with what only it knows: how its models are put in each
// other, moved and resized.

import { boundClasses, boundEntities, simulatedInfo, entityInfo, type DefinedEntity, type DefinedEntityInfo, type EntityDefinition, type EntityInstance, type SharedComponent, type Simulated } from "./authoring.js";
import { described, PurrError } from "./errors.js";
import { Instances, type ModelInstances, type Places } from "./instances.js";
import type { FramePacket, PacketEntity } from "./packet.js";
import { Simulation, type LoadOptions, type PurrPage, type Schema } from "./simulation.js";
import type { Component, Entity, Game } from "./types.js";
import type { SchemaField } from "./values.js";

interface Shown<Model> {
    readonly entity: PacketEntity;
    readonly object: Model;
    /** What `object` is in: its entity's parent's object, or the root. */
    under: Model;
    /** Each simulated component's object for the entity, and its @view methods, run each frame with the model. */
    readonly views: readonly { readonly of: Simulated; readonly names: readonly string[] }[];
    /** The models() call that made it, or null for a group that stands for a parent the page gave no model. */
    readonly by: Factory<Model> | null;
    seen: number;
    /** Cached named bones/joints inside `object`, mapped by controller bone index. */
    boneLookup: ReadonlyMap<string, Model> | null;
    bones: (Model | null)[] | null;
    boneCount: number;
    /** The controller `bones` are of, and the build that numbers it so (`animLayout`). */
    boneController: number;
    boneLayout: number;
    /** While the model has none of the bones, as one still being loaded: the frames until it's searched again. */
    boneWait: number;
    /** What else of it the match moves (`makeParts`), as of `partsOf`, its version. */
    parts: unknown;
    partsOf: number;
}

/** A call of `models` or `instances`. */
interface Factory<Model> {
    type: number;
    name: string;
    /** Makes an entity's model, or null for a kind that `instances` draws. */
    create: ((entity: Entity) => Model) | null;
    instances: Instances<Model> | null;
    /** The simulated class or .purr component it was given, whose objects it's handed. */
    simulated: (abstract new (...args: never[]) => Simulated) | null;
    /** The defined entity bundle it was given, whose live entity objects it's handed. */
    defined: DefinedEntityInfo | null;
    /** The packet's TypeRows.version of `type` that `shown` was made from. */
    version: number;
}

/** What of a model the match moves beside the model itself, as a car's wheels: a binding's own (`makeParts`). */
export interface ModelParts<Model> {
    /** Counts what `of` works its answer out of. It's asked again of every model when this changes. */
    readonly version: number;
    /** Hears the types of the running build: as it starts, and as another takes its place. */
    layout(schema: Schema): void;
    /** Called each frame before `of` and `place`: has the packet hold the types they read. */
    ready(): void;
    /** What of `entity`'s model it moves, or null for nothing. */
    of(packet: FramePacket, entity: PacketEntity): unknown;
    /** Moves it, once `model` is placed. */
    place(packet: FramePacket, entity: PacketEntity, model: Model, parts: unknown): void;
}

/** What a binding's `ModelParts` asks of the simulation. */
export interface ModelPartsHost<Model> {
    /** Has the frame's packet hold a type, by its number. */
    want(type: number): void;
    /** Whether `game` is the one that runs. */
    isOurs(game: Game): boolean;
    /** Whether an object is an entity's model: one under another is no part of it. */
    isModel(object: Model): boolean;
}

/** What `models` and `instances` are given: a component of the game's, a simulated class, a .purr component or a `defineEntity`. */
export type Shows = Component | (abstract new (...args: never[]) => Simulated | SharedComponent) | DefinedEntity;

/** Runs the game and shows its entities with models of the renderer's `Model` type. */
export abstract class ModelSimulation<Model extends object> extends Simulation {
    private readonly factories: Factory<Model>[] = [];
    /** What is shown, in the order it first was. An entity has its own in `PacketEntity.shown`. */
    private readonly shown: Shown<Model>[] = [];
    /** Those of `shown` with @view methods. */
    private readonly viewed: Shown<Model>[] = [];
    /** The kinds of `factories` drawn by instances. */
    private readonly instancing: Instances<Model>[] = [];
    /** The pass (`passes`) each entity row was last given an instance in: a model from a later call is not made for it. */
    private instancedIn = new Int32Array(0);
    /** Some of `shown` are gone, and stay until the frame's handlers have run. */
    private leaving = false;
    /** The packet's `arrangement`, and the root, that `shown` was made from. */
    private arrangement = -1;
    private under: Model | null = null;
    /** Every object that stands for an entity (`standsForEntity`). */
    private readonly standing = new WeakSet<Model>();
    private readonly parts: ModelParts<Model> | null;
    private transformType = -1;
    private body3dType = -1;
    private body3dPosOffset = -1;
    private body3dRotOffset = -1;
    private body2dType = -1;
    private body2dPosOffset = -1;
    private body2dAngleOffset = -1;
    private animatedType = -1;
    private animatedLocalType = -1;
    private animPoseOffset = -1;
    private animPoseElem = 0;
    private animBonesOffset = -1;
    private animBonesElem = 0;
    private animControllerOffset = -1;
    private animControllerSize = 0;
    /** Counts the builds shown: another may number its controllers otherwise, or have other bones in one. */
    private animLayout = 0;
    private readonly textDecoder = new TextDecoder();
    private readonly with: PacketEntity[] = [];
    private passes = 0;
    /** Where places are read from, for `Instances`. */
    private places: Places = { transform: -1, body3d: -1, body2d: -1, read: () => {} };

    /** @internal Made by a binding's load(). */
    protected constructor(game: Game, page: PurrPage, schema: Schema, options: LoadOptions) {
        super(game, page, schema, options);
        this.parts = this.makeParts({
            want: type => this.wantType(type), isOurs: given => this.matchesGame(given), isModel: object => this.standsForEntity(object),
        });
        this.cachePoseOffsets(schema);
        this.listen(packet => this.show(packet));
    }

    /** Where the models of entities with no parent go. */
    protected abstract get root(): Model;
    /** What the page's functions must return, as a refusal says it: "a Three.js Object3D, like a Mesh". */
    protected abstract readonly modelKind: string;
    /** Whether `value` is a model of this renderer's. */
    protected abstract isModel(value: unknown): value is Model;
    /** An empty model, for a parent the page gave none. */
    protected abstract makeGroup(): Model;
    /** What `model` is in, or null. */
    protected abstract modelParent(model: Model): Model | null;
    /** Puts `model` in `parent`, out of whatever it was in. */
    protected abstract attach(parent: Model, model: Model): void;
    /** Takes `model` out of what it's in, if anything. */
    protected abstract detach(model: Model): void;
    /** Lets go of `model`, whose entity is gone or whose match is over. For a renderer that keeps what it isn't told to free. */
    protected discard(model: Model): void { this.detach(model); }
    /** Whether the page destroyed a model, in a renderer whose models can't be put back then: another is made. */
    protected destroyed(_model: Model): boolean { return false; }
    /**
     * Places `model` in its parent: a position in the match's units (y up), and a rotation as a quaternion. Called for
     * each model every frame, whether or not anything moved, since the page may have moved it: writing only what the
     * model hasn't already is the renderer's.
     */
    protected abstract move(model: Model, x: number, y: number, z: number, qx: number, qy: number, qz: number, qw: number): void;
    /** Sizes `model`, as often. Not called for a physics body, which has no scale, so the page's own stays. */
    protected abstract resize(model: Model, x: number, y: number, z: number): void;
    /** The parts of `model` the match's animator poses, by name: none of another entity's model under it (`standsForEntity`). */
    protected bonesOf(_model: Model): ReadonlyMap<string, Model> { return new Map(); }
    /** What moves a car's wheels in its model (a WheelCollider's `mesh`), or null for a renderer that moves none. Called once, as it's made. */
    protected makeParts(_host: ModelPartsHost<Model>): ModelParts<Model> | null { return null; }

    /** Whether `model` is an entity's own: one under another, as a rider on its horse, is no part of it. */
    protected standsForEntity(model: Model): boolean { return this.standing.has(model); }

    /** flatCamera's matrices, by columns: where the camera is, its projection's inverse, and the one times the other. */
    private readonly flat = { view: new Float64Array(16), lens: new Float64Array(16), toWorld: new Float64Array(16) };

    /**
     * For a 2D renderer, whose camera is no object in the game: what `devices.camera` asks in an input's sample, from where
     * three places of the canvas are in the match: its middle, the middle of its right edge and the middle of its top
     * edge. That's an orthographic camera looking down -z from 10 in front of the game, with 20 in its view. In a match
     * that counts in pixels, whose y goes down, it's on the other side and looks along +z, the one way to see it upright,
     * and what every input carries has it 10 meters in front, as Godot's 2D does.
     */
    protected flatCamera(x: number, y: number, rightX: number, rightY: number, topX: number, topY: number): void {
        const right = Math.hypot(rightX - x, rightY - y), top = Math.hypot(topX - x, topY - y);
        if (this.namedCamera || !(right > 0 && top > 0)) return;
        const { view, lens, toWorld } = this.flat, cos = (rightX - x) / right, sin = (rightY - y) / right;
        const { pixels } = this.game, up = pixels ? -1 : 1, away = 10 * (pixels ?? 1);
        view.set([cos, sin, 0, 0, -sin * up, cos * up, 0, 0, 0, 0, up, 0, x, y, away * up, 1]);
        lens.set([right, 0, 0, 0, 0, top, 0, 0, 0, 0, -away, 0, 0, 0, -away, 1]);
        toWorld.set([rightX - x, rightY - y, 0, 0, topX - x, topY - y, 0, 0, 0, 0, -10 * up, 0, x, y, 0, 1]);
        this.pageCamera(toWorld, { x, y, z: 10 * up }, { x: 0, y: 0, z: -up },
            { matrixWorld: { elements: view }, projectionMatrixInverse: { elements: lens } });
    }

    protected override onLayoutReload(schema: Schema): void {
        this.cachePoseOffsets(schema);
        // The build that runs now numbers its types its own way
        for (const factory of this.factories) factory.type = schema.types.findIndex(type => type.name === factory.name);
        if (this.factories.length) this.wantShown();
        for (const instances of this.instancing) instances.forget();
        for (const shown of this.shown) shown.bones = null; // Its rigs may have as many bones, others or in another order
        this.arrangement = -1;
    }

    /** Has the packet hold what the models are placed by. */
    private wantShown(): void {
        for (const factory of this.factories) this.wantType(factory.type);
        for (const type of [this.body3dType, this.body2dType, this.animatedType, this.animatedLocalType]) this.wantType(type);
        this.parts?.ready();
    }

    private cachePoseOffsets(schema: Schema): void {
        this.parts?.layout(schema);
        this.transformType = schema.types.findIndex(type => type.name === "Transform");
        this.body3dType = schema.types.findIndex(type => type.name === "Box3D.Body");
        const b3 = this.body3dType >= 0 ? schema.types[this.body3dType] : undefined;
        this.body3dPosOffset = b3?.fields.find(f => f.name === "position")?.offset ?? -1;
        this.body3dRotOffset = b3?.fields.find(f => f.name === "rotation")?.offset ?? -1;
        this.body2dType = schema.types.findIndex(type => type.name === "Box2D.Body");
        const b2 = this.body2dType >= 0 ? schema.types[this.body2dType] : undefined;
        this.body2dPosOffset = b2?.fields.find(f => f.name === "position")?.offset ?? -1;
        this.body2dAngleOffset = b2?.fields.find(f => f.name === "angle")?.offset ?? -1;
        this.animatedType = schema.types.findIndex(type => type.name === "Animator.Animated");
        const animType = this.animatedType >= 0 ? schema.types[this.animatedType] : undefined;
        this.animatedLocalType = typeof animType?.local === "number" ? animType.local : -1;
        const animLocal = this.animatedLocalType >= 0 ? schema.types[this.animatedLocalType] : undefined;
        const itemSize = (list?: SchemaField): number => schema.shapes[schema.shapes[list?.shape ?? -1]?.item ?? -1]?.size ?? 0;
        const poseField = animLocal?.fields.find(f => f.name === "pose");
        const bonesField = animLocal?.fields.find(f => f.name === "boneNames");
        this.animPoseOffset = poseField?.offset ?? -1;
        this.animPoseElem = itemSize(poseField);
        this.animBonesOffset = bonesField?.offset ?? -1;
        this.animBonesElem = itemSize(bonesField);
        const controllerField = animLocal?.fields.find(f => f.name === "shownController");
        this.animControllerOffset = controllerField?.offset ?? -1;
        this.animControllerSize = controllerField?.size ?? 0;
        this.animLayout++;
        this.places = {
            transform: this.transformType, body3d: this.body3dType, body2d: this.body2dType,
            read: (packet, entity, floats, into) => this.readPlace(packet, entity, floats, into),
        };
    }

    /**
     * Shows each entity of `component` with the model `create` returns. `create` runs once per entity. If an entity matches
     * two calls, the first one wins.
     */
    models<D extends EntityDefinition>(def: DefinedEntity<D>, create: (entity: EntityInstance<D>) => Model): void;
    models<T extends Simulated>(type: abstract new (...args: never[]) => T, create: (object: T) => Model): void;
    models<V>(component: Component<V>, create: (entity: Entity) => Model): void;
    models(given: Shows, create: (entity: never) => Model): void {
        const kind = this.kindOf(given, "models");
        if (typeof create !== "function") {
            throw new PurrError("PWB0011", `models(${kind.name}, ...) needs a function that makes a model, ` +
                `like \`() => model.clone()\`, not ${described(create)}`);
        }
        this.factories.push({ ...kind, create: create as (entity: Entity) => Model, instances: null, version: -1 });
        this.wantShown();
        if (!this.parts && kind.defined) this.sayUnmoved(kind.defined);
    }

    /**
     * For a binding's `instances`: shows each entity of `given` as an instance of the one object `make` returns. Of the calls
     * of this and of `models` that an entity matches, the first one shows it.
     */
    protected instanced(given: Shows, make: (name: string) => ModelInstances<Model>): void {
        const kind = this.kindOf(given, "instances");
        if (kind.simulated) this.checkViews(kind.simulated, kind.name);
        for (const { simulated } of kind.defined?.views ?? []) this.checkViews(simulated, kind.name);
        const wheel = kind.defined ? wheelsWithMeshes(kind.defined)[0] : undefined;
        if (wheel) {
            throw new PurrError("PWB0011", `instances(${kind.name}, ...): ${kind.name}.${wheel.key} moves "${wheel.mesh}" of its car's model, ` +
                `and an instance has no parts to move. Show it with sim.models(${kind.name}, ...).`);
        }
        const instances = new Instances(make(kind.name));
        this.factories.push({ ...kind, create: null, instances, version: -1 });
        this.instancing.push(instances);
        this.wantShown();
    }

    /** What `models` or `instances` (`asking`) was given to show, or a refusal that says what to give. */
    private kindOf(given: Shows, asking: "models" | "instances") {
        const defined = entityInfo(given, asking);
        const info = defined ? null : simulatedInfo(given, asking);
        const component = defined ? defined.component : info ? info.component : given as Component;
        const type = this.typeNumber(component, asking), name = component.name;
        if (component.kind !== "component") {
            throw new PurrError("PWB0011", `${asking} needs a component, and ${name} is a ${component.kind}. ` +
                (component.kind === "singleton" ? "A singleton has no entities to show." : "Send a command with sim.send."));
        }
        const before = this.factories.find(f => f.type === type);
        if (before) {
            const was = before.create ? "models" : "instances";
            throw new PurrError("PWB0011", was === asking && asking === "models"
                ? `models was called twice for ${name}. Use one function and pick the model by its entity.`
                : was === asking ? `instances was called twice for ${name}. The first call draws its entities.`
                : `${asking}(${name}, ...): ${was}(${name}, ...) shows its entities already. Keep the one of the two you want.`);
        }
        return { type, name, simulated: info ? given as abstract new (...args: never[]) => Simulated : null, defined };
    }

    /** Refuses a class with a `@view` method that takes the model: an instance has none of its own to give it. */
    private checkViews(of: Function, shown: string): void {
        const { name, views } = simulatedInfo(of, "instances")!;
        const methods = of.prototype as Record<string, Function>;
        const takes = views.find(view => methods[view]!.length > 0);
        if (takes === undefined) return;
        throw new PurrError("PWB0011", `instances(${shown}, ...): ${name}.${takes} is a @view that takes the model, and instances are one object ` +
            `for every ${shown}, so there is no model of each to give it. Show them with sim.models(${shown}, ...), ` +
            `or take the parameter out of ${name}.${takes} and leave to it what isn't the model's.`);
    }

    /** A wheel that names what it moves in its car's model, shown by a renderer whose binding moves none. */
    private sayUnmoved(info: DefinedEntityInfo): void {
        for (const { key, mesh } of wheelsWithMeshes(info)) {
            console.error(new PurrError("PWB0011", `${info.name}.${key} moves "${mesh}", and this renderer's binding moves no wheels. ` +
                `Leave \`mesh\` out and place the wheel in a @view by its worldPose(), or give the binding a makeParts, as @purrnet/three has.`).message);
        }
    }

    /** The model showing `entity`, or undefined, as for one that is an instance. */
    modelOf(entity: Entity): Model | undefined {
        const shown = this.entity(entity, "modelOf").shown as Shown<Model> | undefined;
        return shown?.by ? shown.object : undefined;
    }

    override close(): void {
        for (const shown of this.shown) this.drop(shown);
        this.shown.length = this.viewed.length = 0;
        for (const { model } of this.instancing) {
            this.detach(model.object);
            model.dispose();
        }
        this.instancing.length = 0;
        super.close();
    }

    /**
     * Places the frame's models. Which there are and what each is in is worked out when the packet's entities, or which of
     * them have a component the page gave a model for, aren't what they were; every frame puts each model back where the
     * match has it, whatever the page did with it, and makes another for one it destroyed. What's gone keeps its model till the handlers have run, as one of those
     * may hear why it went.
     */
    protected override placeFrame(packet: FramePacket): void {
        if (this.factories.length) this.parts?.ready();
        for (let i = this.shown.length - 1; i >= 0; i--) {
            if (!this.destroyed(this.shown[i]!.object)) continue;
            this.takeOut(this.shown[i]!);
            this.arrangement = -1;
        }
        if (this.rearranged(packet)) {
            this.collectModels(packet);
            this.attachParents();
            this.leaving = true;
            this.arrangement = packet.arrangement;
            this.under = this.root;
            for (const factory of this.factories) factory.version = packet.rowsOf(factory.type).version;
        } else {
            for (const shown of this.shown) {
                if (this.modelParent(shown.object) === shown.under) continue;
                this.attachParents(); // The page took one elsewhere
                break;
            }
        }
        this.placeModels(packet);
        if (this.instancing.length) this.placeInstances(packet);
    }

    /** The rest of the frame, once its handlers have run: takes out what's gone, and runs the @view methods. */
    private show(packet: FramePacket): void {
        if (this.rearranged(packet)) this.placeFrame(packet); // A handler gave a component a model
        if (this.leaving) this.dropUnseen();
        this.leaving = false;
        const viewed = this.viewed;
        for (let i = 0; i < viewed.length; i++) {
            const { views, object } = viewed[i]!;
            for (const view of views) {
                const of = view.of as unknown as Record<string, (model: Model) => void>;
                for (const name of view.names) of[name]!.call(of, object);
            }
        }
        for (const { views } of this.instancing) {
            for (let i = 0; i < views.length; i++) {
                const of = views[i]!.of as unknown as Record<string, () => void>;
                for (const name of views[i]!.names) of[name]!.call(of);
            }
        }
    }

    private rearranged(packet: FramePacket): boolean {
        if (packet.arrangement !== this.arrangement || this.root !== this.under) return true;
        for (const factory of this.factories) if (packet.rowsOf(factory.type).version !== factory.version) return true;
        return false;
    }

    /** The models: made for entities seen for the first time, and for those that another call shows now. */
    private collectModels(packet: FramePacket): void {
        const pass = ++this.passes;
        if (this.instancing.length && this.instancedIn.length < packet.entities.length) {
            this.instancedIn = new Int32Array(packet.entities.length * 2);
        }
        for (const factory of this.factories) {
            if (factory.instances) {
                this.collectInstances(packet, factory, factory.instances);
                continue;
            }
            const entities = packet.entitiesWith(factory.type, this.with);
            for (let i = 0; i < entities.length; i++) {
                const entity = entities[i]!;
                if (this.instancedIn[entity.row] === pass) continue; // An earlier call's
                let shown = entity.shown as Shown<Model> | undefined;
                if (shown && shown.by !== factory && !(shown.by && shown.seen === pass)) {
                    this.takeOut(shown); // Of a component it hasn't any more, or a group from when nothing showed it
                    shown = undefined;
                }
                if (!shown) {
                    const defObj = factory.defined ? this.definedObjectOf(factory.defined, entity) : null;
                    const of = factory.simulated ? this.objectOf(factory.simulated, entity) : null;
                    const object: unknown = factory.create!(defObj ?? of ?? entity);
                    this.atHand(); // The page's code may have sent a command
                    if (!this.isModel(object)) {
                        throw new PurrError("PWB0011", `models(${factory.name}, ...) must return ${this.modelKind}, not ${described(object)}`);
                    }
                    // The object's own class's views (its own and those above it): a Harvester's under models(Unit),
                    // or every Simulated component's views under models(Crate)
                    const views: { readonly of: Simulated; readonly names: readonly string[] }[] = [];
                    if (of) {
                        const names = simulatedInfo(of.constructor, "models")?.views ?? [];
                        if (names.length) views.push({ of, names });
                    } else if (factory.defined) {
                        for (const v of factory.defined.views) {
                            if (v.names.length) views.push({ of: this.objectOf(v.simulated, entity), names: v.names });
                        }
                    }
                    shown = this.showWith(entity, object, factory, views);
                    if (views.length) this.viewed.push(shown);
                }
                shown.seen = pass;
            }
        }
    }

    /** A kind drawn by instances: which of its entities they are, and their @view methods. */
    private collectInstances(packet: FramePacket, factory: Factory<Model>, instances: Instances<Model>): void {
        const pass = this.passes, { views } = instances;
        const entities = packet.entitiesWith(factory.type, instances.entities);
        instances.arrange();
        views.length = 0;
        // Its class's @view methods, or those of any class under it
        const type = factory.simulated;
        const viewed = !!type && boundClasses.some(bound => bound.info.views.length > 0 && (bound.type === type || bound.type.prototype instanceof type));
        const animated = this.animatedType >= 0 && packet.sectionByType[this.animatedType] !== undefined;
        for (let i = 0; i < entities.length; i++) {
            const entity = entities[i]!, shown = entity.shown as Shown<Model> | undefined;
            if (this.instancedIn[entity.row] === pass || (shown?.by && shown.seen === pass)) {
                instances.drawn[i] = 0; // An earlier call shows it
                continue;
            }
            if (animated && packet.valueOf(this.animatedType, entity) >= 0) {
                throw new PurrError("PWB0011", `instances(${factory.name}, ...): an entity of ${factory.name} has an animator, which moves the bones of a ` +
                    `model, and an instance has none. Show it with sim.models(${factory.name}, ...).`);
            }
            this.instancedIn[entity.row] = pass;
            if (shown?.by) this.takeOut(shown); // What a later call showed it with, before it was one of these
            if (viewed) {
                const of = this.objectOf(type, entity), { names } = this.viewsOf(of.constructor, factory.name);
                if (names.length) views.push({ of, names });
            }
            for (const view of factory.defined?.views ?? []) {
                if (view.names.length) views.push({ of: this.objectOf(view.simulated, entity), names: view.names });
            }
        }
    }

    /** The `@view` methods of a class that `shown`'s instances are of, once each of them is known to take no model. */
    private viewsOf(of: Function, shown: string): { readonly names: readonly string[] } {
        let views = this.instanceViews.get(of);
        if (!views) {
            this.checkViews(of, shown);
            this.instanceViews.set(of, views = { names: simulatedInfo(of, "instances")!.views });
        }
        return views;
    }
    private readonly instanceViews = new Map<Function, { readonly names: readonly string[] }>();

    private showWith(entity: PacketEntity, object: Model, by: Factory<Model> | null, views: Shown<Model>["views"]): Shown<Model> {
        const shown: Shown<Model> = {
            entity, object, under: this.root, by, seen: this.passes, views,
            boneLookup: null, bones: null, boneCount: 0, boneController: -1, boneLayout: 0, boneWait: 0, parts: null, partsOf: -1,
        };
        this.standing.add(object);
        entity.shown = shown;
        this.shown.push(shown);
        return shown;
    }

    /** Each model's parents, which carry it as they move: the page's own model, or a group for one with none. */
    private attachParents(): void {
        const pass = this.passes, root = this.root;
        for (const shown of this.shown) {
            if (shown.seen !== pass || !shown.by) continue;
            let child = shown;
            for (let parent = child.entity.parent; parent; parent = parent.parent) {
                const up = parent.shown as Shown<Model> | undefined ?? this.showWith(parent, this.makeGroup(), null, []);
                up.seen = pass;
                child.under = up.object;
                if (this.modelParent(child.object) !== up.object) {
                    // A hierarchy reversal can put the new parent below us in the previous frame.
                    for (let at = this.modelParent(up.object); at; at = this.modelParent(at)) {
                        if (at === child.object) { this.detach(up.object); break; }
                    }
                    this.attach(up.object, child.object);
                }
                child = up;
            }
            child.under = root;
            if (this.modelParent(child.object) !== root) this.attach(root, child.object);
        }
    }

    /** What's gone: destroyed, or no longer shown. */
    private dropUnseen(): void {
        const pass = this.passes;
        let gone = false;
        for (const shown of this.shown) {
            if (shown.seen === pass) continue;
            this.drop(shown);
            gone = true;
        }
        if (!gone) return;
        keepSeen(this.shown, pass);
        keepSeen(this.viewed, pass);
    }

    /** Takes out one model alone, before what else is gone. */
    private takeOut(shown: Shown<Model>): void {
        this.drop(shown);
        this.shown.splice(this.shown.indexOf(shown), 1);
        const viewed = this.viewed.indexOf(shown);
        if (viewed >= 0) this.viewed.splice(viewed, 1);
    }

    private drop(shown: Shown<Model>): void {
        this.discard(shown.object);
        shown.entity.shown = undefined;
    }

    /** Each at its Transform this frame, blended between ticks, or its Box3D.Body's or Box2D.Body's place. */
    private placeModels(packet: FramePacket): void {
        const view = packet.view;
        if (!view) return;
        const transforms = this.transformType >= 0 ? packet.sectionByType[this.transformType] : undefined;
        const index = transforms ? packet.rowsOf(this.transformType).index : NO_ROWS;
        const floats = floatsOf(view);
        const first = transforms ? transforms.values >> 2 : 0, stride = transforms ? transforms.stride >> 2 : 0;
        const posed = this.animatedLocalType >= 0 && packet.localSections.has(this.animatedLocalType);
        const shown = this.shown, parts = this.parts, leaving = this.leaving, pass = this.passes;
        for (let i = 0; i < shown.length; i++) {
            const each = shown[i]!, { entity, object } = each;
            if (leaving && each.seen !== pass) continue; // Its row is another's
            const at = index[entity.row] ?? -1;
            // Packet Transform stores local TRS, even on the frame the parent changes.
            if (at >= 0) {
                const place = first + at * stride;
                this.placeAt(object, floats, place, place + 3, place + 7);
            } else this.placeBody(packet, entity, object, floats);
            if (posed) this.applyBones(packet, each, floats);
            if (!parts) continue;
            if (each.partsOf !== parts.version) {
                each.parts = each.by ? parts.of(packet, entity) : null;
                each.partsOf = parts.version;
            }
            if (each.parts) parts.place(packet, entity, object, each.parts);
        }
    }

    /** Each kind's one object in the root, and its instances where the match has them. */
    private placeInstances(packet: FramePacket): void {
        if (!packet.view) return;
        const floats = floatsOf(packet.view), root = this.root;
        for (const instances of this.instancing) {
            const { object } = instances.model;
            if (this.modelParent(object) !== root) this.attach(root, object);
            instances.put(packet, floats, this.places);
        }
    }

    /** Where `entity` is in its parent, as placeModels places its model: ten numbers of `into`. */
    private readPlace(packet: FramePacket, entity: PacketEntity, floats: Float32Array, into: Float64Array): void {
        const at = this.transformType >= 0 ? packet.valueOf(this.transformType, entity) >> 2 : -1;
        if (at >= 0) {
            for (let i = 0; i < 10; i++) into[i] = floats[at + i]!;
            return;
        }
        into.set(AT_REST);
        const b3 = this.body3dPosOffset >= 0 && this.body3dRotOffset >= 0 ? packet.valueOf(this.body3dType, entity) : -1;
        const b2 = b3 < 0 && this.body2dPosOffset >= 0 && this.body2dAngleOffset >= 0 ? packet.valueOf(this.body2dType, entity) : -1;
        if (b3 >= 0) {
            for (let i = 0; i < 3; i++) into[i] = floats[((b3 + this.body3dPosOffset) >> 2) + i]!;
            for (let i = 0; i < 4; i++) into[3 + i] = floats[((b3 + this.body3dRotOffset) >> 2) + i]!;
        } else if (b2 >= 0) {
            for (let i = 0; i < 2; i++) into[i] = floats[((b2 + this.body2dPosOffset) >> 2) + i]!;
            const half = floats[(b2 + this.body2dAngleOffset) >> 2]! * 0.5;
            into[5] = Math.sin(half);
            into[6] = Math.cos(half);
        }
    }

    /** One with no Transform, at its physics body's place. */
    private placeBody(packet: FramePacket, entity: PacketEntity, model: Model, floats: Float32Array): void {
        const b3 = this.body3dType >= 0 && this.body3dPosOffset >= 0 && this.body3dRotOffset >= 0
            ? packet.valueOf(this.body3dType, entity) : -1;
        if (b3 >= 0) {
            this.placeAt(model, floats, (b3 + this.body3dPosOffset) >> 2, (b3 + this.body3dRotOffset) >> 2, -1);
            return;
        }
        const b2 = this.body2dType >= 0 && this.body2dPosOffset >= 0 && this.body2dAngleOffset >= 0
            ? packet.valueOf(this.body2dType, entity) : -1;
        if (b2 >= 0) {
            const p = (b2 + this.body2dPosOffset) >> 2;
            const half = floats[(b2 + this.body2dAngleOffset) >> 2]! * 0.5;
            this.move(model, floats[p]!, floats[p + 1]!, 0, 0, 0, Math.sin(half), Math.cos(half));
        }
    }

    /**
     * @internal Places `model` by the packet's floats: its position from `p`, its rotation from `r` and its scale from `s`, or
     * the page's own scale where that's -1 (a body has none). A binding whose renderer reads them from an array itself
     * overrides it, and then no number is handed from function to function, for which V8 may make an object of each.
     */
    protected placeAt(model: Model, f: Float32Array, p: number, r: number, s: number): void {
        this.move(model, f[p]!, f[p + 1]!, f[p + 2]!, f[r]!, f[r + 1]!, f[r + 2]!, f[r + 3]!);
        if (s >= 0) this.resize(model, f[s]!, f[s + 1]!, f[s + 2]!);
    }

    /** Which controller an animator's bones are of, by its number in the running build. */
    private controllerAt(v: DataView, localAt: number): number {
        const at = localAt + this.animControllerOffset;
        if (this.animControllerOffset < 0) return -1;
        return this.animControllerSize === 1 ? v.getUint8(at) : this.animControllerSize === 2 ? v.getUint16(at, true) : v.getUint32(at, true);
    }

    /** Applies deterministic `Animator.Animated` bone poses (`view Shown`) onto the model's matching parts. */
    private applyBones(packet: FramePacket, shown: Shown<Model>, floats: Float32Array): void {
        if (this.animPoseOffset < 0 || this.animPoseElem !== 40 || !packet.view) return;
        const v = packet.view;
        const localAt = packet.valueOf(this.animatedLocalType, shown.entity, true);
        if (localAt < 0) return;
        const poseEntry = packet.entry(v.getUint32(localAt + this.animPoseOffset, true));
        if (!poseEntry || poseEntry.length < 40) return;
        const bcount = Math.floor(poseEntry.length / 40);
        if (shown.boneWait && --shown.boneWait === 0) {
            shown.bones = null;
            shown.boneLookup = null;
        }
        const controller = this.controllerAt(v, localAt);
        if (!shown.bones || shown.boneCount !== bcount || shown.boneController !== controller || shown.boneLayout !== this.animLayout) {
            const lookup = shown.boneLookup ??= this.bonesOf(shown.object);
            const resolved: (Model | null)[] = new Array(bcount).fill(null);
            if (this.animBonesOffset >= 0 && this.animBonesElem > 0) {
                const namesEntry = packet.entry(v.getUint32(localAt + this.animBonesOffset, true));
                if (namesEntry) {
                    const ncount = Math.min(bcount, Math.floor(namesEntry.length / this.animBonesElem));
                    for (let i = 0; i < ncount; i++) {
                        const strEntry = packet.entry(v.getUint32(namesEntry.at + i * this.animBonesElem, true));
                        if (!strEntry) continue;
                        const name = this.textDecoder.decode(
                            new Uint8Array(v.buffer, v.byteOffset + strEntry.at, strEntry.length).slice(),
                        );
                        resolved[i] = lookup.get(name) ?? null;
                    }
                }
            }
            shown.bones = resolved;
            shown.boneWait = resolved.some(bone => bone) ? 0 : 10;
            shown.boneCount = bcount;
            shown.boneController = controller;
            shown.boneLayout = this.animLayout;
        }
        const bones = shown.bones;
        for (let i = 0; i < bcount; i++) {
            const bone = bones[i];
            const at = (poseEntry.at >> 2) + i * 10;
            if (bone) this.placeAt(bone, floats, at, at + 3, at + 7);
        }
    }
}

/** Those of `all` seen in `pass`, in the same order and the same array. */
function keepSeen(all: Shown<unknown>[], pass: number): void {
    let kept = 0;
    for (const shown of all) if (shown.seen === pass) all[kept++] = shown;
    all.length = kept;
}

/** The wheels of an entity that name what they move in its model. */
function wheelsWithMeshes(info: DefinedEntityInfo): { readonly key: string; readonly mesh: string }[] {
    const def = boundEntities.find(bound => bound.info === info)?.def;
    return info.slots.flatMap(({ key, componentName }) => {
        const mesh = componentName === "Box3D.Wheel" ? (def?.components[key] as { readonly mesh?: string } | undefined)?.mesh : undefined;
        return mesh === undefined ? [] : [{ key, mesh }];
    });
}

const NO_ROWS = new Int32Array(0);
/** The place of an entity the match gives none: a position, a rotation and a scale. */
const AT_REST = [0, 0, 0, 0, 0, 0, 1, 1, 1, 1];
const littleEndian = new Uint8Array(new Uint16Array([1]).buffer)[0] === 1;

/** The packet as f32s, which its values are laid out by: in place where this machine reads them so, and else a copy. */
function floatsOf(view: DataView): Float32Array {
    const count = view.byteLength >> 2;
    if (littleEndian && (view.byteOffset & 3) === 0) return new Float32Array(view.buffer, view.byteOffset, count);
    const floats = new Float32Array(count);
    for (let i = 0; i < count; i++) floats[i] = view.getFloat32(i * 4, true);
    return floats;
}
