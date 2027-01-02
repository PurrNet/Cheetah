// The simulated classes of a TypeScript program, as the lowering reads them: each class
// that extends Simulated or Input, its fields, statics and methods, and what each method is.

import ts from "@typescript/typescript6";
import type { None } from "./maybe.js";
import type { Holds } from "./page-types.js";
import { BUILTIN, ENGINE, GENERIC, LEADING, WORDS } from "./words.g.js";

/** A type the match holds. */
/**
 * Goes before each name of the physics package's that the lowering writes, so that a game's own `Hit` or `Box` isn't
 * taken for it: Out.settle writes the name alone, or with its package where the game has one of that name.
 */
export const PACKAGE = "purrPackage__";

export type PType =
    | { readonly k: "shared"; readonly name: string }
    /** A struct declared in TypeScript, `type Cell = { x: i32; y: i32 }`: a value the match copies where TypeScript would share it. */
    | { readonly k: "struct"; readonly of: SimStruct }
    | { readonly k: "float" }
    | { readonly k: "int" }
    | { readonly k: "bool" }
    | { readonly k: "vec2" }
    | { readonly k: "vec3" }
    | { readonly k: "int3" }
    | { readonly k: "quat" }
    | { readonly k: "player" }
    | { readonly k: "enum"; readonly of: ts.EnumDeclaration }
    | { readonly k: "void" }
    | { readonly k: "geoMesh" }
    | { readonly k: "geoBounds" }
    | { readonly k: "navMesh" }
    | { readonly k: OwnEnumKind }
    | { readonly k: "navPath" }
    | { readonly k: "navHit" }
    | { readonly k: "navNearest" }
    | { readonly k: "navGround" }
    /** What `Navigation.setObstacle` is given: a whole Navigation.Obstacle, which nothing the match keeps can hold. */
    | { readonly k: "obstacleSettings" }
    /** One of what `Navigation.setLinks` is given: a Navigation.LinkInfo. */
    | { readonly k: "linkSettings" }
    /** The link an agent is on, or the next on its way: PurrLinkData (links.ts). */
    | { readonly k: "linkData" }
    | { readonly k: "chunk" }
    | { readonly k: "audience" }
    | { readonly k: "visibilityGroup" }
    | { readonly k: "animator" }
    | { readonly k: "animStateInfo" }
    | { readonly k: "animTransitionInfo" }
    /** Text: TypeScript's string, Purr's. */
    | { readonly k: "text" }
    /** A list, TypeScript's `T[]`: a value the match copies where TypeScript would share it. */
    | { readonly k: "list"; readonly of: PType }
    /** A map, TypeScript's `Map<K, V>`: insertion-ordered, copied where TypeScript would share it. */
    | { readonly k: "map"; readonly key: PType; readonly value: PType }
    /** A set, TypeScript's `Set<T>`: insertion-ordered, copied where TypeScript would share it. */
    | { readonly k: "set"; readonly of: PType }
    | { readonly k: "entity"; readonly of: SimClass | null }
    | { readonly k: "devices" }
    /** `devices.camera` and `devices.screen`: the page's camera, the local singleton PurrPageCamera an input's Sample takes. */
    | { readonly k: "camera" }
    | { readonly k: "screen" }
    /** A ray, as `camera.pointerRay()` gives it: PurrRay. */
    | { readonly k: "ray" }
    /** A player's camera, as `PlayerCamera.of(player)` gives it: PurrPlayerCamera. */
    | { readonly k: "playerCamera" }
    | { readonly k: "input"; readonly of: SimClass }
    /** An event: one of Events' (`of` null), a physics event (`physics`: 2 | 3), or a class that extends MatchEvent. */
    | { readonly k: "event"; readonly name: string; readonly of: SimClass | null; readonly physics?: 2 | 3 }
    /** Physics BodyType enum ("static" | "kinematic" | "dynamic"). */
    | { readonly k: "bodyType" }
    /** Which wheels a Physics3D.Car's engine turns ("rear" | "front" | "all"). */
    | { readonly k: "carDrive" }
    /** Physics RayHit struct (3D or 2D), or what a wheel stands on (`wheel`: Physics3D.WheelHit). Null where it has no entity. */
    | { readonly k: "rayHit"; readonly dim: 2 | 3; readonly wheel?: true }
    /** A built-in physics component parameter (e.g. `body: Physics3D.Body`, `box: Physics2D.BoxCollider`). */
    | { readonly k: "physicsComp"; readonly dim: 2 | 3; readonly name: string; readonly purr: string }
    /** A Physics3D.WheelCollider: a part of its car, an entity of its own, so a value of it is a reference (wheels.ts). */
    | { readonly k: "wheel" }
    /** A PurrNavMeshAgent, a PurrNavMeshObstacle or a PurrNavMeshLink: a reference to the entity it's on (agents.ts, obstacles.ts, links.ts). */
    | { readonly k: NavKind }
    /** A handle to an entity of a `defineEntity` bundle. */
    | { readonly k: "defined"; readonly of: SimEntity }
    /** A value that may be missing, `aim?: Vec3`, `best: number | null`: Purr's `T?`. A place's type, and no value's: what is read of one is `of`, and may be missing (Value.optional). */
    | { readonly k: "maybe"; readonly of: PType; readonly none: None };

/** What an entity has one of on the match's ground: a PurrNavMeshAgent, a PurrNavMeshObstacle, a PurrNavMeshLink. */
export type NavKind = "agent" | "obstacle" | "link";

/** An enum of @purrnet/cheetah's that is a package's: each of its names in the package's words, the package's zero first. */
export interface OwnEnum {
    readonly said: string;
    readonly purr: string;
    readonly names: Readonly<Record<string, string>>;
}

export type OwnEnumKind = "navPathStatus" | "navAvoidance" | "navObstacleShape" | "behaviorStatus";

export const OWN_ENUMS: Readonly<Record<OwnEnumKind, OwnEnum>> = {
    navPathStatus: { said: "PathStatus", purr: "Navigation.PathStatus", names: { Complete: "Complete", Partial: "Partial", Invalid: "Invalid" } },
    navAvoidance: {
        said: "ObstacleAvoidanceType", purr: "Navigation.Avoidance",
        names: {
            NoObstacleAvoidance: "None", LowQualityObstacleAvoidance: "Low", MedQualityObstacleAvoidance: "Medium", GoodQualityObstacleAvoidance: "Good",
            HighQualityObstacleAvoidance: "High",
        },
    },
    navObstacleShape: { said: "NavMeshObstacleShape", purr: "Navigation.ObstacleShape", names: { Box: "Box", Capsule: "Round" } },
    behaviorStatus: { said: "BehaviorStatus", purr: "BehaviorTrees.Status", names: { Running: "Running", Success: "Success", Failure: "Failure" } },
};

/** The enum of @purrnet/cheetah's that `type` is, or undefined. */
export function ownEnum(type: PType): OwnEnum | undefined {
    return Object.hasOwn(OWN_ENUMS, type.k) ? OWN_ENUMS[type.k as OwnEnumKind] : undefined;
}

/** Whether `type` is an enum: the game's own, or one of @purrnet/cheetah's. */
export function isEnum(type: PType): boolean {
    return type.k === "enum" || Object.hasOwn(OWN_ENUMS, type.k);
}

/** The enum that is called `name`, as ownName has it. */
export function ownEnumNamed(name: string | undefined): (PType & { readonly k: OwnEnumKind }) | undefined {
    if (name === "NavPathStatus") name = "PathStatus"; // (What navigation.ts calls it)
    const said = name?.replace(/^Navigation\./, "");
    const k = (Object.keys(OWN_ENUMS) as OwnEnumKind[]).find(k => OWN_ENUMS[k].said === said);
    return k && { k };
}

/** An enum's names, as a message lists them. */
export function ownEnumNames({ names }: OwnEnum): string {
    return Object.keys(names).join(", ").replace(/, ([^,]*)$/, " or $1");
}

export const FLOAT: PType = { k: "float" };
export const INT: PType = { k: "int" };
export const BOOL: PType = { k: "bool" };
export const VEC2: PType = { k: "vec2" };
export const VEC3: PType = { k: "vec3" };
export const INT3: PType = { k: "int3" };
export const QUAT: PType = { k: "quat" };
export const PLAYER: PType = { k: "player" };
export const VOID: PType = { k: "void" };
export const TEXT: PType = { k: "text" };
export const BODY_TYPE: PType = { k: "bodyType" };
export const CAR_DRIVE: PType = { k: "carDrive" };
export const GEO_MESH: PType = { k: "geoMesh" };
export const GEO_BOUNDS: PType = { k: "geoBounds" };
export const NAV_MESH: PType = { k: "navMesh" };
export const NAV_PATH_STATUS: PType = { k: "navPathStatus" };
export const NAV_AVOIDANCE: PType = { k: "navAvoidance" };
export const NAV_OBSTACLE_SHAPE: PType = { k: "navObstacleShape" };
export const NAV_PATH: PType = { k: "navPath" };
export const NAV_HIT: PType = { k: "navHit" };
export const NAV_NEAREST: PType = { k: "navNearest" };
export const NAV_GROUND: PType = { k: "navGround" };
export const OBSTACLE_SETTINGS: PType = { k: "obstacleSettings" };
export const LINK_SETTINGS: PType = { k: "linkSettings" };
export const LINK_DATA: PType = { k: "linkData" };
export const CHUNK: PType = { k: "chunk" };
export const AUDIENCE: PType = { k: "audience" };
export const VISIBILITY_GROUP: PType = { k: "visibilityGroup" };
export const BEHAVIOR_STATUS: PType = { k: "behaviorStatus" };
export const ANIMATOR: PType = { k: "animator" };
export const ANIM_STATE_INFO: PType = { k: "animStateInfo" };
export const ANIM_TRANSITION_INFO: PType = { k: "animTransitionInfo" };
export const PLAYER_CAMERA: PType = { k: "playerCamera" };
export const WHEEL: PType = { k: "wheel" };
export const NAV: Readonly<Record<NavKind, PType>> = { agent: { k: "agent" }, obstacle: { k: "obstacle" }, link: { k: "link" } };

/** Whether a value of `type` is an agent, an obstacle or a link. */
export function isNav(type: PType): type is PType & { readonly k: NavKind } {
    return isNavKind(type.k);
}

export function isNavKind(kind: string | undefined): kind is NavKind {
    return kind !== undefined && Object.hasOwn(NAV, kind);
}

/** A Map or Set key type as Purr writes it (entities are plain `Entity`, not `Entity<T>`). */
export function purrKeyType(type: PType): string {
    return type.k === "entity" || type.k === "defined" ? "Entity" : purrType(type);
}

/** The type as Purr writes it. */
export function purrType(type: PType): string {
    switch (type.k) {
    case "float": return "float";
    case "int": return "int";
    case "bool": return "bool";
    case "vec2": return "float2";
    case "vec3": return "float3";
    case "int3": return "int3";
    case "quat": return "quaternion";
    case "player": return "PlayerID";
    case "enum": return purrTypeName(type.of.name.text);
    case "void": return "void";
    case "shared": return type.name;
    case "struct": return type.of.name;
    case "geoMesh": return "Geometry.Mesh";
    case "geoBounds": return "Geometry.Bounds";
    case "navMesh": return "Navigation.NavMesh";
    case "navPathStatus": case "navAvoidance": case "navObstacleShape": case "behaviorStatus": return OWN_ENUMS[type.k].purr;
    case "navPath": return "PurrNavPath";
    case "navHit": return "PurrNavHit";
    case "navNearest": return "PurrNavNearest";
    case "navGround": return "PurrNavGround";
    case "obstacleSettings": return "Navigation.Obstacle";
    case "linkSettings": return "Navigation.LinkInfo";
    case "linkData": return "PurrLinkData";
    case "chunk": return "Chunks.Chunk";
    case "audience": return "Audience";
    case "visibilityGroup": return "VisibilityGroup";
    case "animator": return "Animator.Animated";
    case "animStateInfo": return "Animator.StateInfo";
    case "animTransitionInfo": return "Animator.TransitionInfo";
    case "text": return "string";
    case "list": return `List<${purrType(type.of)}>`;
    case "map": return `Map<${purrKeyType(type.key)}, ${purrType(type.value)}>`;
    case "set": return `Set<${purrKeyType(type.of)}>`;
    case "entity": return type.of ? `Entity<${type.of.name}>` : "Entity";
    case "devices": return "Devices";
    case "camera": case "screen": return "PurrPageCamera";
    case "ray": return "PurrRay";
    case "playerCamera": return "PurrPlayerCamera";
    case "input": return type.of.name;
    case "event": return type.physics ? PACKAGE + type.name : type.name;
    case "bodyType": return `${PACKAGE}BodyType`;
    case "carDrive": return "Box3D.CarDrive";
    case "rayHit": return type.wheel ? "Box3D.WheelGround" : `${PACKAGE}RayHit`;
    case "physicsComp": return PACKAGE + type.purr;
    case "wheel": return "Entity<Box3D.Wheel>";
    case "agent": return "Entity<Navigation.Agent>";
    case "obstacle": return "Entity<Navigation.Obstacle>";
    case "link": return "Entity<Navigation.Link>";
    case "defined": return `Entity<${type.of.name}>`;
    case "maybe": return `${purrType(type.of)}?`;
    }
}

/** The type as TypeScript's author would say it, in a message. */
export function spoken(type: PType): string {
    switch (type.k) {
    case "float": return "a number";
    case "int": return "an i32";
    case "bool": return "a boolean";
    case "vec2": return "a Vec2";
    case "vec3": return "a Vec3";
    case "int3": return "an Int3";
    case "quat": return "a Quat";
    case "player": return "a PlayerID";
    case "enum": return `a ${type.of.name.text} value`;
    case "void": return "nothing";
    case "shared": return type.name;
    case "struct": return articled(type.of.said);
    case "geoMesh": return "a Geometry.Mesh";
    case "geoBounds": return "a Geometry.Bounds";
    case "navMesh": return "a Navigation.NavMesh";
    case "navPathStatus": case "navAvoidance": case "navObstacleShape": case "behaviorStatus": return articled(OWN_ENUMS[type.k].said);
    case "navPath": return "a Navigation.Path";
    case "navHit": return "a Navigation.Hit";
    case "navNearest": return "a Navigation.NearestPoint";
    case "navGround": return "a Navigation.GroundPoint";
    case "obstacleSettings": return "an obstacle's settings";
    case "linkSettings": return "a link's settings";
    case "linkData": return "an OffMeshLinkData";
    case "chunk": return "a Chunk";
    case "audience": return "an Audience";
    case "visibilityGroup": return "a VisibilityGroup";
    case "animator": return "a PurrAnimator";
    case "animStateInfo": return "an AnimatorStateInfo";
    case "animTransitionInfo": return "an AnimatorTransitionInfo";
    case "text": return "a string";
    case "list": return `a list of ${type.of.k === "linkSettings" ? "links' settings" : `${spoken(type.of).replace(/^an? /, "")}s`}`;
    case "map": return "a Map";
    case "set": return "a Set";
    case "entity": return type.of ? `a ${type.of.name}` : "an entity";
    case "devices": return "the devices";
    case "camera": return "the camera";
    case "screen": return "the screen";
    case "ray": return "a Ray";
    case "playerCamera": return "a PlayerCamera";
    case "input": return `a ${type.of.name}`;
    case "event": return type.of ? `a ${type.name}` : type.physics ? `a Physics${type.physics}D.${type.name}` : `an Events.${type.name}`;
    case "bodyType": return "a BodyType";
    case "carDrive": return "a Physics3D.CarDrive";
    case "rayHit": return `a Physics${type.dim}D.${type.wheel ? "WheelHit" : "RayHit"}`;
    case "physicsComp": return `a Physics${type.dim}D.${type.name}`;
    case "wheel": return "a Physics3D.WheelCollider";
    case "agent": return "a PurrNavMeshAgent";
    case "obstacle": return "a PurrNavMeshObstacle";
    case "link": return "a PurrNavMeshLink";
    case "defined": return `a ${type.of.name}`;
    case "maybe": return `${spoken(type.of)} or ${type.none === "undefined" ? "undefined" : "null"}`;
    }
}

/** A name with its article: a Cell, an Input. */
export function articled(name: string): string {
    return `${/^[AEIOUaeiou]/.test(name) ? "an" : "a"} ${name}`;
}

export function sameType(a: PType, b: PType): boolean {
    if (a.k !== b.k) return false;
    if (a.k === "shared" && b.k === "shared") return a.name === b.name;
    if (a.k === "struct" && b.k === "struct") return a.of === b.of;
    if (a.k === "enum" && b.k === "enum") return a.of === b.of;
    if (a.k === "entity" && b.k === "entity") return a.of === b.of;
    if (a.k === "input" && b.k === "input") return a.of === b.of;
    if (a.k === "event" && b.k === "event") return a.name === b.name && a.physics === b.physics;
    if (a.k === "list" && b.k === "list") return sameType(a.of, b.of);
    if (a.k === "map" && b.k === "map") return sameType(a.key, b.key) && sameType(a.value, b.value);
    if (a.k === "set" && b.k === "set") return sameType(a.of, b.of);
    if (a.k === "rayHit" && b.k === "rayHit") return a.dim === b.dim && a.wheel === b.wheel;
    if (a.k === "physicsComp" && b.k === "physicsComp") return a.dim === b.dim && a.name === b.name;
    if (a.k === "defined" && b.k === "defined") return a.of === b.of;
    if (a.k === "maybe" && b.k === "maybe") return sameType(a.of, b.of);
    return true;
}

/** Whether two fields of these are the same in all that a class sees of them: a value that may be null is no other's that may be undefined. */
export function sameKept(a: PType, b: PType): boolean {
    return sameType(a, b) && (a.k !== "maybe" || b.k !== "maybe" || a.none === b.none);
}

/**
 * A struct declared in TypeScript: `type Cell = { x: i32; y: i32 }`, or an interface of that
 * shape. Its name and its fields' are Purr's too, since the page reads its values by them.
 */
export interface SimStruct {
    readonly name: string;
    /** Its name in a message: `name`, or for one of @purrnet/cheetah's own the name it exports it as. */
    readonly said: string;
    /** One of @purrnet/cheetah's own (Physics3D.WheelFrictionCurve), and whether the game declares it or a package has it. */
    readonly own?: "game" | "package";
    readonly node: ts.TypeAliasDeclaration | ts.InterfaceDeclaration | ts.ClassDeclaration;
    /** A plain class of the game's (`class Machine { state = 0; go(next: i32): void { ... } }`): how one is made, and its methods. */
    readonly plain?: SimPlain;
    /** Where the class is one of several under a base class or an interface (`abstract class WolfState`), or may be null: one struct for them all. */
    readonly family?: SimFamily;
    /** In the order they're written. Filled as it is read, so a struct may hold a list of itself. */
    readonly fields: SimStructField[];
    /** Something of it was refused, where it is declared: what uses it says nothing more. */
    broken: boolean;
    readonly doc: string;
}

/**
 * A base class or an interface and the classes under it, kept as one struct named for it: which class the value is of,
 * and every class's fields side by side. One no class of the value's has stays zero, so equal values are equal bytes.
 */
export interface SimFamily {
    /** The field that says which: 0 is null, and `kinds[n - 1]` is n. */
    readonly tag: string;
    /** Every class and interface of it, by its declaration. */
    readonly members: ReadonlyMap<ts.Node, SimPlain>;
    /** The classes one can be made of, in the files' order. */
    readonly kinds: readonly SimPlain[];
}

/** What a plain class has beside its fields. Its methods take the value first, `mut` where they change it. */
export interface SimPlain {
    /** The struct the match keeps one as: the family's where it is of one. */
    readonly struct: SimStruct;
    /** The class it extends. */
    readonly above: SimPlain | null;
    /** The names of the fields one has, those above it too. */
    readonly has: ReadonlySet<string>;
    /** Its methods, read once the code calls one (Classes.plainMethods). It is no entity's: it has no fields of its own. */
    readonly cls: SimClass;
    /** Each field's starting value, a constant, by the field's name. */
    readonly starts: ReadonlyMap<string, ts.Expression>;
    /** What `new Machine(...)` runs after those: null where the class has no constructor of its own. */
    readonly maker: SimMethod | null;
    /** The constructor's parameters that are fields too (`constructor(private state: i32)`). */
    readonly kept: ReadonlySet<string>;
}

export interface SimStructField {
    readonly name: string;
    readonly type: PType;
    readonly node: ts.Node;
    readonly doc: string;
}

/** Whether a wheel, an agent, an obstacle or a link is anywhere in `type`, and which: what the match can't keep, since a method asks for its own and has another's from its entity. */
export function holdsPart(type: PType): "wheel" | NavKind | null {
    switch (type.k) {
    case "wheel": case "agent": case "obstacle": case "link": return type.k;
    case "list": case "set": return holdsPart(type.of);
    case "map": return holdsPart(type.key) ?? holdsPart(type.value);
    default: return null;
    }
}

/**
 * Whether a value of `type` holds text or a container, itself or in a struct's field: what purr changes whole in a
 * list's element, and what an input can't hold. `shared`: a shared library's structs' fields (Shared.fields).
 */
export function holdsText(type: PType, shared: ReadonlyMap<string, PType>): boolean {
    switch (type.k) {
    case "text": case "list": case "map": case "set": case "geoMesh": case "navMesh": case "navPath": case "linkSettings": return true;
    case "struct": return type.of.fields.some(f => holdsText(f.type, shared));
    case "maybe": return holdsText(type.of, shared);
    case "shared": {
        for (const [field, of] of shared) if (field.startsWith(type.name + ".") && holdsText(of, shared)) return true;
        return false;
    }
    default: return false;
    }
}

export interface SimField {
    readonly correction: "Position" | "Rotation" | undefined;
    /** Marked @matchResult: what the match came to. */
    readonly result?: boolean;
    /** An input's field marked @absolute, @dontExtrapolate or @accumulate: what a late player's guessed input does with it. */
    readonly guess?: "Absolute" | "DontExtrapolate" | "Accumulate" | undefined;
    /** An input's TrackedTransform marked @precision: how many metres a step of its place is. */
    readonly precision?: number | undefined;
    readonly name: string;
    /** Its name in Purr: a Purr keyword gets a _. */
    readonly purr: string;
    /** `speed = 2;`, or a constructor's parameter that is a field too (`constructor(private speed: f32)`), whose default is the parameter's. */
    readonly node: ts.PropertyDeclaration | ts.ParameterDeclaration;
    readonly type: PType;
    readonly doc: string;
    readonly isStatic: boolean;
    /** Its start is no constant, `shots = this.barrels * 2`: worked out as each object is made (making.ts). */
    worked?: true;
}

/** What makes an object of a simulated class (making.ts). */
export interface Begins {
    /** The class's constructor as it's written: null where it has none, and only has its fields start or the one above it run. */
    readonly written: ts.ConstructorDeclaration | null;
    /** Whether one of its parameters is refused, which is said there and at none of its uses. */
    readonly refused?: true;
    /** The fields that it gives their starts, the class's own and those of a class above that it declares again, in the order they're written: a constant in Purr (`value`), nothing, or what is worked out (SimField.worked). */
    readonly starts: { readonly field: SimField; readonly owner: SimClass; readonly value: string | null }[];
    /** The parameters that are fields too, and the class that has each: its own, or one above it that declares it already. */
    readonly kept: readonly { readonly param: SimParam; readonly field: SimField; readonly owner: SimClass }[];
    /** Whether those are set before the starts: what TypeScript did before JavaScript had fields. */
    keptFirst: boolean;
}

/**
 * `local`: an `@on(...) @local` method, this machine's as it hears the event. `viewCall`: a `@viewCall` method, the
 * page's, which simulated code calls as a View. `worker`: a `@worker`, long work off the
 * page's thread that the page awaits, never part of the match. `shouldPredict`: a `@shouldPredict` method as a machine asks
 * it of an object (SimClass.filters); as code calls it, it is a helper.
 */
export type MethodKind = "simulate" | "shouldPredict" | "on" | "command" | "view" | "local" | "viewCall" | "helper" | "sample" | "worker" | "native";

/** Names the lowering keeps for its own. */
export const RESERVED = /^purr[A-Z0-9_]/;

/** What a `@viewCall` method's event carries, as a View's does. */
export const CARRIED: readonly string[] = ["float", "int", "bool", "vec2", "vec3", "quat", "player", "enum", "entity", "text", "list", "map", "set",
                                           "struct", ...Object.keys(OWN_ENUMS)];

/**
 * A `@viewCall` method's event in Purr, PurrShown_Knight_c0, and its number: its place among its class's own. (A
 * View's lambda is PurrShown_Knight_0: no name of one is another's.)
 */
export function viewCallEvent(method: SimMethod): { readonly event: string; readonly line: number } {
    const root = viewCallRoot(method);
    const line = root.owner.methods.filter(m => m.kind === "viewCall" && viewCallRoot(m) === m).indexOf(root);
    return { event: `PurrShown_${root.owner.name}_c${line}`, line };
}

/** The `@viewCall` method a call of `method` sends for: the one that has the mark, where `method` overrides it. */
export function viewCallRoot(method: SimMethod): SimMethod {
    let root = method;
    for (let at = method.owner.base; at; at = at.base) {
        const above = at.methods.find(m => m.name === method.name && m.kind === "viewCall");
        if (above) root = above;
    }
    return root;
}

/**
 * Whether what a handler hears is said to the match and not to one entity, so that each entity it's of hears it, which
 * purrc's `[Each]` does. A static method that takes no component is of none, and runs once.
 */
export function heardByEach(method: SimMethod): boolean {
    if (method.kind !== "on" || method.isStatic && !method.params.some(p => p.component)) return false;
    return !!method.eventChunk || method.event === "PlayerJoined" || method.event === "PlayerLeft" || !!method.changedField?.isStatic;
}

export interface SimParam {
    readonly name: string;
    readonly node: ts.ParameterDeclaration;
    readonly type: PType;
    /** Sibling / ECS component parameter injected on a @simulate, @on or @command method. */
    readonly component?: "simulated" | "physics" | "animator" | NavKind;
    /**
     * For a collider that is a part of the entity (a wheel, a second collider of a kind): the entity's component that
     * keeps the part, `PurrWheel_frontLeft`, asked for by the name defineEntity gives it.
     */
    readonly part?: string;
    /** Whether a helper is handed the component itself, which it sets something on, as its caller is: `this.move(body)` (giveParts). */
    readonly handed?: true;
    /** Whether a call may leave it out: `by?: i32`, `by: i32 = 1`. */
    readonly loose?: true;
    /** What it is where a call leaves it out, worked out in the method: `at: Vec3 = this.position`. */
    readonly start?: ts.Expression;
    /** What a call hands it, of one with a `start`: a value or none. */
    readonly given?: PType;
}

export interface SimMethod {
    readonly name: string;
    readonly node: ts.MethodDeclaration;
    readonly owner: SimClass;
    readonly kind: MethodKind;
    readonly isStatic: boolean;
    /** `@on(...)`'s event, by its name in Purr: Events.X's X, Physics3D/2D's Touched/Parted/Hit/JointBroke, or custom event name. */
    readonly event: string | null;
    /** `@on(Hit)`'s class, for an event of the game's own. */
    readonly eventOf: SimClass | null;
    /** `@on(Physics3D.Touched)` / `@on(Physics2D.Touched)`: 3 or 2 for built-in physics events. */
    readonly eventPhysics?: 2 | 3;
    /** `@on(Chunks.Loading)` / `@on(Chunks.Unloading)`: the chunk's own event, or the match's of it (heardByEach). */
    readonly eventChunk?: boolean;
    /** `@onChanged("field")` (match-side or `@local`): watches a simulated field for changes. */
    readonly changedField?: {
        readonly owner: SimClass;
        readonly field: SimField;
        readonly isStatic: boolean;
        readonly paramCount: 0 | 1 | 2;
    };
    /** `@on(...) @local @verified`, `@viewCall({ verified: true })`: heard once the server confirmed the event's tick. */
    readonly verified: boolean;
    /** `@worker({ priority: "urgent" })`: the priority of its calls that say none; absent, normal. */
    readonly priority?: "normal" | "urgent" | "background";
    /** `@command @withOwnership`: only the entity's owner may send it (`with ownership` in Purr). */
    readonly withOwnership: boolean;
    readonly dev?: boolean;
    /** `@command @secret`: the server alone runs it in a match that hides something (`[Secret]` in Purr). */
    readonly secret?: boolean;
    /** `async` simulated method or `@on(...)` handler (may `await Match.wait(...)` / `await Match.nextTick()`). */
    readonly isAsync: boolean;
    readonly params: readonly SimParam[];
    /** Its parameters that are refused, where they're declared. The method is read for what else it says, and its calls say nothing. */
    readonly refused?: readonly ts.ParameterDeclaration[];
    /** A command's `sender: Sender` or `sender?: Sender`, and the player a `@shouldPredict` method is asked for. */
    readonly sender: SimParam | null;
    readonly returns: PType;
    readonly doc: string;
    /** Its name in Purr: Runner_run. */
    readonly purr: string;
    /** `@after(...)` and `@before(...)`: the systems or handlers it runs after and before, by their names in Purr. */
    readonly after: string[];
    readonly before: string[];
    /** `@before(Stages.Tick)` or `@after(Stages.Tick)`: the first or the last of the ticks (purrc's `[Tick]`). */
    tick?: "First" | "Last";
    /** `abstract armor(): i32;`: no body, a class under gives it one. */
    readonly isAbstract: boolean;
    /** A simulated class's constructor, which runs on the entity as it's made. `node` is the class where none is written. */
    readonly begins?: Begins;
    /** A plain class's constructor: a function that gives the struct it made. */
    readonly makes?: SimStruct;
    /** ...or where the class is of a family, one handed the value, which `new` and a class under it (`super(speed)`) run. */
    readonly inits?: SimPlain;
    /** What a method with no mark takes or returns that the match can't have, said once simulated code calls it: the page's may take anything. */
    readonly signature?: readonly Problem[];
}

/** One slot inside a top-level `export const Name = defineEntity({ ... })` bundle. */
export type SimEntitySlot =
    | {
        readonly key: string;
        readonly kind: "simulated";
        readonly cls: SimClass;
        readonly node: ts.Node;
    }
    | {
        readonly key: string;
        readonly kind: "physics";
        readonly dim: 2 | 3;
        /** TypeScript class name under Physics3D/Physics2D (e.g. "Body", "BoxCollider", "TilemapCollider"). */
        readonly tsName: string;
        /** Purr component name (e.g. "Body", "Box", "Sphere", "PurrTiles"). */
        readonly purr: string;
        /** Qualified Purr schema name for runtime binding (e.g. "Box3D.Body", "Box2D.Box"). */
        readonly schemaName: string;
        /** Parsed static option expressions from `new Physics3D.Body({ ... })`, by TS option name. */
        readonly options: ReadonlyMap<string, ts.Expression>;
        readonly node: ts.Node;
        /**
         * A collider that is an entity of its own, a part of this one: a wheel, or a second collider of a kind, since an
         * entity has one component of each. `kept`: the component that keeps which, `PurrWheel_frontLeft`; null where
         * nothing in the game names the collider.
         */
        readonly part?: { readonly kept: string | null };
    }
    | {
        readonly key: string;
        readonly kind: "animator";
        readonly options: ReadonlyMap<string, ts.Expression>;
        readonly node: ts.Node;
    }
    | NavSlot;

/** An agent, an obstacle or a link in a defineEntity: a type for each kind, so one's kind tells it from the other slots. */
export type NavSlot = { [K in NavKind]: {
    readonly key: string;
    readonly kind: K;
    readonly options: ReadonlyMap<string, ts.Expression>;
    readonly node: ts.Node;
} }[NavKind];

/** The entity's agent, its obstacle or its link, as defineEntity has it. */
export function isNavSlot(slot: SimEntitySlot): slot is NavSlot {
    return isNavKind(slot.kind);
}

export function navSlot(slots: readonly SimEntitySlot[], kind: NavKind): NavSlot | undefined {
    return slots.find((s): s is NavSlot => s.kind === kind);
}

/** A top-level `export const Name = defineEntity({ ... })` declaration. */
export interface SimEntity {
    readonly name: string;
    readonly node: ts.VariableDeclaration;
    readonly statement: ts.VariableStatement;
    readonly file: ts.SourceFile;
    readonly doc: string;
    readonly slots: readonly SimEntitySlot[];
    /** Which physics dimension this bundle uses (3, 2, or null if no physics components). */
    readonly physics: 2 | 3 | null;
    /** True if the bundle includes a Body component (so it uses Body's pose instead of Transform). */
    readonly hasBody: boolean;
}

/** A tree's node: its line in Purr (`Selector`, `Repeat (3)`) and what's under it, or a leaf's method. */
export interface SimTreeNode {
    readonly head: string;
    readonly leaf: SimMethod | null;
    readonly children: readonly SimTreeNode[];
    readonly node: ts.Expression;
}

/** A `static readonly` BehaviorTree of its class. */
export interface SimBehaviorTree {
    readonly owner: SimClass;
    readonly name: string;
    readonly node: ts.PropertyDeclaration;
    /** The component's hidden field (`purrTree_<name>`): where the entity is in this tree. */
    readonly place: string;
    readonly run: string;
    readonly root: SimTreeNode;
    readonly leaves: readonly SimMethod[];
    /** The Runs written: each class one is for (Tree.treeRun), and its name. */
    readonly runs: Map<SimClass, string>;
}

export interface SimClass {
    readonly nativeOnly?: boolean;
    readonly name: string;
    /** `plain`: a class that extends nothing of the framework's, whose objects are values the match keeps (SimStruct.plain). */
    readonly kind: "simulated" | "input" | "event" | "plain";
    readonly node: ts.ClassDeclaration;
    readonly file: ts.SourceFile;
    readonly doc: string;
    readonly fields: SimField[];
    readonly statics: SimField[];
    readonly behaviorTrees: SimBehaviorTree[];
    readonly locals: string[];
    /** The fields that a class above it has and it declares again (again.ts): each as it says it, and the class that holds it. */
    readonly again?: { readonly field: SimField; readonly owner: SimClass }[];
    /** Those of `locals` that are this machine's by their type (page-types.ts), and what one holds. */
    readonly pageTyped: Map<string, Holds>;
    readonly methods: SimMethod[];
    /** Its `@shouldPredict` methods, each of which is among its `methods` too, as the helper that code can call. */
    readonly filters?: SimMethod[];
    /** Its statics' singleton in Purr, RunnerStatics. */
    readonly staticsName: string;
    /** The simulated class it extends (`class Harvester extends Unit`), null for one that extends Simulated itself. */
    base: SimClass | null;
    /** `abstract class Unit`: never spawned, only the classes under it are. */
    readonly isAbstract: boolean;
    /** What holds functions that are no class's of the match's (modules.ts), as static methods: a file, by its name, or a constant or a class. */
    readonly isModule?: true;
}

/** The `@shouldPredict` method that `method`, a helper, is as code calls it. */
export function filterOf(method: SimMethod): SimMethod | undefined {
    return method.kind === "shouldPredict" ? method : method.owner.filters?.find(f => f.node === method.node);
}

/** A method as the code names it: `Unit.tick`, and `clamp` of a file's own. */
export function shownName({ owner, name }: Pick<SimMethod, "owner" | "name">): string {
    return owner.isModule && ts.isSourceFile(owner.node as ts.Node) ? name : `${owner.name}.${name}`;
}

/** A problem with the game's TypeScript, at its place: the lowering refuses it and says what to write. */
export interface Problem {
    readonly code: string;
    readonly file: string;
    /** 1 on. */
    readonly line: number;
    /** 1 on. */
    readonly column: number;
    readonly message: string;
    /** What an editor can write there: `to` in place of `from`. */
    readonly fix?: { readonly from: string; readonly to: string };
    /** What to write where the thing it is about is declared, if that compiles: `hp?: i32` for `hp!: i32`. */
    readonly declare?: { readonly file: string; readonly line: number; readonly column: number; readonly from: string; readonly to: string };
}

export function problemAt(code: string, node: ts.Node, message: string): Problem {
    const file = node.getSourceFile();
    const { line, character } = file.getLineAndCharacterOfPosition(node.getStart(file));
    return { code, file: file.fileName, line: line + 1, column: character + 1, message };
}

/** The JSDoc of a node, as plain lines. */
export function docOf(node: ts.Node): string {
    const docs = (node as { jsDoc?: ts.JSDoc[] }).jsDoc;
    if (!docs?.length) return "";
    return docs.map(d => (typeof d.comment === "string" ? d.comment : ts.getTextOfJSDocComment(d.comment) ?? "")).join("\n").trim();
}

// A name a developer gave, as Purr has it (words.g.ts). Purr takes any ASCII
// identifier: one of its words is `@fail`, which it, its schema and its messages call `fail`. What the language has
// built in shares its names with types and locals, which get a _ there.

/** What a type or a local can't be called: Purr's built-in types and groups, and what every match declares. */
export function isBuiltin(name: string): boolean {
    return BUILTIN.has(name) || GENERIC.has(name) || ENGINE.has(name) || name === "Main";
}

/** A field's or an enum member's name in Purr. */
export function purrWord(name: string): string {
    // The prefix of an encoded name is encoded too, so that no two names come out the same
    if (!/^[A-Za-z_][A-Za-z_0-9]*$/.test(name) || name.startsWith("purr_") || name.startsWith("PurrEsc_")) return encodedName(name);
    return WORDS.has(name) ? `@${name}` : name;
}

/**
 * The names of the functions Purr is given. Purr has them all in one place, where a class's method is Unit_tick: Unit's
 * tick_all and Unit_tick's all would be one name, and a call of either would run whichever Purr found.
 */
export class FunctionNames {
    private readonly given = new Map<string, string>();

    constructor(private readonly classes: readonly SimClass[]) {}

    /** The function's name, the same for the same `of`, which says whose it is: `wanted`, with a _ for each other that has it. */
    of(wanted: string, of: string): string {
        while ((this.given.get(wanted) ?? of) !== of || this.classes.some(c => c.name === wanted || c.staticsName === wanted)) wanted += "_";
        this.given.set(wanted, of);
        return wanted;
    }

    /** A class's method's. */
    method(cls: SimClass, name: string, isStatic: boolean): string {
        return this.of(`${cls.name}_${name}`, `${cls.name}.${isStatic ? "static " : ""}${name}`);
    }
}

function encodedName(name: string): string {
    return "PurrEsc_" + Array.from(name, c => c.codePointAt(0)!.toString(16)).join("_");
}

/** `name` where `taken` is what it can't be: with a _, and one that has the _ already is encoded. */
function besides(name: string, taken: (name: string) => boolean): string {
    if (name.endsWith("_") && taken(name.slice(0, -1))) return encodedName(name);
    return taken(name) ? `${name}_` : purrWord(name);
}

/** An enum's name in Purr. */
export function purrTypeName(name: string): string {
    return LEADING.has(name) ? `@${name}` : besides(name, isBuiltin);
}

/** A local's or a parameter's name in Purr, which isn't a class's either. */
export function purrLocal(name: string, classes: readonly SimClass[]): string {
    return besides(name, n => isBuiltin(n) || classes.some(c => c.name === n));
}

/** A name of the Purr as its schema has it: without the @ of one that's a word. */
export function schemaName(purr: string): string {
    return purr.replace(/^@/, "");
}

/** A `View(() => ...)` of simulated code: an event the match sends, which the page's copy of the lambda hears. */
export interface Shown {
    /** Its event in Purr, PurrShown_Runner_0, and the method the page's bundle makes of the lambda. */
    readonly event: string;
    readonly method: string;
    readonly owner: SimClass;
    /** The simulated method it's in. */
    readonly in: SimMethod;
    readonly arrow: ts.ArrowFunction;
    /** `View(() => ..., { verified: true })`: run once the server confirmed the tick. */
    readonly verified: boolean;
    /** What the lambda reads of the match, copied at the line: each a field of the event (a0), and what it is in TypeScript where it has no value. */
    readonly fields: readonly { readonly name: string; readonly type: PType; readonly none: None | null }[];
    /** Where the lambda's text reads them: each place written as the page reads the copy (`__purrV.a0`). */
    readonly reads: readonly { readonly start: number; readonly end: number; readonly text: string }[];
}
