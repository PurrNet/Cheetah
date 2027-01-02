// A simulated method's body as Purr: its statements and expressions, and
// what it reaches, which says the parameters of the system, handler, command or function it becomes.

import ts from "@typescript/typescript6";
import { NAV_PARTS, navHeld, navNamed, navReferenced, navText, type NavMember } from "./agents.js";
import type { AnimatorUse } from "./animator.js";
import { copyOf, ownName, type Classes, type NamedPlace } from "./classes.js";
import { actIn, isConsole, logOf, type Act } from "./filters.js";
import { isHarmless } from "./harmless.js";
import { LINK_DATA_FIELDS, LINK_DATA_REFUSED, LINK_ENDS, LINK_PART, LINK_SUPPORT, linkFrom, linkInfo } from "./links.js";
import { isAll } from "./literals.js";
import { isShown } from "./asks.js";
import { askedFirst, givenToCut, takesOne } from "./cuts.js";
import { Effects, holdsChain, isAssignment, isEffect, readsState, skipOuter } from "./lost.js";
import type { Runs } from "./families.js";
import {
    ANIMATOR, ANIM_STATE_INFO, ANIM_TRANSITION_INFO, AUDIENCE, BEHAVIOR_STATUS, BOOL, CHUNK, FLOAT, GEO_BOUNDS, GEO_MESH, INT, INT3, LINK_SETTINGS, NAV_GROUND, NAV_HIT, NAV_MESH, NAV_NEAREST, NAV_PATH, NAV_PATH_STATUS, OBSTACLE_SETTINGS, PLAYER, PLAYER_CAMERA, QUAT, TEXT, VEC2, VEC3, VISIBILITY_GROUP, VOID, WHEEL,
    articled, CARRIED, filterOf, heardByEach, isEnum, isNav, isNavSlot, NAV, navSlot, OWN_ENUMS, ownEnum, ownEnumNamed, ownEnumNames, problemAt, purrLocal, purrType, purrWord, RESERVED, sameType, shownName, spoken, viewCallEvent, viewCallRoot,
    type Begins, type NavKind, type Problem, type PType, type Shown, type SimBehaviorTree, type SimClass, type SimEntity, type SimEntitySlot, type SimField, type SimMethod, type SimParam, type SimPlain, type SimStruct, type SimStructField,
} from "./model.js";
import { alwaysThere, startOf, unsetAt } from "./always.js";
import { asks, namesNone, noneIn, nothing, orNone, valueOf, type None } from "./maybe.js";
import type { Plan } from "./names.js";
import { whyNameless } from "./objects.js";
import { Out } from "./out.js";
import { eitherShown } from "./shown.js";
import { handedOn } from "./handed.js";
import { does, doIt, isCalmRead, isRead, runsAsRead } from "./accessors.js";
import { goesNoFurther, isShort, lineOf } from "./rewritten.js";
import { pairsOf } from "./filled.js";
import { givenToAt, isConcat } from "./forms.js";
import { setsField, setsOwnField, VALUES, writes, writesIn, WRITES_SUPPORT } from "./effects.js";
import { isAsked, isKept, TRUTH_SUPPORT } from "./truth.js";
import { callsThreeMath, THREE_MATHS, THREE_NUMBERS, THREE_SUPPORT, threeMath, threePurr, type ThreeMath } from "./three-math.js";
import { isMarked, takenSaid } from "./taken.js";
import { handedType, handsOf, leastGiven, neededBelow, type Hand } from "./params.js";
import { objects } from "../shared.js";
import {
    isWordType, jointCommonFields, jointSpec, insideTilemapCells, mergeTilemapCells, noPhysicsMember, outlineTilemapCells, PACKAGE, physicsComponentFromOwn, tilemapRows,
    physicsComponentSpec, physicsEventFields, PHYSICS_WORLD_SETTINGS, wordPurr, wordsOf,
    type PhysicsDim, type PhysicsFieldSpec,
} from "./physics.js";
import { leaves, runsAfter } from "./flow.js";
import { isConstant, type Helpers, type Use } from "./helpers.js";
import { instead, madeIn, notInMatch } from "./page-types.js";
import { emptyUntilMade, makerOf, makersOf, setsPose, writerOf, writtenOf } from "./making.js";
import { CARVING_OPTIONS, OBSTACLE_SIZES, OBSTACLE_SUPPORT } from "./obstacles.js";
import { bare } from "./changes.js";
import { pixelsDefaults } from "./pixels.js";
import { EACH, givesOne, isNothing, mapCopied, orNothing, partsOf, pickedBy, pickOf, REORDERS, sourcesOf, type Part, type Picks } from "./picks.js";
import { isReplaced, returnsOf, written, type Halved, type Sharing } from "./sharing.js";
import type { Dispatch, Picked, Tree, Variant } from "./tree.js";
import { functionOf, LocalFunctions } from "./lifted.js";
import { isSaidWhole, Whole } from "./whole.js";
import {
    FRICTION_DEFAULTS, isWheel, SPRING_FIELDS, WHEEL_CHANGES, WHEEL_COMPONENT, WHEEL_HIT_FIELDS, WHEEL_MEMBERS, WHEEL_METHODS, WHEEL_REFUSED,
    WHEEL_SUPPORT, type PhysicsSlot, type WheelMember,
} from "./wheels.js";
import { countOf } from "./loops.js";

/**
 * For measuring what the simulation's code shares (purrc's `--sharing`): PURR_SAY_COPIES=1 writes `[...a]` as the copy it
 * is, which Purr says nothing of, as its values are copied wherever they are put. What is refused for sharing an object is
 * then written as it is: which places share one is purrc's to work out.
 */
export const saysCopies = globalThis.process?.env?.PURR_SAY_COPIES === "1";
const saidCopy = saysCopies ? ".Copy()" : "";
/** The kinds a second name shares: an object of the game's own, a list, a Map, a Set. */
const KEPT: ReadonlySet<PType["k"]> = new Set(["struct", "list", "map", "set"] as const);

function localPose(name: string): boolean {
    return name === "localPosition" || name === "localRotation" || name === "localScale";
}

/** None, read, written. */
export type Access = 0 | 1 | 2;

/**
 * What a method's own lines reach: its parameters in Purr, or what the function it becomes is given. What the methods
 * it calls reach is theirs to say, and purrc's to carry here.
 */
export class Needs {
    self: Access = 0;
    transform: Access = 0;
    body: Access = 0;
    capsule: Access = 0;
    physics: Access = 0;
    time = false;
    viewTime = false;
    timeScale: Access = 0;
    chunksStreaming: Access = 0;
    world: Access = 0;
    /** The entity itself (this): a function is handed it. */
    entity = false;
    /** The components of the entity's other classes it reaches, those above the method's own or under it. */
    readonly components = new Map<SimClass, Access>();
    readonly statics = new Map<SimClass, Access>();
    /** One selection per component name. Defined entity markers only need the handle. */
    readonly queries = new Map<string, boolean>();

    query(name: string, reads = false): void {
        if (reads || !this.queries.has(name)) this.queries.set(name, reads);
    }

    /** The queries its text goes through, in the order of their names. */
    private rows(): string[] {
        return [...this.queries.keys()].sort()
            .map(name => `query (${this.queries.get(name) ? `${name} purr${name}` : `with ${name}`}) purrAll${name}`);
    }

    /** What is the match's own, whichever entity the code is for. */
    match(): string[] {
        const mut = (access: Access) => access === 2 ? "mut " : "";
        return [
            ...this.time ? ["Time purrTime"] : [],
            ...this.viewTime ? ["ViewTime purrViewTime"] : [],
            ...this.timeScale ? [`${mut(this.timeScale)}Time.Scale purrTimeScale`] : [],
            ...this.chunksStreaming ? [`${mut(this.chunksStreaming)}Chunks.Streaming purrChunksStreaming`] : [],
            ...this.physics ? [`${mut(this.physics)}${PACKAGE}Physics purrPhysics`] : [],
            ...[...this.statics.keys()].sort((a, b) => a.name < b.name ? -1 : a.name > b.name ? 1 : 0)
                .map(s => `${mut(this.statics.get(s)!)}${s.staticsName} purr${s.name}Statics`),
            ...this.rows(),
            ...this.world ? [`${mut(this.world)}World purrWorld`] : [],
        ];
    }

    /** The components of the entity the code is of, by its class's name for each: the method's own class's first. */
    entitys(owner: SimClass): string[] {
        const mut = (access: Access) => access === 2 ? "mut " : "";
        return [
            ...componentsOf(this, owner).map(([c, access]) => `${mut(access)}${c.name} ${componentName(c, owner)}`),
            ...this.place(),
        ];
    }

    /** Where that entity is, and what of its body the code reads: a static tick's too, by the components it takes. */
    place(): string[] {
        const mut = (access: Access) => access === 2 ? "mut " : "";
        return [
            ...this.transform ? [`${mut(this.transform)}Transform purrTransform`] : [],
            ...this.body ? [`${mut(this.body)}${PACKAGE}Body purrBody`] : [],
            ...this.capsule ? [`${mut(this.capsule)}${PACKAGE}Capsule purrCapsule`] : [],
        ];
    }

    /** A function's `given` clause: nothing where its text reaches nothing. */
    clause(owner: SimClass, own: readonly string[] = []): string {
        const given = [...this.entitys(owner), ...own, ...this.entity ? [`Entity<${owner.name}> purrEntity`] : [], ...this.match()];
        return given.length ? ` given (${given.join(", ")})` : "";
    }

    /** Sibling / ECS component parameters read (1) or written (2) by this method, keyed by TS parameter name. */
    readonly paramAccess = new Map<string, Access>();
    /** Defined entities with compound parts / tilemaps spawned by this code. */
    readonly attachParts = new Set<SimEntity>();

    component(cls: SimClass, access: Access): void {
        this.components.set(cls, Math.max(this.components.get(cls) ?? 0, access) as Access);
    }

    static(cls: SimClass, access: Access): void {
        this.statics.set(cls, Math.max(this.statics.get(cls) ?? 0, access) as Access);
    }

    param(name: string, access: Access): void {
        this.paramAccess.set(name, Math.max(this.paramAccess.get(name) ?? 0, access) as Access);
    }

    /** What of the match the code reached, as a worker's refusal names it: null for code that has only its own values. */
    reached(): string | null {
        const statics = this.statics.keys().next().value;
        if (statics) return `${statics.name}'s static fields, which are the match's`;
        if (this.time || this.viewTime || this.timeScale) return "the match's time";
        if (this.physics) return "the match's physics";
        if (this.chunksStreaming) return "the match's chunks";
        return this.self || this.transform || this.body || this.capsule || this.entity || this.world
            || this.components.size || this.queries.size
            || this.attachParts.size ? "the match's entities" : null;
    }

    /** Whether the code changes what the match keeps: a field, a place, a body, its time. Its spawns and sends aren't here. */
    changes(): boolean {
        return [this.self, this.transform, this.body, this.capsule, this.physics, this.timeScale, this.chunksStreaming,
                this.world, ...this.components.values(), ...this.statics.values(), ...this.paramAccess.values()].includes(2);
    }

    /** Forgets what was reached, once a worker's refusal said it: the next line is checked alone. */
    forget(): void {
        this.self = this.transform = this.body = this.capsule = this.physics = this.timeScale = this.chunksStreaming = 0;
        this.world = 0;
        this.time = this.viewTime = this.entity = false;
        this.components.clear();
        this.statics.clear();
        this.queries.clear();
        this.attachParts.clear();
    }
}

interface QueryRow {
    readonly name: string;
    readonly cls: SimClass;
}

/** A value of the code: its Purr, its type, and what's known of it. */
interface Value {
    readonly code: string;
    readonly type: PType;
    /** How tightly its code holds together (STRENGTH), where a tighter place needs parentheses round it (`held`). None: as tight as a name. */
    readonly strength?: number | undefined;
    /** What a chain gives that may find nothing, `target?.hp`, which is undefined then (`Missing`). */
    readonly missing?: Missing | undefined;
    /** Two whole numbers divided, `hp / 3`, which Math.trunc and the like take whole: a fraction in an f32 would lose some. */
    readonly ratio?: { readonly over: string; readonly under: string } | undefined;
    /** Of a sort's `a.hp - b.hp` of i32s: `a.hp < b.hp`, whether it's under 0. */
    readonly less?: string;
    /** `new Crate()` and `Crate.spawn()` of an entity that runs no constructor: the spawn alone, for a line that does nothing with what it gives. */
    readonly spawned?: string;
    /** Whether it has a value, of one that may be missing where that isn't Purr's own `T?` (Kept.there). */
    readonly there?: string | undefined;
    /** Of `this.held?.from`, a `Vec3 | null`: whether there is a this.held. Without one it is undefined, and null is what a held one's from may be. */
    readonly reached?: string | undefined;
    /** An i32 that Math.floor or the like gave, which TypeScript calls a number: a let that starts from it may hold a fraction later. */
    readonly number?: true;
    /** A literal whole number (`2`), which is an i32 beside one and an f32 elsewhere. */
    readonly whole?: number;
    /** A whole number in a number's type (Math.floor's): an i32 slot takes it as int(...). */
    readonly rounded?: boolean;
    /** What gives one element, by its place, of a constant list that is none of Purr's own (Whole). */
    readonly each?: (at: string) => Pick<Value, "code" | "each">;
    /** ...how many it has. */
    readonly count?: string;
    /** The functions that say what a key of a constant Map has, and whether it's there. */
    readonly keyed?: { readonly get: string; readonly has: string };
    /** A loop's row, whose fields are read from the row. */
    readonly row?: QueryRow;
    /** For a physics component accessed via an entity handle (`c.body`), the owning entity's Purr code. */
    readonly ownerEntity?: string;
    /** For a collider that is a part of its entity (a second one of a kind), the part's own entity. */
    readonly part?: string;
    /** For a wheel the method asked for by its name: it's this entity's own. */
    readonly own?: true;
    /** String literal content, when known (used for BodyType enum coercion). */
    readonly textLiteral?: string;
    /**
     * Optional value (`T?` in Purr): of a place that may have none (a field `aim?: Vec3`), and which of TypeScript's two
     * of nothing it is then; `Map.get(k)`'s, which may be undefined (true); `ray.pointAtHeight(y)`'s, which may be null
     * ("ray"). Unwrapped with `??`, `!`, a check (`!== undefined`, `!== null`, `if (p)`, which TypeScript narrows).
     */
    readonly optional?: Optional;
    /** What TypeScript has as one that may be undefined, `jump.width` of a link's settings, and the match never has so. */
    readonly filled?: true | undefined;
}

/** Whether a value may be missing, and which nothing it is then (Value.optional). */
type Optional = boolean | "ray" | None;

/** What a list of the pairs of the Map `map`, which `e` makes, is refused with. */
function noPairs(e: ts.Expression, map: ts.Expression): string {
    let isSorted = false;
    for (let at: ts.Node = e.parent; ts.isExpression(at) || ts.isSpreadElement(at); at = at.parent) isSorted ||= ts.isPropertyAccessExpression(at) && /^(sort|toSorted)$/.test(at.name.text);
    const of = map.getText();
    return `A list can't hold a Map's pairs. ${isSorted ? `Sort its keys: [...${of}.keys()].sort((a, b) => ${of}.get(a)! - ${of}.get(b)!)` : `Loop over them: for (const [key, value] of ${of})`}.`;
}

/** Which of TypeScript's two of nothing a value that may be missing is without one. */
function noneOf(value: Value): None {
    return value.missing ? value.missing.none ?? "undefined" : value.optional === "ray" ? "null" : typeof value.optional === "string" ? value.optional : "undefined";
}

/** ...one of two values, either of which may be missing. */
function noneOfEither(a: Value, b: Value): None {
    const [first, second] = [a, b].filter(v => v.optional || v.missing).map(noneOf);
    return !second || first === second ? first ?? "undefined" : "either";
}

/** A value that may be missing where it isn't: Purr's `x!`. */
function found(value: Value): Value {
    const { optional, there, strength, ...is } = value;
    return there ? { ...is, ...(strength === undefined ? {} : { strength }) } : { ...is, code: `${held(value, STRENGTH["."])}!` };
}

/** The settings of an agent, an obstacle or a link that code writes out, and the whole ones (`{ ...this.jump, width: 2 }`) they are over. */
interface NavSettings {
    readonly options: Map<string, ts.Expression>;
    whole?: string | undefined;
}

/** What `target?.hp` is where there is a target, and what asks whether there is one. */
interface Missing {
    /** What it is where there is none, where that isn't undefined alone. */
    readonly none?: None;
    readonly value: Value;
    /** Each `?.`'s, the first of them first. Of a family's values, and of entities. */
    readonly tests: readonly string[];
    /** What is before a `?.` and has a call in it, which asking twice would make twice. */
    readonly once?: ts.Expression | undefined;
}

/** How tightly each operator holds what's beside it, in Purr as in JavaScript: the higher first. */
const STRENGTH = {
    "?": 0, "??": 1, "||": 2, "&&": 3, "|": 4, "^": 5, "&": 6, "==": 7, "!=": 7, "<": 8, "<=": 8, ">": 8, ">=": 8,
    "<<": 9, ">>": 9, "+": 10, "-": 10, "*": 11, "/": 11, "%": 11, "!": 12, ".": 13,
} as const;
type Operator = keyof typeof STRENGTH;

/** What a call may give that finds the same place from a variable. */
const ONCE: ReadonlySet<PType["k"]> = new Set(["int", "float", "text", "bool", "enum", "entity", "defined", "player"] as const);

/** A value's code for a place that needs it at least this tight, in parentheses where it isn't. Everything written beside an operator or before a dot goes through it. */
function held(value: Value, least: number): string {
    return (value.strength ?? STRENGTH["."]) < least ? `(${value.code})` : value.code;
}

/** `left op right`. Purr has each operator take its left first, as JavaScript does. */
function joined(left: Value, op: Operator, right: Value, type: PType): Value {
    const strength = STRENGTH[op];
    return { code: `${held(left, strength)} ${op} ${held(right, strength + 1)}`, type, strength };
}

/** A value beside one written as it is: `x != null`. */
function beside(value: Value, op: Operator, what: string): Value {
    return joined(value, op, { code: what, type: BOOL }, BOOL);
}

/** Whether all of `code` is in one pair of brackets: `(a ? b : null)`, and not `(a ? b : null) != null`. */
function isHeld(code: string): boolean {
    let deep = 0;
    for (let i = 0; i < code.length; i++) {
        deep += code[i] === "(" ? 1 : code[i] === ")" ? -1 : 0;
        if (!deep) return i > 0 && i === code.length - 1;
    }
    return false;
}

/** Each of `tests`, in their order. */
function allOf(tests: readonly string[]): Value {
    return tests.map((code): Value => ({ code, type: BOOL, ...(!isHeld(code) && / (!=|==|>=) /.test(code) ? { strength: STRENGTH["!="] } : {}) })).reduce((a, b) => joined(a, "&&", b, BOOL));
}

/** Whether `==` or `!=`, to which null and undefined are one. */
function isEither(op: ts.SyntaxKind): boolean {
    return op === ts.SyntaxKind.EqualsEqualsToken || op === ts.SyntaxKind.ExclamationEqualsToken;
}

/** `!value`. */
function not(value: Value): Value {
    return { code: `!${held(value, STRENGTH["!"])}`, type: BOOL, strength: STRENGTH["!"] };
}

/** `!code`, as short as it's said. */
function opposite(code: string): string {
    return code === "true" ? "false" : code === "false" ? "true" : /^[\w.]+$/.test(code) ? `!${code}` : `!(${code})`;
}

/** ...where the code may say `!` already: the opposite of `!this.broken` is `purrSelf.broken`. */
function turned(code: string): string {
    return /^!+[\w.]+$/.test(code) ? code.slice(1) : opposite(code);
}

/** A physics component's own field, read of `base`. */
function fieldOf(base: string, field: PhysicsFieldSpec): string {
    return field.not ? `(!${base}.${field.purr})` : `${base}.${field.purr}`;
}

function isWhole(value: Value): boolean {
    return inmost(value.type).k === "int" || value.whole !== undefined || value.rounded === true;
}

/** What an assignment changes: a local, a field of this entity or of the statics, or another entity's (an Edit of its component). */
type Target = ({ kind: "plain"; code: string } | { kind: "edit"; component: string; entity: string; field: string }) & {
    type: PType;
    asLong?: boolean;
    /** What's kept is the opposite (PhysicsFieldSpec.not). */
    not?: boolean;
    /** A list's element (`items[i]`), or a place in one (`items[i].at.x`), which purr changes one plain field at a time. */
    element?: "is" | "in";
    /** ...that list, and the place in it, of a list of this entity's own. */
    in?: { readonly list: string; readonly at: string } | undefined;
    /** The function that sets it, `f(purrWorld, entity, value)`, where which component keeps it is known as the match runs (anyPose). */
    set?: string;
    /** A 2D body's place, which a Vec3 sets the x and y of, or its angle, which a Quat's turn about z sets. */
    flat?: "place" | "angle";
    /** A Map's value (`this.byId.get(id)!`): whether it has one, as Purr's Map makes one where it has none. */
    guard?: string;
};

/** An object where a place keeps it (keepPlace): how it's read and changed there. */
interface Kept {
    readonly code: string;
    readonly target: Target;
    /** Whether there is one, of what `find` or `get` may not find. */
    readonly there?: string;
    /** The list or the Map it's in, or in one of. */
    readonly element?: ts.Expression;
    /** Which of the list's it is, of what `find` gives. */
    readonly at?: string;
}

interface Local {
    readonly purr: string;
    readonly type: PType;
    /** A const given a whole number in a number's type (Math.floor's): an i32 takes it. */
    readonly rounded?: boolean;
    readonly row?: QueryRow;
    /** A parameter, or a loop's value: read, never changed in place (a list of it is a copy TypeScript shares). */
    readonly given?: boolean;
    /** A loop's value that is the list's own element, where its body changes it (`for (const brain of this.brains) brain.tick();`). */
    readonly element?: ts.Expression;
    /** Optional value (`T?` in Purr, e.g. `const v = map.get(k)`, or "ray": `const p = ray.pointAtHeight(0)`). */
    readonly optional?: Optional;
    /** What a variable that names a place's object changes (Names): `purr` is the place. */
    readonly target?: Target;
    /** Whether it has a value, where that isn't Purr's own `T?` (Kept.there). */
    readonly there?: string;
    /** A list whose structs are another list's own in TypeScript (`cells.filter(...)`) and copies in the match: that list, as written. */
    readonly shares?: string;
    /** ...which that gives up, but for a variable that may still have one: how that's said. */
    readonly had?: string;
    /** Named an object in a place until a line took that out (takeOut). */
    readonly taken?: boolean;
    /** Where in its list the object is that it has, for one that names one and then another of those (NamedPlace.gets). Under 0: it has none. */
    readonly at?: string;
    /** A sibling / ECS component parameter on @simulate, @on or @command. */
    readonly componentParam?: ComponentParam;
}

interface ComponentParam {
    readonly tsName: string;
    readonly kind: "simulated" | "physics" | "animator" | NavKind;
    /** A collider that is a part of the entity, asked for by its name: the component that keeps it (SimParam.part). */
    readonly part?: string;
}

/** The `divide` of one is what it is of two whole numbers divided, where Purr's own / isn't it. */
const MATH: Record<string, { readonly purr: string; readonly args: number; readonly any?: true; readonly whole?: boolean; readonly divide?: string }> = {
    abs: { purr: "Math.Abs", args: 1 }, sign: { purr: "Math.Sign", args: 1 },
    sqrt: { purr: "Math.Sqrt", args: 1 }, sin: { purr: "Math.Sin", args: 1 }, cos: { purr: "Math.Cos", args: 1 },
    tan: { purr: "Math.Tan", args: 1 }, asin: { purr: "Math.Asin", args: 1 }, acos: { purr: "Math.Acos", args: 1 },
    atan: { purr: "Math.Atan", args: 1 }, atan2: { purr: "Math.Atan2", args: 2 }, exp: { purr: "Math.Exp", args: 1 },
    log: { purr: "Math.Log", args: 1 }, log2: { purr: "Math.Log2", args: 1 }, log10: { purr: "Math.Log10", args: 1 },
    pow: { purr: "Math.Pow", args: 2 }, min: { purr: "Math.Min", args: 2, any: true }, max: { purr: "Math.Max", args: 2, any: true },
    floor: { purr: "Math.Floor", args: 1, whole: true, divide: "purrFloorDivide" }, ceil: { purr: "Math.Ceil", args: 1, whole: true, divide: "purrCeilDivide" },
    trunc: { purr: "Math.Trunc", args: 1, whole: true },
};

/** A component as a value: one with no option is written `Sphere { }`, as its name alone is only its type. */
const componentValue = (made: string) => /^[\w.]+$/.test(made) ? `${made} { }` : made;

/** A Map's or a Set's key `raw`, of `type`, as what it names. */
const keyCode = (raw: string, type: PType): string => (type.k === "entity" || type.k === "defined") && type.of ? `Entity<${type.of.name}>(${raw})` : raw;

/** A list's methods that give one of what it has, and those that give a list of some of it. */
const PICKS: ReadonlySet<string> = new Set(["find", "findLast", "at", "pop", "shift"]);
/** A list's methods that change it, each a statement of its own. */
const LIST_CHANGES = new Set(["push", "pop", "shift", "splice", "sort", "reverse", "fill"]);
/** ...that put it in another order, and those that give a new one so. */
const ORDERS: ReadonlySet<string> = new Set(["sort", "reverse"]), ORDERED: ReadonlySet<string> = new Set(["toSorted", "toReversed"]);
/** ...that give a new one. */
const NEW_LISTS: ReadonlySet<string> = new Set([...ORDERED, "slice", "filter", "map", "concat", "flat", "flatMap", "splice"]);
/** A list's methods that take a function, as they're written: each is a block of Purr's list. */
const LIST_BLOCKS: Readonly<Record<string, string>> = {
    filter: "items.filter(x => x > 0)", some: "items.some(x => x > 0)", every: "items.every(x => x > 0)",
    find: "items.find(x => x > 0)", findIndex: "items.findIndex(x => x > 0)", map: "items.map(x => x * 2)",
    reduce: "items.reduce((sum, x) => sum + x, 0)",
};
/** A Map's methods that change it. */
const MAP_CHANGES = new Set(["set", "delete", "clear"]);
/** A Set's methods that change it. */
const SET_CHANGES = new Set(["add", "delete", "clear"]);
/** Geometry.Mesh methods that mutate the mesh in place. */
const GEO_MESH_CHANGES = new Set([
    "clear", "addBox", "addGrid", "addSphere", "addCylinder",
    "append", "weld", "recalculateNormals", "recalculateTangents", "transform", "flipWinding",
]);
/** Audience / NavMesh methods that mutate the value in place. */
const VALUE_CHANGES = new Set(["add", "remove", "build"]);

const VECTOR_CONSTANTS: Record<string, string> = {
    "Vec2.zero": "float2(0, 0)", "Vec2.one": "float2(1, 1)",
    "Vec3.zero": "float3(0, 0, 0)", "Vec3.one": "float3(1, 1, 1)", "Vec3.up": "float3(0, 1, 0)",
    "Vec3.down": "float3(0, -1, 0)", "Vec3.right": "float3(1, 0, 0)", "Vec3.left": "float3(-1, 0, 0)",
    "Vec3.forward": "float3(0, 0, 1)", "Vec3.back": "float3(0, 0, -1)", "Quat.identity": "quaternion.identity",
};

/** Vec3's constants that have length 1, as Purr writes them. */
const UNIT_AXES: ReadonlySet<string> = new Set(["up", "down", "right", "left", "forward", "back"].map(name => VECTOR_CONSTANTS[`Vec3.${name}`]!));

/** @purrnet/cheetah's names that are the match's: a worker, which has only what it is passed, uses none of them. */
const MATCH_OWN = new Set(["Match", "Session", "Physics3D", "Physics2D", "PurrMeshCollider", "Chunks", "Audience", "Visibility",
                           "VisibilityGroup", "PlayerCamera"]);

/** A PlayerCamera's members, as PurrPlayerCamera has them (compile.c, add_player_camera): Purr's field and its type. */
const PLAYER_CAMERA_FIELDS: Readonly<Record<string, readonly [string, PType]>> = {
    position: ["position", VEC3], quaternion: ["rotation", QUAT], fov: ["fieldOfView", FLOAT], aspect: ["aspect", FLOAT],
    near: ["nearClipPlane", FLOAT], far: ["farClipPlane", FLOAT], orthographic: ["orthographic", BOOL],
    size: ["orthographicSize", FLOAT],
};

/**
 * What an input's `sample` reads of `devices.camera` by Three.js's names: the camera every input carries,
 * as the page wrote it this frame (PurrCameraNow, which Sample takes as purrCameraNow).
 */
const DEVICE_CAMERA_READS: Readonly<Record<string, readonly [string, PType]>> = {
    position: ["PurrCameraPlace(purrCameraNow.camera)", VEC3],
    quaternion: ["PurrCameraLookingBack(PurrCameraTurn(purrCameraNow.camera))", QUAT],
    fov: ["PurrCameraFieldOfView(purrCameraNow.camera)", FLOAT], aspect: ["PurrCameraAspect(purrCameraNow.camera)", FLOAT],
    near: ["PurrCameraNear(purrCameraNow.camera)", FLOAT], far: ["PurrCameraFar(purrCameraNow.camera)", FLOAT],
};

/** A field that a spawn sets once the constructor has run: the class that has it, its parameter in the function that does, and what it's set to. */
interface SpawnValue {
    readonly field: SimField;
    readonly owner: SimClass;
    name: string;
    readonly code: string;
}

/** Thrown where a construct is refused: the problem's been said, and the method goes no further. */
class Refused extends Error {}

const ANOTHER_NAME = "it's another name for what the match already has";

/** The lines of a function the lowering writes by itself. `is`: what the TypeScript calls it, `new Enemy`, and the code that purr's errors in it are said at. */
export type SupportLines = readonly string[] & { readonly is?: { readonly named: string; readonly at: ts.Node } };

/** What every method's code is lowered with: the program's classes, and what the writer keeps across methods. */
export interface Context {
    readonly checker: ts.TypeChecker;
    readonly classes: Classes;
    readonly tree: Tree;
    readonly helpers: Helpers;
    readonly sharing: Sharing;
    /** The match counts in the page's pixels (pixels.ts). */
    readonly pixels: boolean;
    /** Each `View(...)` call of a class's, numbered in the order they're written. */
    readonly shownIndex: ReadonlyMap<ts.CallExpression, number>;
    /** The functions of SUPPORT the game's code calls, which the writer adds once. */
    readonly support: Set<string>;
    /** Generated per-type support helpers written once after SUPPORT. */
    readonly customSupport: Map<string, SupportLines>;
    /** A function the code calls: the writer writes it once. */
    use(variant: Variant): void;
    /** An object of a plain class as its fields start, before its constructor: a literal. */
    started(plain: SimPlain): string;
    /** The starts of a plain class's own fields, each as a line that sets it: what it does once `super(...)` has run. */
    starts(plain: SimPlain): readonly { readonly code: string; readonly at: ts.Node }[];
    /** The function that makes one of a class of a family, whose constructor or one above it runs. */
    make(plain: SimPlain): string;
    /** The function that runs the body of the class a family's value is of. */
    usePicked(picked: Picked): string;
    /** A call through a reference that tests the entity's class: the writer writes its function once. */
    useAny(dispatch: Dispatch): void;
}

/**
 * How a method is compiled: for which class (`view`, whose overrides its calls on `this` run), and as what: an entry's
 * system or handler, a function, or an entry as a function (`super.tick()`).
 */
export interface Compile {
    readonly view: SimClass;
    readonly form: "entry" | "function" | "base";
    /** The `@worker` that reaches this method, where it is checked as what a worker calls. */
    readonly worker?: SimMethod;
    /** ...and the `@shouldPredict` method. */
    readonly filter?: SimMethod;
}

/** A component's class's depth, then name: the order a function takes components in. */
function depthOf(cls: SimClass): number {
    let n = 0;
    for (let at = cls.base; at; at = at.base) n++;
    return n;
}

/** The components of the entity a method of `owner`'s names: its own first, then those above. */
function componentsOf(needs: Needs, owner: SimClass): [SimClass, Access][] {
    const rest = [...needs.components].sort(([a], [b]) => depthOf(a) - depthOf(b) || (a.name < b.name ? -1 : 1));
    return needs.self ? [[owner, needs.self], ...rest] : rest;
}

/** A component's parameter in a method of `owner`'s: its own is purrSelf, another class's purrUnit. */
export function componentName(cls: SimClass, owner: SimClass): string {
    return cls === owner ? "purrSelf" : `purr${cls.name}`;
}

/** Where the 2D body `body` is, or how it's turned, as an object with any body says it. */
function flatPose(body: string, name: "position" | "rotation"): string {
    return name === "position" ? `float3(${body}.position.x, ${body}.position.y, 0.0)` : `quaternion.AxisAngle(float3(0, 0, 1), ${body}.angle)`;
}

/** Lowers one method's body into `out`, at `indent`, and says what it reached. */
export class Code {
    readonly needs = new Needs();
    /** Whether an input's sample reads `devices.camera` or `devices.screen`: it takes PurrPageCamera. */
    usesCamera = false;
    /** Whether it reads the camera every input carries by Three.js's names (`devices.camera.fov`): it takes PurrCameraNow. */
    usesCameraNow = false;
    /** Its `View(() => ...)`s, as lowered. */
    readonly shown: Shown[] = [];
    private readonly scopes: Map<string, Local>[] = [new Map()];
    private temps = 0;
    /** The call a statement is made of, which may change another entity's components (other.damage(2);). */
    private statementCall: ts.CallExpression | ts.PropertyAccessExpression | null = null;
    /** The call of an async method `await` is before. */
    private awaited: ts.CallExpression | null = null;
    /** The Edits that call asked for, which the statement wraps it in. */
    private edits: string[] = [];
    private readonly inHelper: boolean;
    private readonly isInput: boolean;
    private readonly checker: ts.TypeChecker;
    private readonly classes: Classes;
    private readonly tree: Tree;
    /** Which numbers are whole, by the variables that are in scope and by what the code says of the others. */
    private readonly whole: Whole;
    /** The entities whose starting value was refused (`const car = Car.spawn({ wrong })`), of which nothing is known. */
    private readonly unknown = new Set<ts.Symbol>();
    private readonly shownIndex: ReadonlyMap<ts.CallExpression, number>;
    private readonly support: Set<string>;
    private readonly customSupport: Map<string, SupportLines>;
    /** The method's class: its component is purrSelf. */
    private readonly owner: SimClass;
    /** The class the code is compiled for: its calls on `this` run that class's overrides. */
    private readonly runsFor: SimClass;
    private readonly form: Compile["form"];
    /** If this method takes a physics Body sibling parameter, its TS name (reused for `this.position` and `ignore: this`). */
    private readonly bodyParamName: string | null = null;
    /** If this method takes a physics CapsuleCollider sibling parameter, its TS name (reused for CharacterController). */
    private readonly capsuleParamName: string | null = null;
    /** Whether this method runs per-entity (non-static, OR static ECS system with component parameters). */
    private readonly hasMatchedEntity: boolean;
    /** Nesting depth of `for (... of Foo.findAll())` query loops (Purr forbids `await` inside query loops). */
    private inQueryLoop = 0;

    private edit(name: string, entity: string, local: string): string {
        return `purrWorld.Edit<${name}>(${entity}, ${local})`;
    }

    private readRow(row: QueryRow): string {
        this.needs.query(row.cls.name, true);
        return `${row.name}.purr${row.cls.name}`;
    }

    /** The function given to a list's method, while its body is lowered: what its `return`s give (listBlock). */
    private block: { readonly gives: (value: ts.Expression) => string } | null = null;
    /** Calls that give a list's own struct (`cells.find(...)`), as a Map's `get` gives the Map's. */
    private readonly ownStructs = new Set<ts.Node>();
    /** The statements lowered so far, whatever came of each (told). */
    private readonly reached = new Set<ts.Node>();
    /** Those that are no part of the match, for a reason said: nothing inside one is looked at. */
    private readonly outside = new Set<ts.Node>();
    /** How many lines the statements inside the one being lowered wrote, which aren't its own. */
    private nested = 0;
    /** The calls and changes of the body being lowered, each held to account. None outside one. */
    private effects: Effects | null = null;
    /** Why the one being lowered writes no line, once said (because). */
    private reason = false;
    /** What this code works out that's written beside its body: a parameter's value where none is given, a field's as it starts. */
    private readonly workedOut: ts.Expression[] = [];
    /** The innermost statement that was refused. */
    private refusedAt: ts.Node | null = null;
    /** The `@worker` this code is, or is called by: it has only what it is passed, and nothing of the match. */
    private readonly worker: SimMethod | null;
    /** The `@shouldPredict` method this code is, or is called by: it only reads the match. */
    private readonly filter: SimMethod | null;
    /** What was refused because of that. */
    readonly notAsked: Problem[] = [];
    /** What it changes that no line's words say, for the end of it. */
    private unworded: Act | null = null;
    /** The plain class whose method this is: `this` is the value it's called on, `purrMe`. */
    private readonly plain: SimStruct | null;
    /** The statement being lowered and its indent: what an expression needs done before it goes there. */
    private line: { readonly node: ts.Node; readonly indent: number } | null = null;
    /** The parameters it gives away (Helpers.keeps) and changes before, whose own copy it has: each one's name in Purr. */
    private readonly taken = new Map<string, string>();
    /** The parameters whose objects the method changes, which are its caller's: only with PURR_SAY_COPIES. */
    readonly handedBack = new Set<string>();
    /** The code being lowered, all that can name its variables: the method's body, or the start of a field that a constructor works out. */
    private root: ts.Node;
    /** What a call hands each parameter, where other classes' methods stand in for this one: each's own type otherwise. */
    private readonly hands: readonly Hand[] | null;
    /** The calls that were done before their statement, and what each gave: an expression may be asked twice. */
    private readonly done = new Map<ts.Node, Value>();
    /** Whether each call that was asked about only asks: onlyAsks. */
    private readonly harmless = new Map<ts.Node, boolean>();
    /** What each expression was last made into: inTurn. */
    private readonly made = new Map<ts.Node, Value>();
    /** The expressions that are asked whether they have a value (asItIs). */
    private readonly unsure = new Set<ts.Node>();

    constructor(
        private readonly ctx: Context,
        private readonly method: SimMethod,
        private out: Out,
        private readonly problems: Problem[],
        as?: Compile,
    ) {
        this.checker = ctx.checker;
        this.classes = ctx.classes;
        this.tree = ctx.tree;
        this.whole = new Whole(ctx.checker, name => {
            const local = this.find(name.text), list = local?.type.k === "list";
            return local && { whole: inmost(local.type).k === "int" || !!local.rounded, list };
        });
        this.shownIndex = ctx.shownIndex;
        this.support = ctx.support;
        this.customSupport = ctx.customSupport;
        this.owner = method.owner;
        this.runsFor = as?.view ?? method.owner;
        this.worker = as?.worker ?? (method.kind === "worker" || method.kind === "native" ? method : null);
        this.filter = as?.filter ?? (method.kind === "shouldPredict" ? method : null);
        this.form = as?.form ?? (method.kind === "helper" || method.kind === "worker" || method.kind === "native" ? "function" : "entry");
        this.inHelper = this.form !== "entry";
        this.plain = method.owner.kind === "plain" && !method.isStatic ? this.classes.structs.get(method.owner.node) ?? null : null;
        this.isInput = method.owner.kind === "input";
        this.hasMatchedEntity = !method.isStatic && !this.plain || method.params.some(p => p.component !== undefined);
        this.root = method.node.body!;
        this.hands = method.kind === "helper" && !this.plain ? handsOf(this.tree, method) : null;
        for (const [i, p] of method.params.entries()) {
            this.declare(p.name, p.type, p.node.name, isSaidWhole(p.node.type), true,
                p.component ? { tsName: p.name, kind: p.component, ...(p.part ? { part: p.part } : {}) } : undefined);
            if (p.component) {
                this.needs.paramAccess.set(p.name, 0);
                if (p.component === "physics" && p.type.k === "physicsComp" && p.type.name === "Body") {
                    this.bodyParamName = p.name;
                }
                if (p.component === "physics" && p.type.k === "physicsComp" && p.type.name === "CapsuleCollider" && !p.part) {
                    this.capsuleParamName = p.name;
                }
            }
            if (method.begins && !method.begins.written) continue; // It hands on what it's given
            if (saysCopies ? !p.component && (this.replaced(p.node.name as ts.Identifier) || p.type.k === "maybe" && KEPT.has(p.type.of.k) && this.assigned(p.node.name as ts.Identifier))
                : p.type.k === "struct" && p.type.of.plain && this.ctx.helpers.keeps(method.node, i) && this.assigned(p.node.name as ts.Identifier)) {
                // changeState(next) { next.enter(this); this.state = next; }: its caller gave it up, so it's this method's to change
                const local = this.find(p.name)!;
                this.taken.set(p.name, local.purr);
                this.scopes[0]!.set(p.name, { purr: `purrOwn_${p.name}`, type: p.type });
            } else if (p.given || this.opened(i) || this.setsOwn(p)) { // Its value once its default is given it (body), and one of its own to change
                const { given, ...local } = this.find(p.name)!;
                this.taken.set(p.name, local.purr);
                this.scopes[0]!.set(p.name, { ...local, ...(given && !this.setsOwn(p) && !(saysCopies && KEPT.has(valueOf(p.type).k) && this.assigned(p.node.name as ts.Identifier)) ? { given } : {}), purr: `purrOwn_${p.name}` });
            }
        }
        if (method.sender) this.declare(method.sender.name, PLAYER, method.sender.node.name);
    }

    /** A parameter's name in Purr (a Purr keyword gets a _). */
    purrName(name: string): string {
        return this.taken.get(name) ?? this.find(name)?.purr ?? name;
    }

    /** Has nothing said of `name`, whose parameter is refused where it's declared. */
    private leaveOut(name: ts.BindingName): void {
        if (!ts.isIdentifier(name)) for (const e of name.elements) { if (ts.isBindingElement(e)) this.leaveOut(e.name); }
        else {
            const symbol = this.checker.getSymbolAtLocation(name);
            if (symbol) this.unknown.add(symbol);
        }
    }

    /** The body's statements, each a line or more of `out`. False once something in it was refused. */
    body(indent: number): boolean {
        const { effects } = this.out;
        this.effects = this.out.effects = new Effects();
        try {
            const ok = this.bodyOf(indent);
            if (!this.unworded || this.notAsked.length) return ok;
            this.filterCant(this.unworded);
            return false;
        } finally {
            this.effects = null;
            this.out.effects = effects;
        }
    }

    private bodyOf(indent: number): boolean {
        const { begins, returns, node } = this.method, { body } = node;
        const chunk = this.form === "entry" && this.method.eventChunk && heardByEach(this.method)
            ? this.method.params.find(p => p.type.k === "chunk") : undefined;
        if (chunk) this.out.line(indent, `Chunks.Chunk ${this.purrName(chunk.name)} = Chunks.ChunkOf(purrHeard.chunk);`, chunk.node);
        if (this.form === "entry" && this.method.changedField) {
            const valueParams = this.method.params.filter(p => !p.component);
            if (valueParams.length === 1) {
                const p0 = valueParams[0]!;
                this.out.line(indent, `${purrType(p0.type)} ${this.purrName(p0.name)} = purrChange.value;`, p0.node);
            } else if (valueParams.length === 2) {
                const p0 = valueParams[0]!;
                const p1 = valueParams[1]!;
                this.out.line(indent, `${purrType(p0.type)} ${this.purrName(p0.name)} = purrChange.old;`, p0.node);
                this.out.line(indent, `${purrType(p1.type)} ${this.purrName(p1.name)} = purrChange.value;`, p1.node);
            }
        }
        let ok = true;
        if (begins?.refused) for (const p of begins.written!.parameters) if (!this.method.params.some(own => own.node === p)) this.leaveOut(p.name);
        for (const p of this.method.refused ?? []) if (!this.method.params.some(own => own.node === p)) this.leaveOut(p.name);
        const below = this.hands && neededBelow(this.tree, this.method);
        if (below) {
            ok = false;
            this.refuse("PTS0002", below.needs.node, this.leftOutAbove(below.above, this.method, below.needs));
        }
        for (const [i, p] of this.method.params.entries()) {
            const from = this.taken.get(p.name), own = this.find(p.name)!;
            if (from === undefined) continue;
            try {
                this.line = { node: p.node, indent };
                const value = p.given ? this.givenOr(p, from) : this.opened(i) ? `${from}!` : from;
                this.out.line(indent, `${own.given ? "" : "mut "}${purrType(p.type)} ${own.purr} = ${value};`, p.node);
            } catch (e) {
                if (!(e instanceof Refused)) throw e;
                ok = false;
            }
        }
        if (this.method.makes || this.method.inits && !this.method.inits.above) this.keepGiven(indent);
        const used = this.plain && !this.method.makes && !this.method.inits ? this.ctx.helpers.usedOnceReplaced(this.method.node) : null;
        if (used) {
            ok = false;
            const text = used.by.getText().replace(/\s+/g, " "), { name } = this.plain!;
            this.refuse("PTS0002", used.use, `${text.length > 60 ? `${text.slice(0, 57)}...` : text} may have put another ${name} where this one was, and the match keeps one there: ` +
                `this would be the new one. Return right after it, or do this before it.`);
        }
        if (begins && !begins.written) {
            try {
                this.begin(null, indent);
            } catch (e) {
                if (!(e instanceof Refused)) throw e;
                ok = false;
            }
        } else for (const statement of body!.statements) {
            this.refusedAt = null;
            try {
                this.statement(statement, indent);
            } catch (e) {
                if (!(e instanceof Refused)) throw e;
                ok = false;
                this.out.lost(this.refusedAt ?? statement); // Unless why was said, here or where what it uses is declared
            }
        }
        if (ok) {
            if (body) this.neverReached(body);
            for (const at of [...body ? [body] : [], ...this.workedOut]) this.effectsLost(at);
        }
        // One that may end with no return gives nothing then, which its type says
        const last = body?.statements.at(-1);
        // A switch of every value there is ends a method in TypeScript, where Purr wants a line for any other
        const none = returns.k === "maybe" || namesNone(returns);
        if (ok && !none && returns.k !== "void" && last && (ts.isSwitchStatement(last) || ts.isIfStatement(last)) && !leaves(last)) this.out.line(indent, `return ${zeroOf(returns)};`, null);
        if (ok && none && node.flags & ts.NodeFlags.HasImplicitReturn) this.out.line(indent, `return ${zeroOf(returns)};`, null);
        return ok;
    }

    /**
     * Lowers `node` by `run`, and holds it to every front end's one rule: a statement ends as Purr, as an error, or as
     * nothing for a reason given to because(). One that ends as none of them is marked, and purrc says so at its line.
     */
    private told(node: ts.Node, run: () => void): void {
        const { out, nested, reason } = this, { own } = out, before = out.lines.length;
        this.reached.add(node);
        this.nested = 0;
        this.reason = false;
        out.own = [];
        try {
            run();
            if (out.lines.length - before > this.nested) this.effects?.wroteWith(node);
            else if (!this.reason) out.lost(node);
            this.effects?.wroteByName(node, out.own);
        } catch (e) {
            if (e instanceof Refused) this.refusedAt ??= node;
            throw e;
        } finally {
            out.own = own;
        }
        this.nested = nested + out.lines.length - before;
        this.reason = reason;
    }

    /** The statement being lowered writes no line of its own, and this is why. */
    private because(node: ts.Node, why: string): void {
        this.reason = true;
        this.effects?.wroteWith(node);
        this.out.nothing(node, why);
    }

    /** `node`, which is never lowered, and why. */
    private leftOut(node: ts.Node, why: string): void {
        this.outside.add(node);
        this.effects?.excuse(node);
        this.out.nothing(node, why);
    }

    /** `node`'s Purr by `make`, with its mark in it where it does something: Effects. */
    private effect(node: ts.Expression, make: () => Value): Value {
        const { effects, out } = this;
        if (!effects) return make();
        return effects.made(node, () => out.lines.length, make, (value, mark) => {
            const { missing } = value;
            const [code, found] = missing ? mark(value.code, missing.value.code) : mark(value.code);
            return code === value.code ? value : { ...value, code: code!, ...(missing ? { missing: { ...missing, value: { ...missing.value, code: found! } } } : {}) };
        });
    }

    /** Whether something in `node` that is still to be worked out does something. */
    private acts(node: ts.Node): boolean {
        return !this.done.has(node) && (isEffect(node) && !this.onlyAsks(node) || !!ts.forEachChild(node, n => this.acts(n) || undefined));
    }

    /** Whether a call is the engine's or TypeScript's own, and runs no method or constructor of the game's. */
    private givenCall(node: ts.CallExpression | ts.NewExpression): boolean {
        const of = this.checker.getResolvedSignature(node)?.declaration;
        return !of || of.getSourceFile().isDeclarationFile;
    }

    /** Whether nothing is lost with `node`: a call that only works out a value or looks something up, a `new` that only makes one (harmless.ts). */
    private onlyAsks(node: ts.Node): boolean {
        if (!ts.isCallExpression(node) && !ts.isNewExpression(node)) return false;
        let is = this.harmless.get(node);
        if (is === undefined) this.harmless.set(node, is = isHarmless(this.checker, node));
        return is;
    }

    /** Marks each call or change in `body` that was dropped from the line it's in. */
    private effectsLost(body: ts.Node): void {
        for (const node of this.effects?.lost(body, n => this.onlyAsks(n) || ts.isCallExpression(n) && isCalmRead(n)) ?? []) this.out.lost(node);
    }

    /** Marks each statement in `node` that the lowering never came to. A function's are the match's where one of them is. */
    private neverReached(node: ts.Node): void {
        ts.forEachChild(node, child => {
            if (this.outside.has(child)) return;
            if (ts.isFunctionLike(child)) {
                const body = (child as ts.FunctionLikeDeclaration).body;
                if (!body || !ts.isBlock(body) || !body.statements.some(s => this.reached.has(s))) return;
            } else if (ts.isStatement(child) && !ts.isBlock(child) && !this.reached.has(child)) {
                this.out.lost(child);
                return;
            }
            this.neverReached(child);
        });
    }

    /** Whether the method gives its parameter `p` another value: one that is copied wherever it goes, so what the caller has stays. */
    private setsOwn(p: SimParam): boolean {
        if (p.component || !VALUES.has(valueOf(p.type).k)) return false;
        const symbol = this.checker.getSymbolAtLocation(p.node.name);
        const sets = (n: ts.Node): boolean => {
            const place = writes(n);
            return !!place && this.checker.getSymbolAtLocation(skipOuter(place)) === symbol || !!ts.forEachChild(n, sets);
        };
        return !!symbol && sets(this.root);
    }

    /** Whether the `i`th parameter, which always has a value, is handed as one that may have none: a method that stands in for this one may be called without it. */
    private opened(i: number): boolean {
        return this.hands?.[i]?.type.k === "maybe" && this.method.params[i]!.type.k !== "maybe";
    }

    /** What the parameter `p` is, `from` what its call handed over: that, or its default where the call left it out. */
    private givenOr(p: SimParam, from: string): string {
        this.workedOut.push(p.start!);
        const start = this.expression(p.start!, p.type), type = handedType(p);
        this.notShared(p.start!, start);
        const value = this.coerce(start, p.type, p.start!);
        if (type.k === "maybe") return `${from} ?? ${start.strength === undefined ? value : `(${value})`}`;
        const there = type.k === "struct" ? this.isThere({ code: from, type }, type.of, true).code : `${from}${type.k === "rayHit" ? ".entity" : ""} != default`;
        return `${there} ? ${from} : ${start.strength === undefined ? value : `(${value})`}`;
    }

    /** What a call hands `method`: each value it gives, and none for each it leaves out. `bodies`: those it may run. */
    private handedTo(method: SimMethod, hands: readonly Hand[], node: ts.CallExpression | ts.NewExpression, bodies: readonly ts.Node[]): string[] {
        if (method.refused) throw new Refused(); // Said where it's declared
        const given = this.args(node, [leastGiven(method.params), method.params.length]);
        return hands.map(({ type }, i) => given[i] ? this.handed(given[i], type, bodies, i) : zeroOf(type));
    }

    // ---------------------------------------------------------------------------------------------------- statements

    private statement(node: ts.Statement, indent: number): void {
        this.line = { node, indent };
        for (const { name, scope } of this.takings.get(node) ?? []) this.takeOut(name, scope);
        if (this.method.isAsync && !this.worker) this.readFirst(node, indent);
        try {
            this.told(node, () => {
                const act = this.filter && actIn(node, this.checker, this.classes, this.ctx.helpers);
                if (act) throw this.filterCant(act);
                this.statementOf(node, indent);
            });
        } catch (e) {
            if (e instanceof Refused) this.underRefused(node, indent);
            throw e;
        }
        if (this.worker) this.alone(node);
        if (this.filter) this.reads(node);
        const back = this.stepsBack.get(node);
        if (back) this.out.line(indent, back, null);
    }

    /** Lowers statements of one block. What is refused in one is said, and then what is in the next ones. */
    private each(statements: readonly ts.Statement[], indent: number): void {
        let refused: Refused | null = null;
        for (const statement of statements) {
            try {
                this.statement(statement, indent);
            } catch (e) {
                if (!(e instanceof Refused)) throw e;
                refused ??= e;
            }
        }
        if (refused) throw refused;
    }

    /** What is refused in the branches of `node` and in its loop, whose own line was refused before they were come to. */
    private underRefused(node: ts.Statement, indent: number): void {
        const under = ts.isIfStatement(node) ? [node.thenStatement, ...node.elseStatement ? [node.elseStatement] : []]
            : ts.isForStatement(node) || ts.isForOfStatement(node) || ts.isWhileStatement(node) ? [node.statement]
            : ts.isSwitchStatement(node) ? node.caseBlock.clauses.flatMap(c => [...c.statements]) : [];
        if (under.some(s => this.reached.has(s) || ts.isBlock(s) && s.statements.some(own => this.reached.has(own)))) return;
        if ((ts.isForStatement(node) || ts.isForOfStatement(node)) && node.initializer && ts.isVariableDeclarationList(node.initializer)) {
            for (const d of node.initializer.declarations) this.leaveOut(d.name);
        }
        try {
            this.scoped(() => this.each(under, indent + 1));
        } catch (e) {
            if (!(e instanceof Refused)) throw e;
        }
    }

    /**
     * `this.hp + await this.damage()`: TypeScript reads this.hp before the wait, and Purr after it. What a wait in `node`
     * comes after is read on a line before, where other code may change it meanwhile.
     */
    private readFirst(node: ts.Statement, indent: number): void {
        const parts: ts.Node[] = ts.isVariableStatement(node) ? [node.declarationList]
            : ts.isExpressionStatement(node) || ts.isReturnStatement(node) || ts.isIfStatement(node) || ts.isSwitchStatement(node) || ts.isWhileStatement(node) || ts.isDoStatement(node)
                ? node.expression ? [node.expression] : []
            : ts.isForStatement(node) ? [node.initializer, node.condition, node.incrementor].filter(p => !!p) : [];
        const once = ts.isVariableStatement(node) || ts.isExpressionStatement(node) || ts.isReturnStatement(node) || ts.isIfStatement(node) || ts.isSwitchStatement(node);
        for (const part of parts) this.readBefore(part, node, indent, once);
    }

    private readBefore(part: ts.Node, node: ts.Statement, indent: number, once: boolean): void {
        const waits: ts.Node[] = [];
        const visit = (n: ts.Node): void => {
            if (ts.isFunctionLike(n)) return;
            if (ts.isAwaitExpression(n)) waits.unshift(n);
            ts.forEachChild(n, visit);
        };
        visit(part);
        const kept: ts.Node[] = [];
        for (const wait of waits) {
            if (kept.some(k => k.pos <= wait.pos && k.end >= wait.end)) continue;
            const reads: ts.Expression[] = [];
            let fixed = once ? null : wait; // Where what is read can't be on a line before
            for (let at = wait; at !== part; at = at.parent) {
                const up = at.parent, before: ts.Expression[] = [];
                if (ts.isBinaryExpression(up) && at === up.right) {
                    const op = up.operatorToken.kind;
                    if (isAssignment(op)) {
                        // What the place is of: `this.items[this.at] = await ...`. (The value an operator changes: assignment)
                        for (let of = skipOuter(up.left); ts.isPropertyAccessExpression(of) || ts.isElementAccessExpression(of); of = skipOuter(of.expression)) {
                            const parts = [...ts.isElementAccessExpression(of) ? [of.argumentExpression] : [], ...this.namesObject(of.expression) ? [of.expression] : []];
                            const moved = parts.find(p => !this.steady(p));
                            if (moved) throw this.keepFirst(moved);
                        }
                    } else if ([ts.SyntaxKind.AmpersandAmpersandToken, ts.SyntaxKind.BarBarToken, ts.SyntaxKind.QuestionQuestionToken].includes(op)) fixed = up;
                    else before.push(up.left);
                } else if (ts.isCallExpression(up) && at !== up.expression) {
                    const of = ts.isPropertyAccessExpression(up.expression) ? up.expression.expression : null;
                    // (`this.names.push(...)` is the same list still, whatever is in it by then)
                    if (of && !this.steady(of, !!this.isList(of) || !!this.isMap(of) || !!this.isSet(of))) throw this.keepFirst(of);
                    before.push(...up.arguments.slice(0, up.arguments.indexOf(at as ts.Expression)));
                } else if (ts.isNewExpression(up) && up.arguments) before.push(...up.arguments.slice(0, up.arguments.indexOf(at as ts.Expression)));
                else if (ts.isTemplateSpan(up)) {
                    const { templateSpans } = up.parent;
                    before.push(...templateSpans.slice(0, templateSpans.indexOf(up)).map(s => s.expression));
                } else if (ts.isElementAccessExpression(up) && at === up.argumentExpression) before.push(up.expression);
                else if (ts.isArrayLiteralExpression(up)) before.push(...up.elements.slice(0, up.elements.indexOf(at as ts.Expression)).map(e => ts.isSpreadElement(e) ? e.expression : e));
                else if (ts.isObjectLiteralExpression(up)) {
                    for (const p of up.properties.slice(0, up.properties.indexOf(at as ts.ObjectLiteralElementLike))) {
                        if (ts.isPropertyAssignment(p)) before.push(p.initializer);
                        else if (ts.isSpreadAssignment(p)) before.push(p.expression);
                    }
                } else if (ts.isConditionalExpression(up) && at !== up.condition) fixed = up;
                else if (ts.isVariableDeclarationList(up) && up.declarations[0] !== at) fixed = up;
                const moved = before.filter(e => !this.steady(e));
                reads.unshift(...moved);
                if (reads.length && fixed) throw this.keepFirst(reads[0]!);
            }
            for (const read of reads) {
                if (this.done.has(read)) continue;
                this.readBefore(read, node, indent, once);
                const value = this.expression(read);
                if (value.optional || value.missing || value.row || !isEnum(value.type) && !["int", "float", "bool", "text", "vec2", "vec3", "quat", "player"].includes(value.type.k)) throw this.keepFirst(read);
                const name = `purrWas${++this.temps}`;
                this.out.line(indent, `var ${name} = ${value.code};`, node);
                this.done.set(read, { ...value, code: name, strength: undefined });
                kept.push(read);
            }
        }
    }

    private keepFirst(node: ts.Expression): Refused {
        return this.refuse("PTS0002", node, `TypeScript works out ${node.getText()} before the wait in this line, and the match after it. ` +
            `Keep it in a variable on a line before, or keep what is awaited in one: const given = await ...;`);
    }

    /** Whether `node` is an object of the match's, whose fields are changed where it is. */
    private namesObject(node: ts.Expression): boolean {
        return skipOuter(node).kind !== ts.SyntaxKind.ThisKeyword && !this.classAt(skipOuter(node)) && !!this.classes.classOf(this.checker.getNonNullableType(this.checker.getTypeAtLocation(node)).getSymbol());
    }

    /**
     * Whether nothing changes what `node` gives while the method waits: a constant, a variable of its own, a field that is
     * only set as its object spawns. `whole`: whether it is the same one, whatever is in it.
     */
    private steady(node: ts.Expression, whole = false): boolean {
        const e = skipOuter(node);
        if (isConstant(this.classes, e) || ts.isIdentifier(e) || e.kind === ts.SyntaxKind.ThisKeyword || e.kind === ts.SyntaxKind.NullKeyword) return true;
        if (ts.isBinaryExpression(e)) return this.steady(e.left) && this.steady(e.right);
        if (ts.isPrefixUnaryExpression(e)) return this.steady(e.operand);
        if (!ts.isPropertyAccessExpression(e)) return false;
        const field = this.checker.getSymbolAtLocation(e.name);
        if (!field || !this.steady(e.expression)) return false;
        if (field.valueDeclaration?.getSourceFile().isDeclarationFile) return ["x", "y", "z", "w", "length"].includes(e.name.text);
        return !this.ctx.helpers.whileWaiting(field, 0) && (whole || !this.ctx.helpers.whileWaiting(field, 1));
    }

    /**
     * In a worker, or what one calls: refuses what `node`'s code just reached of the match, so the innermost place that
     * reached it is the one named. Every way to the match is a need (Needs), so nothing gets by unseen.
     */
    private alone(node: ts.Node): void {
        const reached = this.needs.reached();
        if (!reached) return;
        this.needs.forget();
        const text = node.getText().split(/\r?\n/)[0]!;
        throw this.workerCant(node, `use ${reached} (\`${text.length > 48 ? text.slice(0, 45) + "..." : text}\`)`,
            "Pass the values it needs as parameters.");
    }

    /** In a `@shouldPredict` method, or what one calls: keeps what `node`'s code just changed of the match, which is said where no line's words do (actIn). */
    private reads(node: ts.Node): void {
        if (!this.needs.changes()) return;
        this.needs.forget();
        const text = node.getText().split(/\r?\n/)[0]!;
        this.unworded ??= { node, does: `change the match (\`${text.length > 48 ? text.slice(0, 45) + "..." : text}\`)` };
    }

    /** What a `@shouldPredict` method can't do, said of the method it calls where it is one. */
    private filterCant({ node, does, fix }: Act): Refused {
        const filter = this.filter!, before = this.problems.length;
        const lead = filter === this.method ? `A @shouldPredict method only reads the match, so ${filter.name} can't ${does}`
            : `${shownName(this.method)} is called by the @shouldPredict method ${shownName(filter)}, which only reads the match, so it can't ${does}`;
        const refused = this.refuse("PTS0017", node, `${lead}. ${fix ?? "Do it in a @simulate method."}`);
        this.notAsked.push(...this.problems.slice(before));
        return refused;
    }

    /** A worker's refusal at `node`: what it can't do and what to write, said of the method the worker calls where it is one. */
    private workerCant(node: ts.Node, what: string, fix: string, why = "has only what it is passed"): Refused {
        const worker = this.worker!;
        if (worker.kind === "native") {
            return this.refuse("PTS0013", node, `@native ${worker.name} cannot ${what}. Pass plain values or typed arrays and keep host calls outside the method.`);
        }
        const lead = worker === this.method ? `A @worker ${why}`
            : `${this.method.owner.name}.${this.method.name} is called by the worker ${worker.owner.name}.${worker.name}, which ${why}`;
        return this.refuse("PTS0013", node, `${lead}, so it can't ${what}. ${fix}`);
    }

    /** `await` in a worker, or in what one calls: a worker runs to its end. */
    private workerAwait(node: ts.AwaitExpression): Refused {
        const awaited = skipOuter(node.expression);
        const callee = ts.isCallExpression(awaited) && ts.isPropertyAccessExpression(awaited.expression) ? awaited.expression : null;
        const cls = callee ? this.classAt(callee.expression) : undefined;
        const other = cls && callee ? this.tree.method(callee.name.text, cls, true) : undefined;
        if (other?.kind === "worker") return this.workerStarts(other, node);
        return this.workerCant(node, "await", "Do the work in it, and await what takes time in the @view or the page code that awaits the worker.",
            "runs to its end without waiting");
    }

    /** A worker, or what one calls, starting the worker `other`. */
    private workerStarts(other: SimMethod, node: ts.Node): Refused {
        return this.workerCant(node, `start the worker \`${other.name}\``,
            "Move what both need to an undecorated static method, and call that.", "runs to its end without waiting");
    }

    /** `Workers.start(Terrain.build, { ... }, ...)` in simulated code or in a worker: refused as the worker's plain call is there. */
    private workersCall(node: ts.CallExpression): Refused {
        const first = node.arguments[0] ? skipOuter(node.arguments[0]) : undefined;
        const cls = first && ts.isPropertyAccessExpression(first) ? this.classAt(first.expression) : undefined;
        const named = cls && first && ts.isPropertyAccessExpression(first) ? this.tree.method(first.name.text, cls, true) : undefined;
        const other = named?.kind === "worker" ? named : null;
        if (this.worker) {
            if (other) return this.workerStarts(other, node);
            return this.workerCant(node, "start a worker with Workers.start", "Move what both need to an undecorated static method, and call that.",
                "runs to its end without waiting");
        }
        return this.refuse("PTS0014", node, `Simulated code can't start ${other ? `the worker \`${other.name}\`` : "a worker"} with Workers.start, ` +
            "because every machine would finish it at a different time. Start it in a @view method or in the page's own code, and send a " +
            "command with what it made if the match needs it.");
    }

    private statementOf(node: ts.Statement, indent: number): void {
        if (ts.isBlock(node)) {
            this.out.line(indent, "{", node);
            this.scoped(() => this.each(node.statements, indent + 1));
            this.out.line(indent, "}", null);
            return;
        }
        if (ts.isVariableStatement(node)) {
            const isConst = (node.declarationList.flags & ts.NodeFlags.Const) !== 0;
            let refused: unknown = null;
            for (const d of node.declarationList.declarations) { // (One that is refused says nothing of the next)
                try {
                    this.told(d, () => this.variable(d, isConst, indent));
                } catch (err) {
                    if (!(err instanceof Refused)) throw err;
                    refused = err;
                }
            }
            if (refused) throw refused;
            this.reason = true; // Each says its own
            return;
        }
        if (ts.isExpressionStatement(node)) {
            this.expressionStatement(node.expression, node, indent);
            return;
        }
        if (ts.isIfStatement(node)) {
            const condClean = skipOuter(node.expression);
            if (ts.isIdentifier(condClean) && this.find(condClean.text)?.componentParam) {
                this.because(node, `${condClean.text} is always there`);
                this.statement(node.thenStatement, indent);
                if (node.elseStatement) this.leftOut(node.elseStatement, "it never runs");
                return;
            }
            const condition = this.condition(node.expression).code;
            this.out.line(indent, `if (${condition})`, node);
            this.branch(node.thenStatement, indent);
            if (node.elseStatement) {
                this.out.line(indent, "else", node.elseStatement);
                this.branch(node.elseStatement, indent);
            }
            return;
        }
        if (ts.isReturnStatement(node) && this.block) {
            if (!node.expression) throw this.refuse("PTS0002", node, "This function needs to return a value on every path");
            this.out.line(indent, `return ${this.block.gives(node.expression)};`, node);
            return;
        }
        if (ts.isReturnStatement(node)) {
            if (!node.expression) {
                const { makes, returns } = this.method;
                this.out.line(indent, makes ? "return purrMe;" : returns.k === "void" ? "return;" : `return ${zeroOf(returns)};`, node);
                return;
            }
            if (this.method.returns.k === "void" && nothing(node.expression) === "undefined") {
                this.out.line(indent, "return;", node);
                return;
            }
            if (this.method.returns.k === "void") throw this.refuse("PTS0002", node, "This method can't return a value");
            const given = this.expression(node.expression, this.method.returns);
            // What a worker returns is the page's own copy, and the worker is over: nothing is shared. Nor is a variable
            // this method made, or took out of its place, which nothing else names and which is gone when it returns
            const returned = skipOuter(node.expression), name = ts.isIdentifier(returned) ? this.checker.getSymbolAtLocation(returned)?.valueDeclaration : undefined;
            const made = ts.isIdentifier(returned) ? this.find(returned.text) : undefined;
            if (this.method.kind !== "worker" && this.method.kind !== "native" && !(made && !made.given && !made.row && !made.optional) && !(name && this.ctx.helpers.naming.takenBefore(name, node))) {
                this.notShared(node.expression, given);
            }
            const value = this.coerce(given, this.method.returns, node.expression);
            this.out.line(indent, `return ${value};`, node);
            return;
        }
        if (ts.isWhileStatement(node)) {
            this.out.line(indent, `while (${this.condition(node.expression).code})`, node);
            this.branch(node.statement, indent);
            return;
        }
        if (ts.isForStatement(node)) {
            this.forLoop(node, indent);
            return;
        }
        if (ts.isForOfStatement(node)) {
            this.forOf(node, indent);
            return;
        }
        if (ts.isBreakStatement(node) || ts.isContinueStatement(node)) {
            if (node.label) throw this.refuse("PTS0002", node, "Labeled break and continue aren't supported");
            this.out.line(indent, ts.isBreakStatement(node) ? "break;" : "continue;", node);
            return;
        }
        if (ts.isEmptyStatement(node)) return this.because(node, "it says nothing");
        if (ts.isSwitchStatement(node)) {
            this.switchStatement(node, indent);
            return;
        }
        if (functionOf(node)) throw this.notMade(node as ts.FunctionDeclaration);
        const what = ts.isDoStatement(node) ? "do ... while isn't supported. Use while."
            : ts.isThrowStatement(node) || ts.isTryStatement(node) ? "throw and try aren't supported in simulated code. Use if and return."
            : ts.isForInStatement(node) ? "for ... in isn't supported. Use for ... of or a counted for."
            : ts.isFunctionDeclaration(node) || ts.isClassDeclaration(node) ? "Functions and classes can't be declared inside a simulated method. Use a class method."
            : ts.isLabeledStatement(node) ? "Only a loop can have a label. Put these lines in a method and leave it with return."
            : "This statement isn't supported in simulated code";
        throw this.refuse("PTS0002", node, what);
    }

    /** Refuses a function made here that isn't one of the class's methods to the match (lifted.ts). */
    private notMade(made: ts.VariableDeclaration | ts.FunctionDeclaration): Refused {
        const { at, said } = new LocalFunctions(this.checker).cannot(made) ?? { at: made, said: "Functions can't be used as values here. Write a method." };
        const refused = said ? this.refuse("PTS0002", at, said) : new Refused();
        this.stillNamed(made.name as ts.Identifier, null);
        return refused;
    }

    /** The cases of a switch as Purr has them: of a whole number or an enum, each a constant, and no two the same. Null where one is not. */
    private constantCases(node: ts.SwitchStatement, selector: Value): ReadonlyMap<ts.CaseOrDefaultClause, string> | null {
        const of = selector.type, own = ownEnum(of), cases = new Map<ts.CaseOrDefaultClause, string>();
        if (of.k !== "int" && of.k !== "enum" && !own || selector.optional || selector.missing) return null;
        for (const clause of node.caseBlock.clauses) {
            if (!ts.isCaseClause(clause)) continue;
            const value = this.expression(clause.expression, of), named = this.classes.enumNumber(skipOuter(clause.expression));
            const label = of.k === "enum" ? sameType(value.type, of) && value.code.startsWith(`${purrType(of)}.`) ? value.code : null
                : own ? sameType(value.type, of) && value.code.startsWith(`${own.purr}.`) ? value.code : null
                : value.type.k === "enum" && named !== undefined ? `${named}` // case Walk.Run: of an i32
                : value.type.k !== "int" ? null : value.whole !== undefined ? intText(value.whole) : /^-?\d+$/.test(value.code) ? value.code : null;
            if (label === null || [...cases.values()].includes(label)) return null;
            cases.set(clause, label);
        }
        return cases;
    }

    /** ...of any other value, and of cases that are worked out: which of them is the first that is equal, asked in their order, is what Purr's switch is of. */
    private askedCases(node: ts.SwitchStatement, selector: Value, indent: number): { readonly of: string; readonly cases: ReadonlyMap<ts.CaseOrDefaultClause, string> } {
        const { expression: on, caseBlock: { clauses } } = node, said = on.getText();
        if (selector.missing) selector = this.settled(selector, on, true);
        const { type } = selector, may = selector.optional ? orNone(type, noneOf(selector)) : null;
        if (!isAsked(type) && !["entity", "player"].includes(type.k) || selector.optional && !may) throw this.refuse("PTS0002", on, `switch doesn't work on ${spoken(type)}. Use if and else if.`);
        const sure = selector.code === "true", kept = `purrOf${++this.temps}`;
        if (!sure) this.out.line(indent, `${type.k === "entity" ? "var" : purrType(may ?? type)} ${kept} = ${may ? this.coerce(selector, may, on) : selector.code};`, node);
        const it: Value = { code: may ? `${kept}!` : kept, type }, cases = new Map<ts.CaseOrDefaultClause, string>(), asks: string[] = [];
        for (const clause of clauses) {
            if (!ts.isCaseClause(clause)) continue;
            const { expression: e } = clause, none = nothing(e);
            let is: Value;
            if (none && may) {
                if (noneOf(selector) !== none) {
                    throw this.refuse("PTS0002", e, noneOf(selector) === "either" ? `${said} can be null or undefined, and the match can't tell which. Use an if with == null.`
                        : `${said} is ${noneOf(selector)} when empty, never ${none}. Use case ${noneOf(selector)}.`);
                }
                is = { code: `${kept} == null`, type: BOOL, strength: STRENGTH["=="] };
            } else if (none && type.k !== "entity") throw this.neverNone(on, type, none, "===");
            else if (sure) is = this.truth(e, this.asItIs(e, BOOL), true);
            else {
                const value = this.present(this.expression(e, type), e), both = isNumber(counted(it).type) && isNumber(counted(value).type) && !sameType(type, value.type);
                if (!both && !sameType(type, value.type) && !(type.k === "entity" && value.type.k === "entity")) throw this.refuse("PTS0002", e, `Can't compare ${spoken(type)} with ${spoken(value.type)}.`);
                const as = both ? this.arith(counted(it), counted(value)) : type;
                is = none ? this.namesOne(on, it, false) : { code: `${this.operand(it, as, on, STRENGTH["=="])} == ${this.operand(value, as, e, STRENGTH["=="] + 1)}`, type: BOOL, strength: STRENGTH["=="] };
                if (may) is = { code: `${kept} != null && ${is.code}`, type: BOOL, strength: STRENGTH["&&"] };
            }
            asks.push(`${held(is, STRENGTH["?"] + 1)} ? ${asks.length}`);
            cases.set(clause, `${asks.length - 1}`);
        }
        return { of: asks.length ? `${asks.join(" : ")} : -1` : "-1", cases };
    }

    /** A switch, none of whose cases falls into the next. */
    private switchStatement(node: ts.SwitchStatement, indent: number): void {
        const selector = this.asItIs(node.expression, INT), { clauses } = node.caseBlock, constant = this.constantCases(node, selector);
        const { of, cases } = constant ? { of: selector.code, cases: constant } : this.askedCases(node, selector, indent);
        this.out.line(indent, `switch (${of})`, node);
        this.out.line(indent, "{", null);
        this.scoped(() => clauses.forEach((clause, i) => {
            if (ts.isCaseClause(clause)) this.out.line(indent + 1, `case ${cases.get(clause)}:`, clause);
            else {
                this.out.line(indent + 1, "default:", clause);
            }
            if (!clause.statements.length) return; // A label of the next clause's code
            const names = this.scopes[this.scopes.length - 1]!, before = new Map(names);
            this.each(clause.statements, indent + 2);
            for (const [name, { taken }] of names) { // Its own in this clause alone (takeOut)
                if (taken && before.has(name)) names.set(name, before.get(name)!);
                else if (taken) names.delete(name);
            }
            if (i < clauses.length - 1 && !clause.statements.some(leaves)) {
                throw this.refuse("PTS0002", clause, "This case falls through to the next. End it with break or return.");
            }
            if (!endsInJump(clause.statements)) this.out.line(indent + 2, "break;", null);
        }));
        this.out.line(indent, "}", null);
    }

    private branch(node: ts.Statement, indent: number): void {
        if (ts.isBlock(node)) this.statement(node, indent);
        else {
            this.out.line(indent, "{", node);
            this.scoped(() => this.statement(node, indent + 1));
            this.out.line(indent, "}", null);
        }
    }

    private scoped(run: () => void): void {
        this.scopes.push(new Map());
        try { run(); } finally { this.scopes.pop(); }
    }

    /** Keeps the name of a variable whose declaration was refused, so that later lines say nothing wrong of it. */
    private stillNamed(name: ts.Identifier, type: PType | null): void {
        const tsType = this.checker.getTypeAtLocation(name), struct = this.classes.structOfType(tsType);
        const { flags } = this.checker.getBaseTypeOfLiteralType(this.checker.getNonNullableType(tsType)), none = noneIn(tsType);
        const value: PType = struct ? { k: "struct", of: struct } : (flags & ts.TypeFlags.StringLike) !== 0 ? TEXT : (flags & ts.TypeFlags.BooleanLike) !== 0 ? BOOL : FLOAT;
        const fallback: PType = type ?? (none && !struct ? orNone(value, none) ?? value : value);
        this.declare(name.text, fallback, name, fallback.k === "float", false, undefined, struct ? this.absentToo(name) : undefined);
        const symbol = this.checker.getSymbolAtLocation(name);
        const isPlain = struct || flags & (ts.TypeFlags.NumberLike | ts.TypeFlags.StringLike | ts.TypeFlags.BooleanLike);
        if (symbol && !type && (this.classes.isReference(name) || !isPlain)) this.unknown.add(symbol);
    }

    private variable(d: ts.VariableDeclaration, isConst: boolean, indent: number): void {
        try {
            this.declared(d, isConst, indent);
        } catch (err) {
            if (err instanceof Refused && ts.isIdentifier(d.name) && !this.find(d.name.text)) {
                if (RESERVED.test(d.name.text)) this.leaveOut(d.name);
                else this.stillNamed(d.name, null);
            }
            throw err;
        }
    }

    private declared(d: ts.VariableDeclaration, isConst: boolean, indent: number): void {
        if (functionOf(d)) throw this.notMade(d);
        if (!ts.isIdentifier(d.name)) {
            const named = (name: ts.BindingName): void => ts.isIdentifier(name) ? this.stillNamed(name, null)
                : name.elements.forEach(e => { if (!ts.isOmittedExpression(e)) named(e.name); });
            const refused = this.refuse("PTS0002", d.name, "Destructuring isn't supported here. Declare each variable.");
            named(d.name);
            throw refused;
        }
        const place = this.named(d.name);
        if (!d.initializer) {
            if (place?.gets && this.nameObject(d.name, indent, d)) return;
            // `let best: number | undefined;` is undefined, and one TypeScript has set before it's read starts as its zero
            const type = d.type && this.classes.typeOfNode(d.type, d.name);
            if (type === null) throw new Refused();
            if (!type) throw this.refuse("PTS0002", d.name, `${d.name.text} needs a type or a value, like let ${d.name.text}: f32.`);
            if (!CARRIED.includes(valueOf(type).k)) throw this.refuse("PTS0002", d.name, `${d.name.text} needs a starting value.`);
            const purr = this.declare(d.name.text, type, d.name);
            this.out.line(indent, `${this.assigned(d.name) ? "mut " : ""}${purrType(type)} ${purr} = ${zeroOf(type)};`, d);
            return;
        }
        let type: PType | null = null;
        // const shape = { radius: 1 }; Navigation.setObstacle(this, shape);
        const settings = d.type ? null : this.settingsNamed(d.name, skipOuter(d.initializer));
        if (d.type) {
            type = this.classes.typeOfNode(d.type, d.name);
            if (!type) throw new Refused();
        } else if (settings) {
            type = settings;
        } else {
            const container = this.classes.containerFromInit(d.initializer, d.name, false);
            if (container === null) throw new Refused();
            if (container) type = container;
            else if (isEmptyList(d.initializer)) type = this.putIn(d.name);
        }
        const init = skipOuter(d.initializer);
        if (place && pickedBy(place.of) && this.nameObject(d.name, indent, d)) return; // (`[...this.ps].sort(...).pop()!` takes none of this.ps out)
        if (ts.isCallExpression(init) && ts.isPropertyAccessExpression(init.expression)
            && (init.expression.name.text === "pop" || init.expression.name.text === "shift")
            && this.isList(init.expression.expression)) {
            // const last = items.pop() / const first = items.shift(): element taken out (zero from an empty list)
            const op = init.expression.name.text;
            const list = this.receiver(init.expression.expression);
            if (list.type.k !== "list") throw this.refuse("PTS0002", init, `${op} only works on a list here`);
            const element = list.type.of;
            if (type && !sameType(valueOf(type), element)) {
                throw this.refuse("PTS0001", d.initializer, `Expected ${spoken(type)}, got ${spoken(element)}`);
            }
            // (undefined from an empty list, which TypeScript has it asked for where it isn't written `items.pop()!`)
            const may = type?.k === "maybe" ? type : this.absentToo(d.name) && orNone(element, "undefined") || element;
            const isWhole = inmost(element).k === "float" && !!list.rounded && (element.k === "list" ? this.whole.isListKept(d.name) : !this.assigned(d.name) || this.whole.isKept(d.name));
            const purr = this.declare(d.name.text, may, d.name, isWhole), { name } = d;
            this.notHalved(element, () => this.ctx.sharing.halvedIn(name as ts.Identifier, init));
            this.notHadStill(init);
            this.out.line(indent, `mut ${purrType(may)} ${purr} = ${zeroOf(may)};`, d);
            this.listChange(init, init.expression.expression, op, d, indent, purr);
            this.effects?.wrote(init);
            return;
        }
        let value: Value;
        let code: string;
        const sorted = this.sortOfCopy(init), named = !!place && (!!this.classes.heldAt(init) || this.ctx.helpers.naming.plan(d.name).how !== "copy");
        try {
            if (this.nameObject(d.name, indent, d)) return;
            const from = !type && this.asksOf(d.name) ? unsaid(d.initializer) : d.initializer;
            if (!type && this.asksOf(d.name)) this.ask(from);
            value = sorted ? this.receiver(sorted.list) : this.expression(from, type ?? undefined);
            if (!named) this.notShared(d.initializer, value, true);
            if (value.type.k === "void") throw this.refuse("PTS0002", d.initializer, "This returns nothing, so it can't be stored");
            if (value.row) throw this.refuse("PTS0002", d.initializer, "A loop's entity can't be stored in a variable. Use the loop variable directly.");
            if (value.missing && !type) value = this.settled(value, d.initializer, value.type.k !== "bool" || this.asksOf(d.name, asksWhich));
            if (value.optional && !type && saysCopies && KEPT.has(value.type.k) && this.assigned(d.name)) { // const l = this.map.get(1); if (l) l.push(4);
                type = { k: "maybe", of: value.type, none: noneIn(this.checker.getTypeAtLocation(d.name)) ?? noneOf(value) };
            } else if (value.optional && !type && !isConst && !["list", "map", "set"].includes(value.type.k) && this.assigned(d.name)) {
                type = orNone(value.type, noneIn(this.checker.getTypeAtLocation(d.name)) ?? noneOf(value)); // let best = this.best; best = 3;
            }
            if (value.optional && !(type && (type.k === "maybe" || namesNone(type)))) {
                if (!isConst && this.assigned(d.name)) {
                    throw this.refuse("PTS0002", d.name, `${d.name.text} may be ${noneOf(value) === "undefined" ? "undefined" : "null"}. ` +
                        `Use ${d.initializer.getText()} ?? fallback before reassigning it.`);
                }
                if (value.type.k === "struct" || named && value.type.k === "list") this.unchangedFrom(d.name, this.holdersOf(d.initializer), blockOf(d));
                if ((value.type.k === "list" || value.type.k === "struct") && this.listedIn(d.initializer)) this.unchangedPick(d);
                const purr = this.declare(d.name.text, value.type, d.name, value.rounded && (value.type.k === "float" ? !this.assigned(d.name) : value.type.k === "list" && this.whole.isListKept(d.name)), value.type.k === "struct", undefined, value.optional);
                this.out.line(indent, `var ${purr} = ${value.there ? `${value.there} ? ${value.code} : null` : value.code};`, d);
                return;
            }
            if (!type) type = (value.whole !== undefined || value.number && !isConst) && value.type.k === "int" ? FLOAT : value.type;
            code = this.coerce(value, type, d.initializer);
            if (sorted && !code.endsWith(saidCopy)) code += saidCopy; // (`this.scores.toSorted()` puts a list of its own in order)
            const init = d.initializer, name = d.name;
            if (!named) this.notHalved(type, () => this.ctx.sharing.halvedIn(name, init));
        } catch (err) {
            if (err instanceof Refused) this.stillNamed(d.name, type);
            throw err;
        }
        // A const list, map, set, Geometry.Mesh, Navigation.NavMesh or Audience changed in place is mut in Purr too
        const mutable = !!sorted || (!isConst || type.k === "maybe" || type.k === "shared" || type.k === "struct" || type.k === "list" || type.k === "map" || type.k === "set" || type.k === "geoMesh" || type.k === "navMesh" || type.k === "audience") && this.assigned(d.name);
        // A whole number kept whole (`let i = 0` counted up, `let cell = Math.floor(x)`): an i32's place takes it as it is
        const whole = type.k === "float" && (!!value.rounded || value.whole !== undefined || !!value.number) && (!mutable || this.whole.isKept(d.name))
            || type.k === "list" && inmost(type).k === "float" && (!!value.rounded || isEmptyList(d.initializer)) && this.whole.isListKept(d.name);
        // A Map's struct named here is the Map's own in TypeScript and a copy in the match: read, never changed
        // (One picked with ?? or ? :, and put back once it's changed, is one of its own till then)
        const held = type.k === "struct" && (named && !mutable || this.holdsMapValue(d.initializer) && (named || !mutable || !!this.ctx.helpers.naming.apart(d, this.picksOf(d.initializer))));
        const purr = this.declare(d.name.text, type, d.name, whole, held);
        // const dead = this.bag.filter(s => s.count < 1); this.bag = this.bag.filter(s => s.count >= 1);
        const parting = !held && hasObjects(type) && this.ctx.sharing.ownsThose(d), parted = parting === true;
        const from = parted ? [] : held ? this.holdersOf(d.initializer) : hasObjects(type) ? this.listsOf(d.initializer) : named && type.k === "list" ? this.holdersOf(d.initializer) : [];
        this.unchangedFrom(d.name, from, blockOf(d));
        if ((type.k === "list" || type.k === "struct") && this.listedIn(d.initializer) || !named && (type.k === "list" || type.k === "map" || type.k === "set")) this.unchangedPick(d);
        const shares = !parted && hasObjects(type) ? this.sharedFrom(d.initializer) : null;
        if (shares) {
            const scope = this.scopes[this.scopes.length - 1]!;
            scope.set(d.name.text, { ...scope.get(d.name.text)!, shares, ...(typeof parting === "string" ? { had: parting } : {}) });
        }
        if ((type.k === "devices" || type.k === "camera" || type.k === "screen") && mutable) {
            throw this.refuse("PTS0002", d.name, "Devices are read-only");
        }
        // The camera and the screen are the one local singleton Sample takes: a name for it, with no line of its own
        if (type.k === "camera" || type.k === "screen") return this.because(d, ANOTHER_NAME);
        // A part of the devices is named by Purr's own type (Keyboard, Mouse): var says it
        this.out.line(indent, `${mutable ? "mut " : ""}${type.k === "devices" ? "var" : purrType(type)} ${purr} = ${code};`, d);
        if (sorted) {
            this.out.line(indent, this.sortLine(purr, (type as { of: PType }).of, sorted.call), d);
            this.effects?.wrote(sorted.call);
        }
    }

    /** `[...this.scores].sort(...)`, `this.scores.toSorted(...)`: a new list, put in order. Null for one that sorts a list where it's kept. */
    private sortOfCopy(node: ts.Expression): { readonly call: ts.CallExpression; readonly list: ts.Expression } | null {
        const e = skipOuter(node);
        if (!ts.isCallExpression(e) || !ts.isPropertyAccessExpression(e.expression) || !this.isList(e.expression.expression)) return null;
        const { name: { text }, expression: list } = e.expression, on = skipOuter(list);
        const fresh = ts.isArrayLiteralExpression(on) || ts.isCallExpression(on) && !(ts.isPropertyAccessExpression(on.expression) && ORDERS.has(on.expression.name.text) && !this.sortOfCopy(on));
        return ORDERED.has(text) || ORDERS.has(text) && fresh ? { call: e, list } : null;
    }

    /**
     * What a variable names (Classes.named), where that is written by its place: with PURR_SAY_COPIES a second name shares the
     * object as it is, and only one that a line looks up (`this.bag.indexOf(slot)`) needs to know where it is.
     */
    private named(e: ts.Node): NamedPlace | null {
        const named = this.classes.named(e);
        return named && saysCopies && !this.ctx.helpers.naming.looksUp(e as ts.Identifier) ? null : named;
    }

    /** Whether `name` itself is assigned: `x = [1];`, not `x.push(1);`. */
    private replaced(name: ts.Identifier): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        let found = false;
        const visit = (node: ts.Node): void => {
            const to = ts.isBinaryExpression(node) && node.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && node.operatorToken.kind <= ts.SyntaxKind.LastAssignment
                ? skipOuter(node.left) : ts.isPrefixUnaryExpression(node) || ts.isPostfixUnaryExpression(node) ? skipOuter(node.operand) : null;
            if (to && ts.isIdentifier(to) && this.checker.getSymbolAtLocation(to) === symbol
                && !(ts.isPrefixUnaryExpression(node) && node.operator !== ts.SyntaxKind.PlusPlusToken && node.operator !== ts.SyntaxKind.MinusMinusToken)) found = true;
            else if (!found) node.forEachChild(visit);
        };
        visit(this.root);
        return found;
    }

    /** Whether code asks if the variable `name` has a value, which TypeScript may be sure of and wrong: `const slot = this.slots[i]; if (slot)`. */
    private asksOf(name: ts.Identifier, asks: (node: ts.Expression) => boolean = asksWhether): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        const visit = (n: ts.Node): boolean => ts.isIdentifier(n) && n !== name && this.checker.getSymbolAtLocation(n) === symbol && (asks(n) || asks === asksWhether && (this.isForNone(n) || isShown(this.checker, n))) || !!ts.forEachChild(n, visit);
        return visit(this.root);
    }

    /** Whether `node` is given to what may have nothing, and has that too then: `return slot;` of a method that gives `Slot | undefined`. */
    private isForNone(node: ts.Expression): boolean {
        const type = this.checker.getContextualType(node);
        return !!type && type.isUnion() && type.types.some(t => t.flags & (ts.TypeFlags.Undefined | ts.TypeFlags.Null));
    }

    /** Whether a variable is ever changed after it's declared: assigned, or a list/map/set of it changed in place. */
    private assigned(name: ts.Identifier): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        let found = false;
        // What a write changes: items[i], items.length, and struct list fields like nav.vertices change their root.
        // runner.hp changes the runner, whatever names it: no variable
        const isOfIt = (e: ts.Expression): boolean => {
            e = skipOuter(e);
            for (;;) {
                // const slot = bag[0]!; slot.count += 1; and brains.get(key)!.go(): what has it is changed
                const named = this.checker.getSymbolAtLocation(e) === symbol ? null : this.named(e), listed = named && sourcesOf(named.of);
                if (listed) return listed.some(isOfIt);
                if (named) e = skipOuter(named.of);
                else if (ts.isElementAccessExpression(e) || ts.isPropertyAccessExpression(e)) {
                    e = skipOuter(e.expression);
                    if (this.classes.isReference(e)) return false;
                } else if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && ["get", "find", "values"].includes(e.expression.name.text)) e = skipOuter(e.expression.expression);
                else return ts.isIdentifier(e) && this.checker.getSymbolAtLocation(e) === symbol;
            }
        };
        const visit = (node: ts.Node): void => {
            if (found) return;
            const changed = this.classes.changed(node, method => LIST_CHANGES.has(method) || MAP_CHANGES.has(method)
                || SET_CHANGES.has(method) || GEO_MESH_CHANGES.has(method) || VALUE_CHANGES.has(method), plain => this.ctx.helpers.changesOwn(plain));
            found = !!changed && isOfIt(changed);
            node.forEachChild(visit);
        };
        visit(this.root);
        return found;
    }

    private forLoop(node: ts.ForStatement, indent: number): void {
        this.scoped(() => {
            let init = "";
            if (node.initializer) {
                if (!ts.isVariableDeclarationList(node.initializer) || node.initializer.declarations.length !== 1) {
                    throw this.refuse("PTS0002", node.initializer, "A for loop must declare one variable, like let i = 0");
                }
                const d = node.initializer.declarations[0]!;
                if (!ts.isIdentifier(d.name) || !d.initializer) {
                    throw this.refuse("PTS0002", d, "A for loop's variable needs a plain name and a starting value");
                }
                let type: PType | null = d.type ? this.classes.typeOfNode(d.type, d.name) : null;
                if (d.type && !type) throw new Refused();
                const value = this.expression(d.initializer, type ?? undefined);
                if (!type) type = (value.whole !== undefined || value.number) && value.type.k === "int" ? FLOAT : value.type;
                // A counter from a whole number by whole steps (i++, i += 2) is whole: an i32's place takes it
                const whole = type.k === "float" && (!!value.rounded || value.whole !== undefined || !!value.number) && this.whole.isKept(d.name);
                const purr = this.declare(d.name.text, type, d.name, whole);
                // Its step changes it; its body may too, and then it's mut
                const changed = this.changes(node.statement, d.name) || !!node.condition && this.changes(node.condition, d.name);
                init = `${changed ? "mut " : ""}${purrType(type)} ${purr} = ${this.coerce(value, type, d.initializer)}`;
            }
            const condition = node.condition ? this.condition(node.condition).code : "";
            const step = node.incrementor ? this.step(node.incrementor) : "";
            this.out.line(indent, `for (${init}; ${condition}; ${step})`, node);
            this.branch(node.statement, indent);
        });
    }

    /** snap() is the match's word for its entity this tick, in a method another calls too; an input's code isn't the match's. */
    private snapHere(node: ts.CallExpression): void {
        if (!this.isInput) return;
        const call = node.getText();
        throw this.refuse("PTS0002", node, `An input's sample can't snap. Call ${call} in a @simulate, @on or @command method.`);
    }

    /** What `const own = [];` holds, by what is put in it: `own.push(this.name)`, `own[0] = 1`. */
    private putIn(name: ts.Identifier): PType {
        const symbol = this.checker.getSymbolAtLocation(name), found: PType[] = [];
        const put = (e: ts.Expression): void => {
            const type = this.checker.getTypeAtLocation(ts.isSpreadElement(e) ? e.expression : e), of = ts.isSpreadElement(e) ? this.checker.getIndexTypeOfType(type, ts.IndexKind.Number) : type;
            const held = of && this.classes.typeOfType(this.checker.getBaseTypeOfLiteralType(of), e);
            if (!held) throw new Refused();
            if (!found.some(t => sameType(t, held))) found.push(held);
        };
        const visit = (n: ts.Node): void => {
            const by = ts.isIdentifier(n) && n !== name && this.checker.getSymbolAtLocation(n) === symbol ? n.parent : undefined, up = by?.parent;
            if (by && ts.isPropertyAccessExpression(by) && ["push", "unshift"].includes(by.name.text) && ts.isCallExpression(up!)) up.arguments.forEach(put);
            else if (by && ts.isElementAccessExpression(by) && by.expression === n && ts.isBinaryExpression(up!) && up.left === by && up.operatorToken.kind === ts.SyntaxKind.EqualsToken) put(up.right);
            ts.forEachChild(n, visit);
        };
        visit(this.root);
        const list = found.length === 1 ? this.classes.listOf(found[0]!, name, name) : undefined;
        if (list) return list;
        if (list === null) throw new Refused();
        throw this.refuse("PTS0001", name, `Give this list a type, like const ${name.text}: i32[] = [];`);
    }

    private changes(body: ts.Node, name: ts.Identifier): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        let found = false;
        const visit = (node: ts.Node): void => {
            const target = ts.isBinaryExpression(node) && isAssignment(node.operatorToken.kind) ? node.left
                : (ts.isPrefixUnaryExpression(node) || ts.isPostfixUnaryExpression(node)) ? node.operand : null;
            if (target && ts.isIdentifier(target) && this.checker.getSymbolAtLocation(target) === symbol) found = true;
            if (!found) node.forEachChild(visit);
        };
        visit(body);
        return found;
    }

    private step(node: ts.Expression): string {
        if ((ts.isPostfixUnaryExpression(node) || ts.isPrefixUnaryExpression(node))
            && (node.operator === ts.SyntaxKind.PlusPlusToken || node.operator === ts.SyntaxKind.MinusMinusToken)) {
            const target = this.target(node.operand);
            if (target.kind !== "plain") throw this.refuse("PTS0002", node, "A for loop's step must change its own variable");
            return `${target.code}${node.operator === ts.SyntaxKind.PlusPlusToken ? "++" : "--"}`;
        }
        if (ts.isBinaryExpression(node) && isAssignment(node.operatorToken.kind)) {
            const target = this.target(node.left);
            if (target.kind !== "plain") throw this.refuse("PTS0002", node, "A for loop's step must change its own variable");
            return `${target.code} ${node.operatorToken.getText()} ${this.changeBy(node.left, node.operatorToken.getText(), node.right, target.type,
                this.expression(node.right, target.type), node)}`;
        }
        throw this.refuse("PTS0002", node, "A for loop's step must change its variable, like i++ or i += 2");
    }

    /** for (const runner of Runner.findAll()): a query of the class's entities, in the match's order. */
    private forOf(node: ts.ForOfStatement, indent: number): void {
        const iterated = node.expression;
        const definedEnt = this.findAllEntityOf(iterated);
        const cls = definedEnt ? undefined : this.findAllOf(iterated);
        if (this.worker && (definedEnt || cls)) {
            throw this.workerCant(iterated, `loop over ${iterated.getText()}, the match's entities`, "Pass a list of the values it needs of them.");
        }
        if (this.isInput && (definedEnt || cls)) {
            throw this.refuse("PTS0002", iterated, "An input's sample can only read devices. Loop over findAll() in simulated code.");
        }
        if (definedEnt) {
            if (!ts.isVariableDeclarationList(node.initializer) || node.initializer.declarations.length !== 1
                || !ts.isIdentifier(node.initializer.declarations[0]!.name)) {
                throw this.refuse("PTS0002", node.initializer, "for ... of needs one variable, like const item");
            }
            const name = node.initializer.declarations[0]!.name as ts.Identifier;
            this.needs.query(definedEnt.name);
            const row = `purrRow${++this.temps}`;
            this.out.line(indent, `foreach (var ${row} in purrAll${definedEnt.name})`, node);
            this.out.line(indent, "{", null);
            this.inQueryLoop++;
            try {
                this.scoped(() => {
                    this.scopes[this.scopes.length - 1]!.set(name.text, {
                        purr: `${row}.entity`, type: { k: "defined", of: definedEnt },
                    });
                    if (ts.isBlock(node.statement)) {
                        this.each(node.statement.statements, indent + 1);
                    } else this.statement(node.statement, indent + 1);
                });
            } finally {
                this.inQueryLoop--;
            }
            this.out.line(indent, "}", null);
            return;
        }
        if (!cls) {
            const pairs = mapCopied(iterated), container = pairs && this.isMap(pairs.target) ? { kind: "map" as const, ...pairs, copied: true } : this.iteratedContainer(iterated);
            if (container) {
                if (pairs && ts.isCallExpression(bare(iterated))) this.effects?.wrote(bare(iterated) as ts.CallExpression); // Array.from(this.byId)
                this.forOfContainer(node, container, indent);
                return;
            }
        }
        if (!cls && (this.isList(iterated) || this.isText(iterated))) {
            // A list's elements, each a copy, in order
            const name = ts.isVariableDeclarationList(node.initializer) ? node.initializer.declarations[0]?.name : undefined;
            if (!name || !ts.isIdentifier(name)) throw this.refuse("PTS0002", node.initializer, name ? this.notApart(name, iterated) : `for ... of makes its own variable. Write for (const ${node.initializer.getText()} of ${iterated.getText()}).`);
            if (saysCopies && !this.named(name) && this.assigned(name) && this.forOfNamed(node, name, indent)) return;
            if (this.named(name) && (this.ctx.helpers.naming.plan(name).how !== "copy" || this.ctx.helpers.naming.looksUp(name) || this.ctx.helpers.naming.givesPlace(name) || this.turnsStale(node, name))) {
                const parts = this.named(name)!.copied ? null : partsOf(iterated, e => this.classes.heldAt(e));
                if (parts) this.forOfListed(node, name, parts, indent);
                else this.forOfPlace(node, name, indent);
                return;
            }
            if (this.assigned(name)) throw this.refuse("PTS0002", name, `${name.text} can't be changed. Copy it to a new variable first.`);
            // (By the number it had as the loop began, which is worked out once: `this.rows[this.next()]!.items.forEach(...)`)
            if (this.keeps(iterated) && (callsIn(iterated) || this.ctx.helpers.naming.shifts(node.statement, iterated))) this.holdStill(iterated);
            let list = this.iterated(this.eachOf(this.expression(iterated)), iterated, node, indent);
            if (list.type.k !== "list") throw this.refuse("PTS0002", iterated, "for ... of only works on a list, Map, Set or Runner.findAll()");
            const of = list.type.of;
            // (`(on ? this.k : this.list()).forEach(...)` may go over the match's own there, which the loop can make longer: found once, under a name)
            if (saysCopies && callsIn(iterated) && !this.keeps(iterated) && !/^\w+$/.test(list.code) && goesNoFurther(node) && this.ctx.helpers.doing(node.statement, addsTo, []).length) {
                const over = `purrOver${++this.temps}`;
                this.out.line(indent, `${purrType(list.type)} ${over} = ${list.code};`, node);
                list = { ...list, code: over, strength: undefined };
            }
            if (hasObjects(list.type)) {
                this.unchangedFrom(name, this.listsOf(iterated), node.statement);
                this.unchangedTurns(node.statement, name, iterated, "the loop");
            }
            this.scoped(() => {
                const purr = this.declare(name.text, of, name, list.rounded || this.isWholeConstant(name, of), true), upTo = this.noFurther(node, list.code, indent), turn = upTo?.replace("UpTo", "Turn");
                if (turn) this.out.line(indent, `mut int ${turn} = 0;`, node);
                this.out.line(indent, `foreach (var ${purr} in ${list.code})`, node);
                this.out.line(indent, "{", null);
                if (turn) this.out.line(indent + 1, `if (${turn}++ >= ${upTo}) break;`, node);
                if (ts.isBlock(node.statement)) {
                    this.each(node.statement.statements, indent + 1);
                } else this.statement(node.statement, indent + 1);
                this.out.line(indent, "}", null);
            });
            return;
        }
        if (!cls) {
            this.expression(iterated); // (Where something else is wrong with it, that is said)
            throw this.refuse("PTS0002", iterated, "for ... of only works on a list, Map, Set or Runner.findAll()");
        }
        if (!ts.isVariableDeclarationList(node.initializer) || node.initializer.declarations.length !== 1
            || !ts.isIdentifier(node.initializer.declarations[0]!.name)) {
            throw this.refuse("PTS0002", node.initializer, "for ... of needs one variable, like const runner");
        }
        const name = node.initializer.declarations[0]!.name as ts.Identifier;
        this.needs.query(cls.name);
        const row = `purrRow${++this.temps}`;
        this.out.line(indent, `foreach (var ${row} in purrAll${cls.name})`, node);
        this.out.line(indent, "{", null);
        this.inQueryLoop++;
        const binding: QueryRow = { name: row, cls };
        try {
            this.scoped(() => {
                this.scopes[this.scopes.length - 1]!.set(name.text, {
                    purr: `${row}.entity`, type: { k: "entity", of: cls }, row: binding,
                });
                if (ts.isBlock(node.statement)) {
                    this.each(node.statement.statements, indent + 1);
                } else this.statement(node.statement, indent + 1);
            });
        } finally {
            this.inQueryLoop--;
        }
        this.out.line(indent, "}", null);
    }

    /** How many `list` has as the loop `node` begins, where its body may make a list longer and a `forEach` goes no further: null where nothing does. */
    private noFurther(node: ts.ForOfStatement, list: string, indent: number): string | null {
        const kept = this.placeName(node.expression);
        if (callsIn(node.expression) && !this.keeps(node.expression) && !(saysCopies && /^\w+$/.test(list))) return null; // (A list made for the loop: nothing else has it)
        if (!goesNoFurther(node) || !this.ctx.helpers.doing(node.statement, addsTo, kept ? [kept] : []).length) return null;
        const upTo = `purrUpTo${++this.temps}`;
        this.out.line(indent, `int ${upTo} = ${list}.count;`, node);
        return upTo;
    }

    /** Whether `e` is where a list is kept, and no list that is made there: `this.rows[0]!.items`, `this.byId.get(id)!`. */
    private keeps(e: ts.Expression): boolean {
        const at = skipOuter(e);
        return this.classes.isPlace(at) || this.classes.heldAt(at) === at;
    }

    /**
     * What a loop goes over. JavaScript's goes on over the one it began with where the place it's from is given another
     * (`this.items = this.items.filter(...)`), and Purr's over what the place has, so that loop has a copy of its own.
     */
    private iterated(value: Value, from: ts.Expression, node: ts.ForOfStatement, indent: number): Value {
        const of = copyOf(from);
        if (of) return this.iteratedCopy(value, of, node, indent);
        const hold = () => this.heldOver(value, node, indent);
        const kept = this.placeName(from);
        const given = (kept && this.ctx.helpers.changesIn(node.statement, kept, 0)[0]) ?? (kept || this.keeps(from) ? this.ctx.helpers.naming.movesIn(node.statement, from) : undefined);
        if (!given) return value;
        if (saysCopies) return hold();
        const also = kept ? this.ctx.helpers.changesIn(node.statement, kept, 1)[0] : this.ctx.helpers.naming.regroupsIn(node.statement, from);
        if (also) {
            const by = (n: ts.Node, least: number) => fileLine(ts.isAwaitExpression(n) ? kept && this.ctx.helpers.whileWaiting(kept, least) || n : n);
            throw this.refuse("PTS0002", also, `This loop is over ${from.getText()}, which ${by(given, 0)} gives another and ${by(also, 1)} changes in place, so which one the loop goes on over ` +
                `can't be told apart in the match. Loop over a copy, for (const x of [...${from.getText()}]), or do one of the two after the loop.`);
        }
        return hold();
    }

    /** ...of a copy of what `of` has, `[...this.hand]`, which is written as `this.hand` where the loop leaves that as it is. */
    private iteratedCopy(value: Value, of: ts.Expression, node: ts.ForOfStatement, indent: number): Value {
        // (A copy only where it's kept: a local may be another name for any list)
        const place = skipOuter(of), { helpers } = this.ctx, by = ts.isPropertyAccessExpression(place) ? this.placeName(place) : undefined;
        return (by ? helpers.changesIn(node.statement, by, 0).length || helpers.changesIn(node.statement, by, 1).length || helpers.naming.movesIn(node.statement, place) || helpers.naming.shifts(node.statement, place) : !helpers.steady(node.statement)) ? this.heldOver(value, node, indent) : value;
    }

    private heldOver(value: Value, node: ts.Node, indent: number): Value {
        const over = `purrOver${++this.temps}`;
        this.out.line(indent, `${purrType(value.type)} ${over} = ${value.code};`, node);
        return { ...value, code: over, strength: undefined };
    }

    /** A loop that changes its elements, as it's written with PURR_SAY_COPIES: by number, each a name for the list's own. */
    private forOfNamed(node: ts.ForOfStatement, name: ts.Identifier, indent: number): boolean {
        const list = this.iterated(this.expression(node.expression), node.expression, node, indent);
        if (list.type.k !== "list") return false;
        const of = list.type.of, n = ++this.temps;
        let from = list.code;
        // (JavaScript's loop finds its list once)
        if (!this.classes.isPlace(node.expression) || /[[(]/.test(from)) this.out.line(indent, `mut ${purrType(list.type)} ${from = `purrFrom${n}`} = ${list.code};`, node);
        const upTo = this.noFurther(node, from, indent);
        this.scoped(() => {
            const purr = this.declare(name.text, of, name, list.rounded);
            this.out.line(indent, `for (mut int purrAt${n} = 0; purrAt${n} < ${upTo ? `Math.Min(${from}.count, ${upTo})` : `${from}.count`}; purrAt${n}++)`, node);
            this.out.line(indent, "{", null);
            this.out.line(indent + 1, `mut ${purrType(of)} ${purr} = ${from}[purrAt${n}];`, name);
            if (ts.isBlock(node.statement)) {
                this.each(node.statement.statements, indent + 1);
            } else this.statement(node.statement, indent + 1);
            this.out.line(indent, "}", null);
        });
        return true;
    }

    /** Whether a turn of the loop `node` over what is picked of a list changes what a later one reads: `for (const p of [...this.ps]) { sum += p.x; this.ps[1]!.x = 50; }`. */
    private turnsStale(node: ts.ForOfStatement, name: ts.Identifier): boolean {
        const named = this.named(name)!, parts = named.copied ? [named] : partsOf(named.of, e => this.classes.heldAt(e)), symbol = this.checker.getSymbolAtLocation(name)!;
        return !!parts?.some(({ of, each }) => this.ctx.helpers.staleTurn(node.statement, symbol, of, each));
    }

    /**
     * `for (const brain of this.brains) brain.tick();`: the list's own objects, each changed where it is in the list, or read
     * there once something else changed it. Of `this.brains.filter(...)` too, which goes over the places of the ones it picks.
     */
    private forOfPlace(node: ts.ForOfStatement, name: ts.Identifier, indent: number): void {
        const struct = this.classes.structAt(name), plan = this.ctx.helpers.naming.plan(name), said = struct?.said ?? "list", each = `${struct?.name ?? said}s`;
        if (plan.how === "renamed") throw this.refuse("PTS0002", plan.by, `${name.text} can't be given another ${said}. Copy it to a new variable first.`);
        const { of: over, copied } = this.named(name)!, made = name.parent as ts.VariableDeclaration, naming = this.ctx.helpers.naming;
        const picked = copied ? pickOf(node.expression) : null, picks = !!picked && (!copyOf(node.expression) || !naming.oneByOne(made));
        if (!this.keeps(over)) {
            const from = this.listsOf(node.expression)[0]?.getText(), listed = skipOuter(node.expression), copy = ts.isArrayLiteralExpression(listed) && listed.elements.find(e => !this.classes.heldAt(ts.isSpreadElement(e) ? e.expression : e));
            if (copy) throw this.refuse("PTS0002", copy, `${copy.getText()} gives the match a copy, so changing ${name.text} would be lost. Write where it's kept in its place, like this.items[0]!.`);
            if (!from) throw this.refuse("PTS0002", node.expression, `${node.expression.getText()} gives the match a copy, so changing ${name.text} would be lost. Keep it in a variable first, and loop over that: const all = ${node.expression.getText()};`);
            throw this.refuse("PTS0002", name, `${name.text} is one of ${from}'s own in TypeScript, and a copy in ${node.expression.getText()}, so changing it here wouldn't change ${from}. ` +
                `Loop over ${from} itself, and ask inside: for (const ${name.text} of ${from}) if (...) { ... }`);
        }
        if (plan.how !== "copy") this.ownRoot(name, over, undefined);
        // (By the number it had as the loop began: `for (const slot of this.rows[this.at]!.slots) this.at = 1;`)
        if (naming.shifts(node.statement, over)) this.holdStill(over);
        const list = this.target(over);
        if (list.type.k !== "list" || list.kind !== "plain") {
            throw this.refuse("PTS0002", node.expression, `${over.getText()} is another entity's, so its ${each} are changed in a method of its own. ` +
                "Move this loop there and call it.");
        }
        const text = skipOuter(over).getText(), kept = this.placeName(over);
        const regrouped = picks && (naming.movesIn(node.expression, over) ?? naming.regrouped(node, { of: over, each: true }));
        if (regrouped) throw this.refuse("PTS0002", regrouped, `This may move what ${text} has while the loop goes over it. Do it after the loop.`);
        // (JavaScript's loop goes on over the one it began with)
        const lines = naming.linesOut(made), leaves = lines.length > 0 && lines.every(l => ts.isExpressionStatement(l) && ts.isBinaryExpression(skipOuter(l.expression))); // this.ps = this.ps.filter(q => q !== p);
        const asCopy = copied || leaves && naming.oneByOne(made), moved = naming.movesIn(node.statement, over, asCopy ? lines : []);
        if (moved) {
            throw this.refuse("PTS0002", moved, `This loop changes the ${each} of ${text}, so it can't give ${text} another list. ` +
                `Loop over their places: for (let i = ${text}.length - 1; i >= 0; i--) { ${text}[i]!... }`);
        }
        if (plan.how === "moved") throw this.movedOn(name.text, said, over, plan.by, plan.use);
        const wait = awaitIn(node.statement), others = wait && kept && (this.ctx.helpers.whileWaiting(kept, 0) ?? this.ctx.helpers.whileWaiting(kept, 1, (n, deep) => deep === 1 && !isPush(n)));
        if (others) {
            throw this.refuse("PTS0002", wait, `This loop goes over the ${each} of ${text} themselves, and ${fileLine(others)} may change which are in it while this line waits. ` +
                `Loop over their places, for (let i = 0; i < ${text}.length; i++) { ${text}[i]!... }, and look at ${text}[i] again after the wait.`);
        }
        const places = picks ? this.placesPicked(picked, list, over) : null, at = `purrAt${++this.temps}`;
        this.scoped(() => {
            this.checkName(name.text, name);
            const code = `${list.code}[${at}]`, type = (list.type as PType & { k: "list" }).of, whole = this.staysWhole(name, type, over);
            this.indexes.set(made, { at, there: "true" });
            if (asCopy) for (const line of lines) {
                if (places) this.support.add("purrShut");
                this.stepsBack.set(line, places ? `purrShut(${places}, ${at});` : `${at}--;`);
            }
            if (places) {
                const turn = `purrTurn${this.temps}`;
                this.out.line(indent, `for (mut int ${turn} = 0; ${turn} < ${places}.count; ${turn}++)`, node);
                this.out.line(indent, "{", null);
                this.out.line(indent + 1, `int ${at} = ${places}[${turn}];`, null);
            } else {
                const upTo = this.noFurther(node, list.code, indent);
                this.out.line(indent, `for (mut int ${at} = 0; ${at} < ${upTo ? `Math.Min(${list.code}.count, ${upTo})` : `${list.code}.count`}; ${at}++)`, node);
            }
            if (plan.how !== "copy") {
                this.takenBy(name, plan);
                this.scopes[this.scopes.length - 1]!.set(name.text, { purr: code, type, element: over, target: { ...list, code, type, element: "is" }, ...(whole ? { rounded: true } : {}) });
                if (places) {
                    this.each(ts.isBlock(node.statement) ? node.statement.statements : [node.statement], indent + 1);
                    this.out.line(indent, "}", null);
                } else this.branch(node.statement, indent);
                return;
            }
            if (!places) this.out.line(indent, "{", null);
            const copy = this.declare(name.text, type, name, whole, true);
            if (!naming.onlySought(made)) this.out.line(indent + 1, `${purrType(type)} ${copy} = ${code};`, node);
            this.each(ts.isBlock(node.statement) ? node.statement.statements : [node.statement], indent + 1);
            this.out.line(indent, "}", null);
        });
    }

    /**
     * `for (const p of [this.a, ...this.ps]) p.hp = 3;`, over the objects of a list written there, where its lines change them or what a
     * later turn reads. The loop has its lines once for each thing in the list, and there the variable is a name for where that is kept.
     */
    private forOfListed(node: ts.ForOfStatement, name: ts.Identifier, parts: readonly Part[], indent: number): void {
        const { helpers } = this.ctx, { naming } = helpers, plan = naming.plan(name), said = this.classes.structAt(name)?.said ?? "list", body = ts.isBlock(node.statement) ? node.statement.statements : [node.statement];
        if (plan.how === "renamed") throw this.refuse("PTS0002", plan.by, `${name.text} can't be given another ${said}. Copy it to a new variable first.`);
        for (const { of, each } of parts) {
            const text = of.getText(), moved = each && naming.movesIn(node.statement, of) || naming.regrouped(node, { of, each });
            if (moved) throw this.refuse("PTS0002", moved, `This may ${each ? `move what ${text} has` : `give ${text} another ${said}`} while the loop goes over it. Do it after the loop.`);
            if (plan.how !== "copy") this.ownRoot(name, of, undefined);
        }
        if (plan.how === "moved") throw this.movedOn(name.text, said, node.expression, plan.by, plan.use);
        const { elements } = skipOuter(node.expression) as ts.ArrayLiteralExpression, by = elements.slice(1).find(e => this.acts(e));
        if (by) throw this.refuse("PTS0002", by, `${by.getText()} may change what is before it in this list. Do it on a line before: const last = ${by.getText()};`);
        const n = ++this.temps, at = `purrAt${n}`, turns: { readonly place: Local; readonly until: string; readonly from: string }[] = [];
        let count = 0, before = "";
        const upTo = (): string => before ? count ? `${before} + ${count}` : before : String(count);
        for (const { of, each } of parts) {
            const from = upTo();
            if (!each) {
                const { code, target: { guard, ...target }, element } = this.keepPlace(of), { type } = target, whole = this.staysWhole(name, type, of);
                count++;
                turns.push({ from, until: upTo(), place: { purr: code, type, target: target as Target, ...(element ? { element } : {}), ...(whole ? { rounded: true } : {}) } });
                continue;
            }
            this.holdStill(of);
            const list = this.target(of);
            if (list.type.k !== "list" || list.kind !== "plain") throw this.refuse("PTS0002", of, `${of.getText()} is another entity's. Loop over it in a method of its own, and call that.`);
            const { of: type } = list.type, code = `${list.code}[${from === "0" ? at : `purrPlace${n}`}]`, whole = this.staysWhole(name, type, of), until = `purrUntil${++this.temps}`;
            this.ahead(`int ${until} = ${from === "0" ? "" : `${from} + `}${list.code}.count;`);
            before = until;
            count = 0;
            turns.push({ from, until, place: { purr: code, type, element: of, target: { ...list, code, type, element: "is" }, ...(whole ? { rounded: true } : {}) } });
        }
        this.out.line(indent, `for (mut int ${at} = 0; ${at} < ${upTo()}; ${at}++)`, node);
        this.out.line(indent, "{", null);
        turns.forEach(({ place, from, until }, i) => {
            if (turns.length > 1) this.out.line(indent + 1, `${i ? "else" : ""}${i && i < turns.length - 1 ? " " : ""}${i < turns.length - 1 ? `if (${at} < ${until})` : ""}`, node);
            this.out.line(indent + 1, "{", null);
            if (i) this.afresh(node.statement);
            this.scoped(() => {
                this.checkName(name.text, name);
                if (place.purr.includes(`[purrPlace${n}]`)) this.out.line(indent + 2, `int purrPlace${n} = ${at} - ${/ /.test(from) ? `(${from})` : from};`, null);
                if (plan.how !== "copy") this.scopes[this.scopes.length - 1]!.set(name.text, place);
                else this.out.line(indent + 2, `${purrType(place.type)} ${this.declare(name.text, place.type, name, !!place.rounded, true)} = ${place.purr};`, node);
                this.each(body, indent + 2);
            });
            this.out.line(indent + 1, "}", null);
        });
        this.out.line(indent, "}", null);
    }

    /** Forgets what was worked out of `node`'s lines, which are lowered again. */
    private afresh(node: ts.Node): void {
        for (const known of [this.done, this.made, this.places, this.takings, this.stepsBack, this.indexes]) {
            for (const n of known.keys()) if (n.pos >= node.pos && n.end <= node.end && n.getSourceFile() === node.getSourceFile()) (known as Map<ts.Node, unknown>).delete(n);
        }
    }

    /** The variable with the places in `list`, which is what `over` has, of those that `picked` picks: written on the lines before the loop over them. */
    private placesPicked({ steps }: Picks, list: Value, over: ts.Expression): string {
        const places = `purrPicks${++this.temps}`, type = (list.type as PType & { k: "list" }).of, whole = this.whole.list(over);
        this.support.add("purrPlaces");
        this.ahead(`mut List<int> ${places} = purrPlaces(${list.code}.count);`);
        for (const step of steps) {
            const name = (step.expression as ts.PropertyAccessExpression).name.text;
            this.effects?.wrote(step);
            if (name === "filter") {
                this.ahead(`${places} = ${places}.Where${this.listBlock(this.args(step, 1)[0]!, name, [{ type, given: true, rounded: whole, list: list.code }], e => this.condition(e).code)};`);
            } else if (name === "slice") {
                const [start, end] = this.args(step, [0, 2]).map(e => this.index(e));
                if (!start) continue;
                this.support.add("purrSlice");
                this.ahead(`${places} = purrSlice<int>(${start}, ${end ?? "2147483647"}, ${places});`);
            } else this.ahead(this.sortLine(places, type, step, list.code));
        }
        return places;
    }

    /** Recognizes `map`, `map.entries()`, `map.keys()`, `map.values()`, `set`, `set.keys()`, `set.values()`. */
    private iteratedContainer(node: ts.Expression):
        | { kind: "map"; mode: "entries" | "keys" | "values"; target: ts.Expression }
        | { kind: "set"; target: ts.Expression }
        | null {
        const clean = skipOuter(node);
        if (ts.isCallExpression(clean) && clean.arguments.length === 0 && ts.isPropertyAccessExpression(clean.expression)) {
            const method = clean.expression.name.text;
            const recv = clean.expression.expression;
            if ((method === "entries" || method === "keys" || method === "values") && this.isMap(recv)) {
                return { kind: "map", mode: method, target: recv };
            }
            if ((method === "keys" || method === "values") && this.isSet(recv)) {
                return { kind: "set", target: recv };
            }
        }
        if (this.isMap(clean)) return { kind: "map", mode: "entries", target: clean };
        if (this.isSet(clean)) return { kind: "set", target: clean };
        return null;
    }

    /** Lowers `for ... of` over a Map or Set in insertion order. */
    private forOfContainer(
        node: ts.ForOfStatement,
        container: { kind: "map"; mode: "entries" | "keys" | "values"; target: ts.Expression; copied?: boolean } | { kind: "set"; target: ts.Expression },
        indent: number,
    ): void {
        const copied = container.kind === "map" && !!container.copied;
        const value = (copied ? this.iteratedCopy : this.iterated).call(this, this.expression(container.target), container.target, node, indent);
        if (container.kind === "set") {
            if (value.type.k !== "set") throw this.refuse("PTS0002", container.target, `${spoken(value.type)} isn't a Set`);
            if (!ts.isVariableDeclarationList(node.initializer) || node.initializer.declarations.length !== 1
                || !ts.isIdentifier(node.initializer.declarations[0]!.name)) {
                throw this.refuse("PTS0002", node.initializer, "for ... of over a Set needs one variable, like const id");
            }
            const name = node.initializer.declarations[0]!.name as ts.Identifier;
            if (this.assigned(name)) throw this.refuse("PTS0002", name, `${name.text} can't be changed. Copy it to a new variable first.`);
            const keyType = value.type.of;
            const needsCast = (keyType.k === "entity" && !!keyType.of) || keyType.k === "defined";
            this.scoped(() => {
                const raw = needsCast ? `purrKey${++this.temps}` : this.declare(name.text, keyType, name, false, true);
                if (needsCast) {
                    this.checkName(name.text, name);
                    this.scopes[this.scopes.length - 1]!.set(name.text, { purr: keyCode(raw, keyType), type: keyType, given: true });
                }
                this.out.line(indent, `foreach (var ${raw} in ${value.code})`, node);
                this.out.line(indent, "{", null);
                if (ts.isBlock(node.statement)) {
                    this.each(node.statement.statements, indent + 1);
                } else this.statement(node.statement, indent + 1);
                this.out.line(indent, "}", null);
            });
            return;
        }
        if (value.type.k !== "map") throw this.refuse("PTS0002", container.target, `${spoken(value.type)} isn't a Map`);
        const { key: keyType, value: valType } = value.type;
        if (!ts.isVariableDeclarationList(node.initializer) || node.initializer.declarations.length !== 1) {
            throw this.refuse("PTS0002", node.initializer, "for ... of over a Map needs a key and a value: const [key, value]");
        }
        const declName = node.initializer.declarations[0]!.name;
        const entry = `purrEntry${++this.temps}`;
        if (container.mode === "entries") {
            if (!ts.isArrayBindingPattern(declName) || declName.elements.length < 1 || declName.elements.length > 2) {
                throw this.refuse("PTS0002", declName, "for ... of over a Map needs a key and a value: for (const [k, v] of map)");
            }
            const kEl = declName.elements[0];
            const vEl = declName.elements[1];
            const kId = kEl && ts.isBindingElement(kEl) && ts.isIdentifier(kEl.name) ? kEl.name : null;
            const vId = vEl && ts.isBindingElement(vEl) && ts.isIdentifier(vEl.name) ? vEl.name : null;
            if ((kEl && !ts.isOmittedExpression(kEl) && !kId) || (vEl && !ts.isOmittedExpression(vEl) && !vId)) {
                throw this.refuse("PTS0002", declName, "for ... of over a Map needs plain names: for (const [k, v] of map)");
            }
            if (kId && this.assigned(kId)) throw this.refuse("PTS0002", kId, `${kId.text} can't be changed. Copy it to a new variable first.`);
            const own = vId && this.mapValueOf(vId, container.target, value, `${entry}.key`, valType, copied ? node : null, kId);
            const shares = vId && this.changesValue(vId, valType);
            if (vId && !own && !shares && this.assigned(vId)) throw this.refuse("PTS0002", vId, `${vId.text} can't be changed. Copy it to a new variable first.`);
            if (vId && !own && valType.k === "struct") this.unchangedFrom(vId, this.listsOf(container.target), node.statement);
            this.out.line(indent, `foreach (var ${entry} in ${value.code})`, node);
            this.out.line(indent, "{", null);
            this.scoped(() => {
                if (kId) {
                    this.checkName(kId.text, kId);
                    this.scopes[this.scopes.length - 1]!.set(kId.text, { purr: keyCode(`${entry}.key`, keyType), type: keyType, given: true });
                }
                if (vId && shares) this.nameValue(vId, `${entry}.value`, valType, indent + 1);
                else if (vId) {
                    this.checkName(vId.text, vId);
                    this.scopes[this.scopes.length - 1]!.set(vId.text, own || { purr: `${entry}.value`, type: valType, given: true });
                }
                if (ts.isBlock(node.statement)) {
                    this.each(node.statement.statements, indent + 1);
                } else this.statement(node.statement, indent + 1);
            });
            this.out.line(indent, "}", null);
            return;
        }
        if (!ts.isIdentifier(declName)) {
            throw this.refuse("PTS0002", declName, `for ... of over ${container.mode}() needs one variable`);
        }
        const own = container.mode === "values" ? this.mapValueOf(declName, container.target, value, `${entry}.key`, valType, copied ? node : null) : null;
        const shares = container.mode === "values" && this.changesValue(declName, valType);
        if (!own && !shares && this.assigned(declName)) throw this.refuse("PTS0002", declName, `${declName.text} can't be changed. Copy it to a new variable first.`);
        if (!own && container.mode === "values" && valType.k === "struct") this.unchangedFrom(declName, this.listsOf(container.target), node.statement);
        this.out.line(indent, `foreach (var ${entry} in ${value.code})`, node);
        this.out.line(indent, "{", null);
        this.scoped(() => {
            const itemType = container.mode === "keys" ? keyType : valType;
            const itemCode = container.mode === "keys" ? keyCode(`${entry}.key`, keyType) : `${entry}.value`;
            if (shares) this.nameValue(declName, itemCode, itemType, indent + 1);
            else {
                this.checkName(declName.text, declName);
                this.scopes[this.scopes.length - 1]!.set(declName.text, own ?? { purr: itemCode, type: itemType, given: true });
            }
            if (ts.isBlock(node.statement)) {
                this.each(node.statement.statements, indent + 1);
            } else this.statement(node.statement, indent + 1);
        });
        this.out.line(indent, "}", null);
    }

    /** Whether a loop over a Map changes the object that `name` is a name for, which PURR_SAY_COPIES writes as one. */
    private changesValue(name: ts.Identifier, type: PType): boolean {
        return saysCopies && KEPT.has(type.k) && this.assigned(name) && !this.replaced(name);
    }

    private nameValue(name: ts.Identifier, value: string, type: PType, indent: number): void {
        this.out.line(indent, `mut ${purrType(type)} ${this.declare(name.text, type, name)} = ${value};`, name);
    }

    /**
     * A loop's value that is the Map's own, where the loop changes it, or something else does before it's last read. Null where the loop has a copy.
     * `over`: the loop, where it goes over a copy of the pairs, `[...this.byId]`, each of which is then still to be there by the time of its turn. `by`: the key's name.
     */
    private mapValueOf(name: ts.Identifier, map: ts.Expression, value: Value, key: string, type: PType, over: ts.ForOfStatement | null = null, by: ts.Identifier | null = null): Local | null {
        if (!this.named(name)) return null;
        const said = type.k === "struct" ? type.of.said : type.k === "list" ? "list" : "collection";
        const { naming } = this.ctx.helpers, plan = naming.plan(name);
        if (plan.how === "copy" && !(over && this.turnsStale(over, name))) return null;
        if (plan.how === "renamed") throw this.refuse("PTS0002", plan.by, `${name.text} can't be given another ${said}. Copy it to a new variable first.`);
        if (plan.how === "moved") throw this.movedOn(name.text, said, map, plan.by, plan.use);
        this.ownRoot(name, map, undefined);
        const target = this.target(map);
        if (target.kind !== "plain") {
            throw this.refuse("PTS0002", map, `${map.getText()} is another entity's, so its ${type.k === "struct" ? type.of.name : said}s are changed in a method of its own. Move this loop there and call it.`);
        }
        const own = (n: ts.Node) => ts.isCallExpression(n) && ts.isPropertyAccessExpression(n.expression) && n.expression.name.text === "delete" && !!by && ts.isIdentifier(skipOuter(n.arguments[0]!))
            && written(n.expression.expression) === written(map) && this.checker.getSymbolAtLocation(skipOuter(n.arguments[0]!)) === this.checker.getSymbolAtLocation(by); // this.byId.delete(id);
        const moved = over && (naming.movesIn(over.statement, map) ?? naming.regroupsIn(over.statement, map, own));
        if (moved) throw this.refuse("PTS0002", moved, `This may move what ${map.getText()} has while the loop goes over it. Do it after the loop.`);
        const code = `${target.code}[${key}]`;
        return { purr: over ? code : `${value.code}[${key}]`, type, element: map, target: { ...target, code, type, element: "is" } };
    }

    private findAllOf(node: ts.Expression): SimClass | undefined {
        if (!ts.isCallExpression(node) || node.arguments.length || !ts.isPropertyAccessExpression(node.expression)
            || node.expression.name.text !== "findAll") return undefined;
        return this.classAt(node.expression.expression);
    }

    private findAllEntityOf(node: ts.Expression): SimEntity | undefined {
        if (!ts.isCallExpression(node) || node.arguments.length || !ts.isPropertyAccessExpression(node.expression)
            || node.expression.name.text !== "findAll") return undefined;
        return this.entityAt(node.expression.expression);
    }

    // ---------------------------------------------------------------------------------------------------- views

    /**
     * `View(() => ...)`: an event the match sends at this line, carrying what the lambda reads of the match, which the
     * page's copy of the lambda hears.
     */
    private view(node: ts.CallExpression, statement: ts.Node, indent: number): void {
        const index = this.shownIndex.get(node);
        if (this.isInput || index === undefined) {
            throw this.refuse("PTS0002", node, "View(() => ...) only works in a method of a simulated class");
        }
        const args = this.args(node, [1, 2]);
        let options: ts.Expression | undefined;
        let arrow: ts.Expression | undefined;
        if (args.length === 1) {
            arrow = args[0];
        } else {
            if (ts.isArrowFunction(args[0]!)) {
                throw this.refuse("PTS0002", node, "Put View's options first: View({ verified: true }, () => ...)");
            }
            options = args[0];
            arrow = args[1];
        }
        if (!arrow || !ts.isArrowFunction(arrow) || arrow.parameters.length) {
            throw this.refuse("PTS0002", arrow ?? node, "View needs an arrow function with no parameters: View(() => sound.play())");
        }
        this.effects?.excuse(arrow); // The page's
        let verified = false;
        if (options) {
            const property = ts.isObjectLiteralExpression(options) && options.properties.length === 1
                ? options.properties[0]! : null;
            const value = property && ts.isPropertyAssignment(property) && ts.isIdentifier(property.name)
                && property.name.text === "verified" ? property.initializer : null;
            if (!value || (value.kind !== ts.SyntaxKind.TrueKeyword && value.kind !== ts.SyntaxKind.FalseKeyword)) {
                throw this.refuse("PTS0002", options, "View's options must be { verified: true } or { verified: false }");
            }
            verified = value.kind === ts.SyntaxKind.TrueKeyword;
        }
        const cls = this.method.owner;
        const methodNode = this.method.node;
        const fields = new Map<string, { name: string; type: PType; none: None | null }>();
        const reads: { start: number; end: number; text: string }[] = [];
        const values: string[] = [];
        const outside = (declaration: ts.Node | undefined) => !!declaration
            && declaration.pos >= methodNode.pos && declaration.end <= methodNode.end
            && !(declaration.pos >= arrow.pos && declaration.end <= arrow.end);
        const outerLocal = (id: ts.Identifier) => {
            // { left }: the name is the property's, and its value the variable's
            const symbol = ts.isShorthandPropertyAssignment(id.parent) && id.parent.name === id
                ? this.checker.getShorthandAssignmentValueSymbol(id.parent) : this.checker.getSymbolAtLocation(id);
            return outside(symbol?.valueDeclaration ?? symbol?.declarations?.[0]) ? this.find(id.text) : undefined;
        };
        const capture = (expression: ts.Expression, prefix = "") => {
            const value = this.asItIs(expression);
            const plain = value.whole !== undefined && value.type.k === "int" ? FLOAT : value.type;
            const type = (value.optional || value.missing && plain.k !== "entity") && orNone(plain, noneOf(value)) || plain;
            if (!CARRIED.includes(plain.k)) {
                const like = type.k === "wheel" ? `${expression.getText()}.rpm` : type.k === "link" ? `${expression.getText()}.occupied` : isNav(type) ? `${expression.getText()}.velocity`
                    : type.k === "rayHit" ? `${expression.getText()}.point` : type.k === "linkData" ? `${expression.getText()}.endPos` : "hit.damage";
                throw this.refuse("PTS0001", expression, `A View can't use ${expression.getText()} (${spoken(type)}). Read the value you need from it, like ${like}.`);
            }
            const none = type.k === "maybe" ? value.type.k === "maybe" ? value.type.none : noneOf(value) : this.declaredNone(expression);
            const { reached } = value;
            const carried = (key: string, type: PType, none: None | null, given: () => string) => {
                let field = fields.get(key);
                if (!field) {
                    fields.set(key, field = { name: `a${fields.size}`, type, none });
                    values.push(`${field.name} = ${given()}`);
                }
                return `__purrV.${field.name}`;
            };
            const its = carried(`${value.code}:${none}`, type, reached ? "null" : none, () => this.coerce(value, type, expression));
            const read = reached ? `(${carried(reached, BOOL, null, () => reached)} ? ${its} : undefined)` : its;
            reads.push({ start: expression.getStart(), end: expression.end, text: prefix + read });
        };
        const isMatchField = (name: string) => !this.method.isStatic
            && (!!this.tree.field(name, cls) || ["position", "rotation", "owner", "parent", "localPosition", "localRotation", "localScale"].includes(name));
        const isStruct = (e: ts.Expression) => !!this.classes.structAt(e);
        // Whether `e` is the match's or the method's own, read through a struct's fields: this.at, here, hit.from, this.piece.at
        const copied = (e: ts.Expression): boolean => {
            e = skipOuter(e);
            if (ts.isIdentifier(e)) {
                const local = outerLocal(e);
                return !!local && local.type.k !== "event";
            }
            if (!ts.isPropertyAccessExpression(e)) return false;
            const root = skipOuter(e.expression);
            if (root.kind === ts.SyntaxKind.ThisKeyword) {
                return isMatchField(e.name.text) || (this.method.isStatic && !!this.tree.staticField(e.name.text, cls));
            }
            if (ts.isIdentifier(root)) {
                const local = outerLocal(root);
                if (local?.type.k === "event" || (!local && this.staticAt(root, e.name.text))) return true;
            }
            return isStruct(root) && copied(root);
        };
        // Whether `e` is a component of the match's a method asked for or holds, or what is read through one: a member of it
        // is copied, as body.velocity.y, frontLeft.rpm, car.rearLeft.sprungMass, hit.point and wheels[0].rpm are
        const ofComponent = (e: ts.Expression): boolean => {
            e = skipOuter(e);
            if (ts.isPropertyAccessExpression(e)) return ofComponent(e.expression);
            const listed = ts.isElementAccessExpression(e) ? skipOuter(e.expression) : e;
            if (!ts.isIdentifier(listed)) return false;
            let type = outerLocal(listed)?.type;
            if (listed !== e) type = type?.k === "list" ? type.of : undefined;
            return !!type && ["physicsComp", "wheel", "agent", "obstacle", "link", "linkData", "animator", "rayHit", "defined"].includes(type.k);
        };
        const visit = (n: ts.Node): void => {
            // this.hp of a getter: what it gives here, as a field's is
            if (ts.isCallExpression(n) && isRead(n) && (n.expression as ts.PropertyAccessExpression).expression.kind === ts.SyntaxKind.ThisKeyword) {
                const getter = this.ctx.helpers.named((n.expression as ts.PropertyAccessExpression).name);
                if (getter && !this.ctx.helpers.matchOf(getter) && !this.ctx.helpers.pageOf(getter)) {
                    capture(n);
                    return;
                }
            }
            // A write: of the match's, or of what's copied
            const target = ts.isBinaryExpression(n) && isAssignment(n.operatorToken.kind) ? n.left
                : (ts.isPrefixUnaryExpression(n) || ts.isPostfixUnaryExpression(n))
                    && (n.operator === ts.SyntaxKind.PlusPlusToken || n.operator === ts.SyntaxKind.MinusMinusToken)
                    ? n.operand : null;
            if (target) {
                const t = skipOuter(target);
                if ((ts.isPropertyAccessExpression(t) && t.expression.kind === ts.SyntaxKind.ThisKeyword
                     && isMatchField(t.name.text)) || (ts.isIdentifier(t) && outerLocal(t))
                    || (ts.isPropertyAccessExpression(t) && ((isStruct(t.expression) && copied(t.expression)) || ofComponent(t.expression)))) {
                    throw this.refuse("PTS0009", n, `Change ${t.getText()} before View(), or store the result in a @local field.`);
                }
            }
            if (ts.isPropertyAccessExpression(n)) {
                const root = n.expression;
                const name = n.name.text;
                const helper = this.ctx.helpers.named(n.name), changing = helper?.kind === "helper" && this.ctx.helpers.matchOf(helper);
                if (changing) {
                    throw this.refuse("PTS0007", n, `View(() => ...) can't ${does(helper)}: it ${this.ctx.helpers.changes(changing)}, which only the match can. ${doIt(helper)} before View().`);
                }
                if (ofComponent(root)) {
                    if (!ts.isCallExpression(n.parent) || n.parent.expression !== n) {
                        capture(n);
                        return;
                    }
                    // wheel.groundHit(), and in body.velocity.length() the vector it's called on
                    const on = skipOuter(root);
                    if (!ts.isPropertyAccessExpression(on)) {
                        throw this.refuse("PTS0007", n, `${name} only runs in simulated code. Call it before View() and use its result.`);
                    }
                    visit(root);
                    return;
                }
                // this.brain.label(): the page has the method, and the object it's called on is copied
                const plain = this.classes.plainMethod(n.name);
                if (plain && !plain.isStatic) {
                    if (this.classes.plainCallChanges(n.name) && copied(root)) {
                        throw this.refuse("PTS0007", n, `View(() => ...) can't call ${name}: it changes ${root.getText()}, which only the match can. Call it before View().`);
                    }
                    visit(root);
                    return;
                }
                // this.at.y, here.x: the field that is read is copied, not the struct it is in
                if (isStruct(root) && copied(root)) {
                    capture(n);
                    return;
                }
                if (root.kind === ts.SyntaxKind.ThisKeyword) {
                    if (isMatchField(name) || (this.method.isStatic && this.tree.staticField(name, cls))) {
                        capture(n);
                        return;
                    }
                    const called = this.tree.method(name, cls) ?? this.tree.method(name, cls, true);
                    if ((called && !["view", "local", "viewCall", "command", "helper"].includes(called.kind)) || name === "send"
                        || name === "setParent" || name === "destroy" || name === "giveOwnership" || name === "removeOwnership" || name === "snap") {
                        throw this.refuse("PTS0007", n, `${name} only runs in simulated code. Call it before View() and use its result.`);
                    }
                    return; // The page's: a @local field, a @view
                }
                if (ts.isIdentifier(root)) {
                    const local = outerLocal(root);
                    const own = ownName(this.checker, this.checker.getSymbolAtLocation(root));
                    if ((local && local.type.k === "event") || own === "Match"
                        || (!local && this.staticAt(root, name))) {
                        capture(n);
                        return;
                    }
                }
                visit(root);
                return;
            }
            if (ts.isShorthandPropertyAssignment(n) && outerLocal(n.name)) {
                capture(n.name, `${n.name.text}: `);
                return;
            }
            if (ts.isIdentifier(n)) {
                const local = outerLocal(n);
                if (local) {
                    if (local.type.k === "event") {
                        throw this.refuse("PTS0001", n, `A View can't use the whole event. Read its fields, like ${n.text}.damage.`);
                    }
                    capture(n);
                }
                return;
            }
            n.forEachChild(visit);
        };
        visit(arrow.body);
        const event = `PurrShown_${cls.name}_${index}`;
        const self = this.method.isStatic ? "default" : this.self();
        this.out.line(indent, `Send(${event} { ${[`self = ${self}`, `line = ${index}`, ...values].join(", ")} });`, statement);
        this.shown.push({ event, method: `__purrShown${index}`, owner: cls, in: this.method, arrow, verified,
                          fields: [...fields.values()], reads });
    }

    // ---------------------------------------------------------------------------------------- expression statements

    private expressionStatement(e: ts.Expression, node: ts.Node, indent: number): void {
        while (ts.isParenthesizedExpression(e)) e = e.expression;
        if (ts.isCallExpression(e) && this.guardedLine(e, node, indent)) return;
        if (ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.EqualsToken
            && ts.isPropertyAccessExpression(e.left) && e.left.name.text === "length" && this.isList(e.left.expression)) {
            if (!ts.isNumericLiteral(e.right) || Number(e.right.text) !== 0) {
                throw this.refuse("PTS0002", e.right, "A list's length can only be set to 0. Use push, pop or splice.");
            }
            this.listChange(null, e.left.expression, "clear", node, indent);
            return;
        }
        if (ts.isBinaryExpression(e) && isAssignment(e.operatorToken.kind)) {
            // items[items.length] = x; puts one more in it, which a place past a list's end never is in Purr
            const at = skipOuter(e.left), end = ts.isElementAccessExpression(at) ? skipOuter(at.argumentExpression) : undefined;
            if (e.operatorToken.kind === ts.SyntaxKind.EqualsToken && ts.isElementAccessExpression(at) && this.isList(at.expression) && end
                && ts.isPropertyAccessExpression(end) && end.name.text === "length" && skipOuter(end.expression).getText() === skipOuter(at.expression).getText()) {
                this.listChange(null, at.expression, "push", node, indent, undefined, [e.right]);
                return;
            }
            this.assignment(e.left, e.operatorToken.getText(), e.right, node, indent);
            return;
        }
        if ((ts.isPostfixUnaryExpression(e) || ts.isPrefixUnaryExpression(e))
            && (e.operator === ts.SyntaxKind.PlusPlusToken || e.operator === ts.SyntaxKind.MinusMinusToken)) {
            const one = ts.factory.createNumericLiteral(1);
            this.assignment(e.operand, e.operator === ts.SyntaxKind.PlusPlusToken ? "+=" : "-=", one, node, indent);
            return;
        }
        if (ts.isAwaitExpression(e)) {
            if (this.worker) throw this.workerAwait(e);
            this.awaitStatement(e, node, indent);
            return;
        }
        if (ts.isCallExpression(e) && ts.isIdentifier(e.expression)
            && ownName(this.checker, this.checker.getSymbolAtLocation(e.expression)) === "View") {
            if (this.worker) {
                throw this.workerCant(e, "show anything with View(() => ...)", "Return what it made, and show it in the @view that awaits the worker.",
                    "is no part of the match");
            }
            this.view(e, node, indent);
            return;
        }
        if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression)
            && LIST_CHANGES.has(e.expression.name.text) && this.isList(e.expression.expression)) {
            this.listChange(e, e.expression.expression, e.expression.name.text, node, indent);
            return;
        }
        if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression)
            && MAP_CHANGES.has(e.expression.name.text) && this.isMap(e.expression.expression)) {
            this.mapChange(e, e.expression.expression, e.expression.name.text, node, indent);
            return;
        }
        if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression)
            && SET_CHANGES.has(e.expression.name.text) && this.isSet(e.expression.expression)) {
            this.setChange(e, e.expression.expression, e.expression.name.text, node, indent);
            return;
        }
        if (ts.isCallExpression(e) && e.expression.kind === ts.SyntaxKind.SuperKeyword) {
            this.superConstruct(e, indent);
            return;
        }
        if (ts.isNewExpression(e) && (this.classes.classOf(this.checker.getSymbolAtLocation(e.expression))?.kind === "simulated" || this.ctx.helpers.doesMore(e))) {
            const made = this.construct(e);
            this.out.line(indent, `${made.spawned ?? made.code};`, node);
            return;
        }
        const asked = ts.isCallExpression(e) && !this.guarding.has(e) ? this.askedOf(e, true) : [];
        if (asked.length) { // this.state?.exit(this)
            this.out.line(indent, `if (${asked.join(" && ")})`, node);
            this.out.line(indent, "{", null);
            this.line = { node, indent: indent + 1 };
            this.callStatement(e as ts.CallExpression, node, indent + 1);
            this.out.line(indent, "}", null);
            return;
        }
        if (ts.isCallExpression(e) || ts.isPropertyAccessExpression(e) && isEffect(e)) {
            this.callStatement(e, node, indent);
            return;
        }
        // ready && this.go();   hit ? this.die() : this.run();   a++, b--;
        const op = ts.isBinaryExpression(e) ? e.operatorToken.kind : undefined;
        if (ts.isConditionalExpression(e) || op === ts.SyntaxKind.AmpersandAmpersandToken || op === ts.SyntaxKind.BarBarToken) {
            const [asked, then, other] = ts.isConditionalExpression(e) ? [e.condition, e.whenTrue, e.whenFalse] : [(e as ts.BinaryExpression).left, (e as ts.BinaryExpression).right];
            const is = this.condition(asked);
            this.out.line(indent, `if (${(op === ts.SyntaxKind.BarBarToken ? not(is) : is).code})`, node);
            this.lineOfOwn(then, node, indent);
            if (!other) return;
            this.out.line(indent, "else", null);
            this.lineOfOwn(other, node, indent);
            return;
        }
        if (op === ts.SyntaxKind.CommaToken) {
            for (const part of [(e as ts.BinaryExpression).left, (e as ts.BinaryExpression).right]) {
                this.ownLines.add(part);
                this.partOfLine(part, node, indent);
            }
            return;
        }
        throw this.refuse("PTS0002", e, "This line has no effect. Do something with what it gives, or remove it.");
    }

    /** `e`, a part of the line `node` that runs by itself, as a line in a block. */
    private lineOfOwn(e: ts.Expression, node: ts.Node, indent: number): void {
        this.out.line(indent, "{", null);
        this.line = { node, indent: indent + 1 };
        this.ownLines.add(e);
        this.scoped(() => this.partOfLine(e, node, indent + 1));
        this.line = { node, indent };
        this.out.line(indent, "}", null);
    }
    private readonly ownLines = new Set<ts.Node>();

    /** `e`, one of the lines that the line `node` is: what it wrote is its own. */
    private partOfLine(e: ts.Expression, node: ts.Node, indent: number): void {
        const before = this.out.lines.length;
        this.expressionStatement(e, node, indent);
        if (this.out.lines.length > before) this.effects?.wroteWith(skipOuter(e));
    }

    /** `this.target?.hurt(this.next());`, whose next runs only where there is a target: the line is an if's. Whether it is one. */
    private guardedLine(e: ts.CallExpression, node: ts.Node, indent: number): boolean {
        if (this.guarding.has(e)) return false;
        const on = ts.isPropertyAccessExpression(e.expression) && e.expression.questionDotToken ? skipOuter(e.expression.expression) : null;
        const struct = on ? this.classes.structAt(on) : undefined, hands = this.handsOn(e);
        // this.bag.find(...)?.hit(2): changePlain finds it, and asks. What is before another ?. is asked first
        // (this.near?.rows[this.next()]?.push(2): next runs only where there is a near)
        let inner: ts.Expression | null = null;
        for (let at: ts.Expression = e; ts.isPropertyAccessExpression(at) || ts.isCallExpression(at) || ts.isElementAccessExpression(at); at = skipOuter(at.expression)) {
            if ((ts.isElementAccessExpression(at) || this.isGotten(at)) && !this.guarding.has(at) && this.leavesOut(at)) inner = at;
        }
        const before = inner ?? (on && struct && !struct.family ? on : null), asks = before ?? e;
        if (before && (this.guarding.has(before) || !ts.isOptionalChain(before) || !hands)) {
            if (ts.isElementAccessExpression(before) && !this.placed(before)) this.holdStill(before); // this.bag[this.next()]?.hit(2)
            return false;
        }
        if (!hands) return false;
        this.onceEach(asks);
        const { tests, once } = this.guards(asks);
        if (once && hands === "runs") throw this.inConstFirst(once);
        if (once || !tests.length) return false;
        this.out.line(indent, `if (${allOf(tests).code})`, node);
        this.out.line(indent, "{", null);
        this.line = { node, indent: indent + 1 };
        this.guarding.add(asks);
        this.expressionStatement(e, node, indent + 1);
        this.guarding.delete(asks);
        this.out.line(indent, "}", null);
        return true;
    }
    private readonly guarding = new Set<ts.Expression>();

    /** A line that is a call. */
    private callStatement(e: ts.CallExpression | ts.PropertyAccessExpression, node: ts.Node, indent: number): void {
        {
            this.statementCall = e;
            this.edits = [];
            const acts = ts.isCallExpression(e) && this.givenCall(e) && e.arguments.some(a => this.acts(a));
            let value: Value;
            try {
                value = ts.isCallExpression(e) ? this.inTurn(e) : this.expression(e);
            } finally {
                this.statementCall = null;
            }
            if (!value.code) return; // Done before it (changePlain)
            if (value.type.k !== "void" && ts.isCallExpression(e) && isHarmless(this.checker, e)) {
                const name = (e.expression as ts.PropertyAccessExpression).name?.text ?? "String";
                throw this.refuse("PTS0002", e, name in LIST_BLOCKS ? `${name}(...) gives a value, and this line leaves it. To do something for each item, write for (const x of ${(e.expression as ts.PropertyAccessExpression).expression.getText()}) { ... }.`
                    : `${name}(...) only gives a value, and this line leaves it. Store what it gives, or remove the line.`);
            }
            if (!this.edits.length) {
                // `animator.getBool(this.next());`: what it's given does something, and nothing takes what it gives
                // ...and a number that's rolled is the match's next one
                this.out.line(indent, `${(acts || value.code.startsWith("Random.")) && !["void", "entity", "defined"].includes(value.type.k) ? "_ = " : ""}${value.spawned ?? value.code};`, node);
                return;
            }
            // Another entity's method that changes it: run where it's edited
            this.out.line(indent, this.edits.join(", "), node);
            this.out.line(indent, "{", null);
            this.out.line(indent + 1, `${value.code};`, node);
            this.out.line(indent, "}", null);
            this.edits = [];
        }
    }

    /** `await Match.wait(s)`, `await Match.nextTick()`, or `await this.asyncHelper(...)` as a statement. */
    private awaitStatement(e: ts.AwaitExpression, node: ts.Node, indent: number): void {
        if (!this.method.isAsync) {
            throw this.refuse("PTS0002", e, "await needs an async method, like async reload() { await Match.wait(1.5); }");
        }
        if (this.inQueryLoop > 0) {
            throw this.refuse("PTS0002", e, "await can't be used inside a findAll() loop. Collect the entities in a list, then loop over the list.");
        }
        const awaited = skipOuter(e.expression);
        if (ts.isCallExpression(awaited)) {
            const { expression: callee } = awaited, obj = ts.isPropertyAccessExpression(callee) ? callee.expression : callee;
            const name = ts.isPropertyAccessExpression(callee) ? callee.name.text : "";
            const own = ts.isIdentifier(obj) ? ownName(this.checker, this.checker.getSymbolAtLocation(obj)) : undefined;
            if (own === "Match" && name === "wait") {
                const [secExpr] = this.args(awaited, 1);
                const sec = this.typed(secExpr!, FLOAT);
                this.out.line(indent, `await Wait.Seconds(${sec});`, node);
                return;
            }
            if (own === "Match" && name === "nextTick") {
                this.args(awaited, 0);
                this.out.line(indent, "await Wait.Ticks(1);", node);
                return;
            }
            const asyncCall = this.tryAwaitHelper(awaited);
            if (asyncCall) {
                this.out.line(indent, `await ${asyncCall.code};`, node);
                return;
            }
        }
        throw this.refuse("PTS0002", e, "Simulated code can only await Match.wait(seconds), Match.nextTick() or an async simulated method");
    }

    /** Recognizes `this.asyncHelper(...)`, `super.asyncHelper(...)`, or `Class.asyncStatic(...)` under `await`. */
    private tryAwaitHelper(node: ts.CallExpression): Value | null {
        const outer = this.ctx.helpers.outerAt(node.expression);
        if (outer?.modifiers?.some(m => m.kind === ts.SyntaxKind.AsyncKeyword)) return this.outerCall(node.expression, node, true);
        if (!ts.isPropertyAccessExpression(node.expression)) return null;
        const name = node.expression.name.text;
        const object = node.expression.expression;
        const cls = this.classAt(object);
        if (cls) {
            const method = this.tree.method(name, cls, true);
            if (method?.isAsync) return this.helperCall(this.tree.variant(method, method.owner, "function"), node, "static", true);
        }
        if (object.kind === ts.SyntaxKind.SuperKeyword && !this.isInput) {
            const above = this.owner.base;
            const target = above ? this.tree.method(name, above, this.method.isStatic) : undefined;
            if (target?.isAsync) return this.superCall(name, node, true);
        }
        if (object.kind === ts.SyntaxKind.ThisKeyword && !this.method.isStatic && !this.isInput && !this.plain) {
            const method = this.tree.method(name, this.runsFor);
            if (method?.isAsync) return this.helperCall(this.tree.variant(method, this.runsFor, "function"), node, "this", true);
        } else if (!cls && !this.isInput && object.kind !== ts.SyntaxKind.SuperKeyword) {
            const of = this.narrowedAny(object);
            const method = of && this.tree.method(name, of);
            if (method?.isAsync) {
                this.awaited = node;
                return this.call(node);
            }
        }
        return null;
    }

    /** Whether `call` may put another where `on` is, or where what has it is. */
    private movedBy(call: ts.Expression, on: ts.Expression): boolean {
        for (let e = skipOuter(on); ; e = skipOuter(e.expression)) {
            if (this.done.has(e) || ts.isIdentifier(e) || e.kind === ts.SyntaxKind.ThisKeyword) return false;
            if (ts.isElementAccessExpression(e)) {
                if (this.ctx.helpers.naming.movesIn(call, e)) return true;
            } else if (ts.isPropertyAccessExpression(e)) {
                const field = this.checker.getSymbolAtLocation(e.name);
                if (!field || this.ctx.helpers.changesIn(call, field, 0).length > 0) return true;
            } else return true;
        }
    }

    /** Works out on a line before the calls that find the place `left`, which is looked at and then written: `this.bags[this.next()]!.n ??= 7`. */
    private placeOnce(left: ts.Expression, indent: number, node: ts.Node): void {
        const calls: ts.Expression[] = [], moved = placesIn(left).filter((p, i, all) => this.mayMove(p, all.slice(i + 1)));
        const visit = (n: ts.Node): void => {
            if (this.done.has(n)) return;
            if (moved.includes(n as ts.Expression)) { // `this.rows[this.n]![this.next()] ||= 2`
                calls.push(n as ts.Expression);
                return;
            }
            // (`(armed ? this.pick() : this.next()).n **= 2`: only one of them runs)
            const either = ts.isConditionalExpression(n) || ts.isBinaryExpression(n) && [ts.SyntaxKind.AmpersandAmpersandToken, ts.SyntaxKind.BarBarToken, ts.SyntaxKind.QuestionQuestionToken].includes(n.operatorToken.kind);
            if (either && this.acts(n)) {
                calls.push(n as ts.Expression);
                return;
            }
            const own = ts.isCallExpression(n) && !this.isGotten(n);
            if (own || ts.isNewExpression(n) || writes(n) || n !== left && ts.isPropertyAccessExpression(n) && runsAsRead(n)) calls.push(n as ts.Expression);
            else ts.forEachChild(n, visit);
        };
        visit(left);
        for (const call of calls) {
            for (let at: ts.Node = call; at !== left; at = at.parent) {
                // (What is before it is found before it runs)
                const { parent: up } = at, on = ts.isElementAccessExpression(up) && up.argumentExpression === at ? up.expression
                    : ts.isCallExpression(up) && ts.isPropertyAccessExpression(up.expression) && up.expression !== at ? up.expression.expression : null;
                if (on && this.movedBy(call, on)) throw this.inConstFirst(call);
            }
            const value = this.expression(call);
            if (value.optional || !ONCE.has(value.type.k)) throw this.inConstFirst(call);
            const once = `purrOnce${++this.temps}`;
            this.out.line(indent, `var ${once} = ${value.code};`, node);
            this.done.set(call, { ...value, code: once, strength: undefined });
        }
    }

    /** `left = right` in a block, which runs where `left ||= right` sets it: all that `right` does is on lines there. */
    private setWithin(left: ts.Expression, right: ts.Expression, node: ts.Node, indent: number): void {
        this.out.line(indent, "{", null);
        if (!callsIn(left)) this.ownLines.add(right);
        this.assignment(left, "=", right, node, indent + 1);
        this.out.line(indent, "}", null);
    }

    private assignment(left: ts.Expression, operator: string, right: ts.Expression, node: ts.Node, indent: number): void {
        const local = operator === "=" && ts.isIdentifier(left) ? this.find(left.text) : undefined, made = local?.type.k === "maybe" ? this.checker.getSymbolAtLocation(left)?.valueDeclaration : undefined;
        if (made && ts.isVariableDeclaration(made) && !made.type) this.ask(right = unsaid(right)); // t = this.words[9]!; where a line asks if t is there
        // (Read, and then written: Purr's own += finds its place once)
        if (["??=", "||=", "&&=", "**="].includes(operator) || operator !== "=" && this.declaredNone(left)) this.placeOnce(left, indent, node);
        if (operator === "??=") {
            const value = this.asItIs(left), family = value.type.k === "struct" && value.type.of.family ? value.type.of : null;
            if (!value.optional && !family && value.type.k !== "entity") {
                if (!this.always(left, value.type)) throw this.neverOther(left, value.type, "??=");
                if (!this.placed(left)) this.out.line(indent, `var purrOnce${++this.temps} = ${value.code};`, node); // (What finds its place runs)
                else this.because(node, `${left.getText()} is always there`);
                this.leftOut(right, "it never runs");
                return;
            }
            const none = value.optional ? this.isNone(value, true) : family ? this.isThere(value, family, false) : this.namesOne(left, value, false);
            this.out.line(indent, `if (${none.code})`, node);
            this.setWithin(left, right, node, indent);
            return;
        }
        if (operator === "||=" || operator === "&&=") {
            this.out.line(indent, `if (${this.truth(left, this.asItIs(left), operator === "&&=").code})`, node);
            this.setWithin(left, right, node, indent);
            return;
        }
        if (!["=", "+=", "-=", "*=", "/=", "%=", "**=", "&=", "|=", "^=", "<<=", ">>="].includes(operator)) {
            throw this.refuse("PTS0002", node, `${operator} isn't supported in simulated code`);
        }
        const named = bare(left), names = ts.isIdentifier(named) ? this.find(named.text) : undefined;
        if (names?.at) { // best = p;
            this.out.line(indent, `${names.at} = ${this.placeOf(right, this.receiver(names.element!))};`, node);
            return;
        }
        // Match.timeScale = ... (and compound assignments on it)
        const cleanLeft = skipOuter(left);
        if (ts.isPropertyAccessExpression(cleanLeft) && ts.isIdentifier(cleanLeft.expression)
            && ownName(this.checker, this.checker.getSymbolAtLocation(cleanLeft.expression)) === "Match") {
            if (cleanLeft.name.text !== "timeScale") {
                throw this.refuse("PTS0002", cleanLeft.name, `Match.${cleanLeft.name.text} is read-only`);
            }
            if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only set its own fields");
            if (!["=", "+=", "-=", "*=", "/="].includes(operator)) {
                throw this.refuse("PTS0002", node, `${operator} isn't supported on Match.timeScale`);
            }
            if (operator === "=") {
                const c = this.constNumber(right);
                if (c !== null && c < 0) {
                    throw this.refuse("PTS0002", right, "Match.timeScale can't be below 0. 0 pauses and 1 is full speed.");
                }
                if (c !== null && c > 1) {
                    throw this.refuse("PTS0002", right, "Match.timeScale can't be above 1. 0 pauses and 1 is full speed.");
                }
            }
            const value = this.expression(right, FLOAT);
            const rhs = this.coerce(value, FLOAT, right);
            this.needs.timeScale = 2;
            const wanted = operator === "=" ? rhs : `purrTimeScale.value ${operator[0]} (${rhs})`;
            this.out.line(indent, `Time.SetScale(purrTimeScale, ${wanted}, "Match.timeScale");`, node);
            return;
        }
        this.ownParameter(cleanLeft);
        if (this.wheelAssignment(cleanLeft, operator, right, node, indent)) return;
        if (ts.isPropertyAccessExpression(cleanLeft) || ts.isElementAccessExpression(cleanLeft)) this.staysDuring(cleanLeft.expression, [right], true);
        if (this.navAssignment(cleanLeft, operator, right, node, indent)) return;
        this.placeFirst(left, right, node, indent);
        let place = this.place(left), target = operator === "=" ? place : this.within(place);
        const on = ts.isPropertyAccessExpression(cleanLeft) || ts.isElementAccessExpression(cleanLeft) ? cleanLeft.expression : null;
        const runs = target.kind === "edit" && (writesIn(right) || this.ctx.helpers.leaves(right));
        if (runs && operator !== "=" && target.kind === "edit" && target.field.includes("(")) { // this.target.bag[this.next()]! += this.next()
            this.placeOnce(left, indent, node);
            target = this.within(place = this.place(left));
        }
        if (target.kind === "edit" && runs && (writesIn(right) || !(on && this.steady(on))) && !/^purrOnce\d+$/.test(target.entity)) { // this.target.hp = this.next(), which may put another there
            const kept = `purrOn${++this.temps}`;
            this.out.line(indent, `var ${kept} = ${target.entity};`, node);
            target.entity = kept;
        }
        // A number or text that may be missing is changed whole: `best = best! + 1`
        const whole = target !== place;
        // `this.gold += await ...`: added to what it was before the wait, as in TypeScript
        let was: Value | null = null, open = false;
        // `this.target.best! += this.drop()`: whether there is one is asked before that runs
        if (runs && operator !== "=" && target.guard && !(awaitIn(right) && !this.steady(left))) {
            this.out.line(indent, `if (${target.guard})`, node);
            this.out.line(indent++, "{", null);
            if (place.guard) target.guard = place.guard;
            else delete target.guard;
            open = true;
        }
        // `this.gold += this.next()?.gold ?? 0`: what is asked with ?. is found on a line before, which may change it
        const changed = target.kind === "plain" && operator !== "=" && this.changedBy(cleanLeft, right), asked = changed && holdsChain(right);
        if (operator !== "=" && (asked || !ts.isIdentifier(cleanLeft) && (awaitIn(right) && !this.steady(left) || target.kind === "edit" && this.changesMatch(right)))) {
            const value = this.expression(left);
            was = { ...value, code: `purrWas${++this.temps}`, strength: undefined };
            this.out.line(indent, `var ${was.code} = ${value.code};`, node);
        }
        // `this.target.hp -= this.hit()`: what it was is read before that runs, so in the value and not in the Edit
        let before = was?.code ?? null;
        if (runs && !was && operator !== "=" && target.kind === "edit") before = `purrWorld.Get<${target.component}>(${target.entity}).${target.field}`;
        const moved = target.kind === "plain" && this.acts(right) ? placesIn(left).filter(p => !this.done.has(p) && this.mayMove(p, [right])) : [], from = this.out.at;
        const value = operator === "+=" && target.type.k === "text" ? this.joinedOn(right, target.type) : this.expression(right, target.type);
        if ((moved.length || changed && !was) && this.out.at[0] > from[0]) {
            // `this.marks[this.n] = { ...this.next() }.a`: what the value is made of is on lines before, so what the place is, and had, is on lines before those
            const ahead = this.out.cut(from);
            for (const part of moved) this.keptFirst(part, node, indent);
            if (moved.length) target = operator === "=" ? this.place(left) : this.within(this.place(left));
            if (changed && !was) {
                const had = this.expression(left);
                before = `purrWas${++this.temps}`;
                this.out.line(indent, `var ${before} = ${had.code};`, node);
            }
            this.out.put(ahead);
        }
        if (operator === "=") {
            this.notShared(right, value);
            this.notHalved(value.type, () => this.ctx.sharing.halvedBy(right.parent, right));
        }
        if (operator === "+=" && target.type.k === "text" && before === null) {
            // Text joined on: what it shows
            const joined = this.asText(value, right).code;
            this.changeAt(target, target.kind === "plain" ? 0 : ++this.temps, indent, node, place => [whole ? `${place.slice(0, -1)} = ${place} + (${joined});` : `${place} += ${joined};`]);
            return;
        }
        let code = operator === "=" ? this.coerce(value, target.type, right)
            : operator === "+=" && target.type.k === "text" ? held(this.asText(value, right), STRENGTH["+"] + 1) : this.changeBy(left, operator, right, target.type, value, node);
        if (operator === "**=") { // Purr has no ** of its own
            code = `Math.Pow(${before ?? this.expression(left).code}, ${code})`;
            operator = "=";
        } else if (before !== null) {
            code = `${before} ${operator.slice(0, -1)} ${value.strength === undefined ? code : `(${code})`}`;
            operator = "=";
        }
        let finalCode = target.asLong && !/^-?\d+$/.test(code) ? `long(${code})` : target.not ? opposite(code) : code;
        if (this.classes.parenting && ts.isPropertyAccessExpression(cleanLeft) && cleanLeft.name.text === "rotation"
            && (target.kind === "plain" ? target.code === "purrTransform.localRotation" : target.component === "Transform" && !target.set)) {
            if (target.kind === "edit" && !/^[\w.]+$/.test(target.entity)) {
                const once = `purrRotated${++this.temps}`;
                this.out.line(indent, `var ${once} = ${target.entity};`, node);
                target.entity = once;
            }
            const entity = target.kind === "plain" ? this.self() : target.entity;
            finalCode = `(Math.Inverse(${this.rotationChain(entity)}) * ${this.coerce(value, target.type, right, STRENGTH["*"] + 1)})`;
        }
        if (target.flat) finalCode = target.flat === "angle" ? `${this.bodyAngle()}(${finalCode})` : /^\w+$/.test(finalCode) ? `${finalCode}.xy` : `(${finalCode}).xy`;
        const set = (place: string, given: string) => whole ? `${place.slice(0, -1)} = ${operator === "=" ? given : `${place} ${operator.slice(0, -1)} (${given})`};` : `${place} ${operator} ${given};`;
        if (target.kind === "plain") {
            this.changeAt(target, 0, indent, node, place => [set(place, finalCode)]);
            return;
        }
        if (target.set) {
            this.out.line(indent, `${target.set}(purrWorld, ${target.entity}, ${finalCode});`, node);
            if (open) this.out.line(indent - 1, "}", null);
            return;
        }
        // Another entity's: its component is changed through the World, the value worked out before
        const n = ++this.temps;
        let given = finalCode;
        if (!/^[\w.]+$/.test(finalCode)) {
            given = `purrValue${n}`;
            const declType = target.asLong ? "long" : target.flat ? target.flat === "angle" ? "float" : "float2" : purrType(target.type);
            this.out.line(indent, `${declType} ${given} = ${finalCode};`, node);
        }
        this.changeAt(target, n, indent, node, place => [set(place, given)]);
        if (open) this.out.line(indent - 1, "}", null);
    }

    /** Refuses a change of a method's parameter, which is the caller's value: Purr's are read-only, so one is made to a copy. */
    private ownParameter(node: ts.Expression): void {
        if (!ts.isIdentifier(node) || !this.method.params.some(p => p.name === node.text) || !this.find(node.text)?.given) return;
        throw this.refuse("PTS0002", node, `Parameters are read-only in simulated code. Copy ${node.text} into a let ` +
            `and change that: let ${node.text}2 = ${node.text};`);
    }

    /** The lines that change what is at `target`, each written of the place: another entity's in an Edit of its component, a Map's value where it has one. */
    private changeAt(target: Target, n: number, indent: number, node: ts.Node, lines: (place: string) => readonly string[]): void {
        const { guard } = target;
        if (guard) {
            this.out.line(indent, `if (${guard})`, node);
            this.out.line(indent++, "{", null);
        }
        if (target.kind === "plain") for (const line of lines(target.code)) this.out.line(indent, line, node);
        else {
            this.out.line(indent, this.edit(target.component, target.entity, `purrEdit${n}`), node);
            this.out.line(indent, "{", null);
            // `other.hits[other.at]!++`, `other.items.push(other.items.length)`: what it reads of the same entity is the Edit's
            const read = /^[\w.]+$/.test(target.entity) ? `purrWorld.Get<${target.component}>(${target.entity})` : null;
            for (const line of lines(`purrEdit${n}.${target.field}`)) this.out.line(indent + 1, read ? line.replaceAll(read, `purrEdit${n}`) : line, node);
            this.out.line(indent, "}", null);
        }
        if (guard) this.out.line(indent - 1, "}", null);
    }

    /**
     * `this.nearest().hp = this.roll()`, `this.at(1).items[this.next()] = 2`: whose place it is comes first in TypeScript,
     * then each index, then the value. Another entity's is changed once its value is known, so those are kept before it.
     */
    private placeFirst(left: ts.Expression, right: ts.Expression, node: ts.Node, indent: number): void {
        const parts: ts.Expression[] = [];
        let at = skipOuter(left), another = false;
        while (!another && (ts.isPropertyAccessExpression(at) || ts.isElementAccessExpression(at) || this.isGotten(at))) {
            if (ts.isElementAccessExpression(at)) parts.unshift(at.argumentExpression);
            else if (this.isGotten(at)) parts.unshift(at.arguments[0]!);
            at = skipOuter(this.isGotten(at) ? at.expression.expression : at.expression);
            another = this.classes.isReference(at) && !this.ownReceiver(at);
        }
        another ||= ts.isIdentifier(at) && this.find(at.text)?.target?.kind === "edit";
        if (!another && !this.acts(at)) {
            // Its own list's: what the value finds with `?.` is asked for on a line before, which may change the index
            if (!this.acts(right) || !holdsChain(right)) return;
            for (const part of parts.filter(p => this.acts(p) || readsState(p) || this.setsVariableOf(p, right))) this.keptFirst(part, node, indent);
            return;
        }
        parts.unshift(at);
        // (a value that only reads, `(this.hp)` too, is worked out before the Edit: what it reads is what the place left)
        const last = this.acts(right) || readsState(right) ? parts.length : parts.map(p => this.acts(p)).lastIndexOf(true);
        for (const [i, part] of parts.slice(0, last).entries()) {
            // (the 1 of `this.at(1).hits++` is no code of the file's)
            const later = right.pos < 0 ? parts.slice(i + 1) : [...parts.slice(i + 1), right];
            // (`this.other.hp = this.roll()`: whose it is stays, but for a roll that may put another there)
            const named = part === at && /^[\w.!]+$/.test(at.getText());
            if (named ? later.some(l => this.ctx.helpers.naming.movesIn(l, at)) : !this.placed(part) || this.mayMove(part, later)) this.keptFirst(part, node, indent);
        }
    }

    /** Whether what `part` gives may be another once `later` is worked out. */
    private mayMove(part: ts.Expression, later: readonly ts.Expression[]): boolean {
        return (this.acts(part) || readsState(part)) && later.some(l => this.acts(l)) || later.some(l => this.setsVariableOf(part, l));
    }

    /** Whether `by` gives a variable that `part` reads another value: `marks[at] = at++`. */
    private setsVariableOf(part: ts.Expression, by: ts.Node): boolean {
        const to = writes(by), name = to && skipOuter(to), set = name && ts.isIdentifier(name) ? this.checker.getSymbolAtLocation(name) : undefined;
        const reads = (n: ts.Node): boolean => ts.isIdentifier(n) && this.checker.getSymbolAtLocation(n) === set || !!ts.forEachChild(n, reads);
        return !!set && reads(part) || !!ts.forEachChild(by, n => this.setsVariableOf(part, n));
    }

    /** Whether what `place` has may be another once `by` is worked out. */
    private changedBy(place: ts.Expression, by: ts.Expression): boolean {
        const field = ts.isPropertyAccessExpression(place) ? this.checker.getSymbolAtLocation(place.name) : undefined;
        return this.mayMove(place, [by]) && (!field || this.ctx.helpers.changesIn(by, field, 0).length > 0);
    }

    /** Works `part` out on a line before the one it's in. */
    private keptFirst(part: ts.Expression, node: ts.Node, indent: number): void {
        const value = this.expression(part), name = `purrOnce${++this.temps}`;
        this.out.line(indent, `var ${name} = ${value.code};`, node);
        this.done.set(part, { ...value, code: name, strength: undefined });
    }

    /** What `left op= right` changes a number by, refused where the place can't have what JavaScript gives: `this.hp *= 1.5` of an i32. */
    private changeBy(left: ts.Expression, operator: string, right: ts.Expression, type: PType, value: Value, node: ts.Node): string {
        const op = operator.slice(0, -1);
        if (!op) return this.coerce(value, type, right);
        if (!isNumber(type)) {
            throw this.refuse("PTS0002", node, `${operator} only works on numbers. For ${spoken(type)}, assign the result, like this.position = this.position.add(step).`);
        }
        if (type.k === "int" && (op === "/" || op === "**" || isNumber(value.type) && !value.optional && !value.missing && !isWhole(value))) {
            const by = ts.isBinaryExpression(right) || ts.isConditionalExpression(right) ? `(${right.getText()})` : right.getText();
            throw this.refuse("PTS0005", node, `${operator} can give a fraction, and ${left.getText()} is an i32. Use ` +
                `${left.getText()} = Math.trunc(${left.getText()} ${op} ${by}).`);
        }
        if (type.k !== "int" && !["+", "-", "*", "/", "%", "**"].includes(op)) {
            throw this.refuse("PTS0002", node, `${op} needs whole numbers, and ${left.getText()} isn't one. Declare it as i32, like hp: i32.`);
        }
        return this.coerce(value, type, right);
    }

    /** What a change of what is at `node` changes: the value there, of a place that may have none. */
    private target(node: ts.Expression, keep?: (code: string, type: PType) => string): Target {
        return this.within(this.place(node, keep));
    }

    /** The value in a place that may have none, which is changed where there is one: `slot!.count = 2`. */
    private within(place: Target): Target {
        if (place.type.k !== "maybe") return place;
        const { of: type } = place.type, read = place.kind === "plain" ? place.code : `purrWorld.Get<${place.component}>(${place.entity}).${place.field}`;
        const guard = `${place.guard ? `${place.guard} && ` : ""}${read} != null`;
        return place.kind === "plain" ? { ...place, code: `${place.code}!`, type, guard } : { ...place, field: `${place.field}!`, type, guard };
    }

    /** The lines to write for a `set` or an `add` on what another gave, `node` one of them: `m.set(1, a); m.set(2, b);` for `m.set(1, a).set(2, b)`. */
    private chainOf(node: ts.Expression): string | null {
        const puts = (n: ts.Node): n is ts.CallExpression & { expression: ts.PropertyAccessExpression } => ts.isCallExpression(n) && ts.isPropertyAccessExpression(n.expression)
            && (n.expression.name.text === "set" || n.expression.name.text === "add")
            && /^(Map|Set)$/.test(this.checker.getTypeAtLocation(n.expression.expression).getSymbol()?.getName() ?? "");
        if (!puts(node)) return null;
        let base: ts.Expression = node;
        for (let up: ts.Node = node.parent.parent; puts(up); up = up.parent.parent) base = up;
        const calls: string[] = [];
        for (; puts(base); base = skipOuter(base.expression.expression)) calls.unshift(`${base.expression.name.text}(${base.arguments.map(a => a.getText()).join(", ")});`);
        const made = ts.isNewExpression(base) ? "made" : base.getText();
        return `${made === "made" ? `const made = ${base.getText()}; ` : ""}${calls.map(call => `${made}.${call}`).join(" ")}`;
    }

    /** What an assignment changes: a local, a field of this entity or of the statics, or another entity's. */
    private place(node: ts.Expression, keep?: (code: string, type: PType) => string): Target {
        while (ts.isParenthesizedExpression(node) || ts.isNonNullExpression(node)) node = node.expression;
        if (this.plain && node.kind === ts.SyntaxKind.ThisKeyword) return { kind: "plain", code: "purrMe", type: { k: "struct", of: this.plain } };
        if (ts.isCallExpression(node) && this.classes.heldAt(node) === node) return this.foundPlace(node).target; // this.bag.find(...)!.count += 1
        if (ts.isElementAccessExpression(node)) {
            // A list's element: written where it is, nothing past the end
            const list = this.target(node.expression);
            if (list.type.k !== "list") {
                throw this.refuse("PTS0002", node, list.type.k === "text" ? "A string's characters can't be changed. Build a new one: text.slice(0, i) + c + text.slice(i + 1)"
                    : `${spoken(list.type)} has no elements to set`);
            }
            const base = skipOuter(node.expression);
            if (this.method.kind !== "native" && list.kind === "plain" && ts.isIdentifier(base) && this.find(base.text)?.given && !this.givesBack(base)) {
                throw this.refuse("PTS0002", node, `List parameters are copies. Set the field directly, or copy ${base.text} with [...${base.text}].`);
            }
            this.inOwn(node, base);
            const at = keep ? keep(this.index(node.argumentExpression), INT) : this.index(node.argumentExpression), index = `[${at}]`;
            return list.kind === "plain" ? { kind: "plain", code: list.code + index, type: list.type.of, element: "is", in: { list: list.code, at } }
                : { ...list, field: list.field + index, type: list.type.of, element: "is" };
        }
        if (ts.isIdentifier(node)) {
            const local = this.find(node.text);
            if (!local) {
                throw this.refuse("PTS0003", node, `${node.text} belongs to the page. Store match state in a field or change it in View(() => ...).`);
            }
            if (local.row) throw this.refuse("PTS0002", node, "A loop's entity can't be reassigned. Set its fields instead.");
            if (local.componentParam) {
                throw this.refuse("PTS0002", node, `${node.text} is a component. Set its fields, like ${node.text}.velocity = ...`);
            }
            return local.target ?? { kind: "plain", code: local.purr, type: local.type, ...(local.element ? { element: "is" as const } : {}) };
        }
        if (!ts.isPropertyAccessExpression(node)) {
            if (saysCopies && this.classes.isKept(this.checker.getTypeAtLocation(node))) { // this.best().hp = 3; (this.a || this.b).push(4);
                if (!this.first(node)) throw this.inConstFirst(node);
                const { code, type, optional } = this.expression(node), of = `purrOf${++this.temps}`, is: PType = optional && type.k !== "maybe" ? { k: "maybe", of: type, none: "either" } : type;
                this.ahead(`mut ${purrType(is)} ${of} = ${code};`);
                return { kind: "plain", code: of, type: is };
            }
            if (this.classes.isKept(this.checker.getTypeAtLocation(node))) {
                // this.byId.set(1, a).set(2, b); and what `this.shelves()` gives, which no place has
                const puts = this.chainOf(node);
                if (puts) throw this.refuse("PTS0002", node, `Put each on a line of its own: ${puts}`);
                if (ts.isCallExpression(node) && isRead(node)) throw this.refuse("PTS0002", node, `${node.getText()} is a getter, which gives the match a copy. Change the field itself.`);
                const asked = ts.isCallExpression(node) ? this.checker.getResolvedSignature(node)?.declaration : undefined;
                if (asked && !asked.getSourceFile().isDeclarationFile) {
                    throw this.refuse("PTS0002", node, `Keep what ${node.getText()} gives in a variable first, and use that.`);
                }
                const from = ts.isCallExpression(node) && ts.isPropertyAccessExpression(node.expression) && node.expression.name.text === "filter" ? node.expression.expression : null;
                throw this.refuse("PTS0002", node, `${node.getText()} gives the match a copy, so changing that would change nothing the match keeps. ` +
                    (from ? `Name the one in the list itself: ${from.getText()}.find(${(node as ts.CallExpression).arguments.map(a => a.getText()).join(", ")})!` : "Change it where it's kept, like this.items."));
            }
            throw this.refuse("PTS0002", node, ts.isObjectLiteralExpression(node) || ts.isArrayLiteralExpression(node) ? "This sets too much at once. Set each on a line of its own, like this.speed = other.speed."
                : "Only variables and fields can be assigned, like this.speed = 2");
        }
        const name = node.name.text;
        const object = skipOuter(node.expression);
        if (this.classes.shared.fields.size) {
            const of = this.classes.shared.typeOf(this.checker, this.checker.getTypeAtLocation(object));
            const field = of?.k === "shared" ? this.classes.shared.fields.get(of.name + "." + name) : undefined;
            if (field) {
                const base = this.target(object);
                return base.kind === "plain" ? { kind: "plain", code: base.code + "." + name, type: field }
                    : { ...base, field: base.field + "." + name, type: field };
            }
        }
        // A field of a struct declared in TypeScript: of a local, a field, a list's element
        const struct = this.classes.structAt(object);
        if (struct) return this.structTarget(node, object, struct);
        // Physics3D.gravity = ... / Physics2D.gravity = ...
        const ownObj = ts.isIdentifier(object) ? ownName(this.checker, this.checker.getSymbolAtLocation(object)) : undefined;
        if (ownObj === "Chunks" && (name === "size" || name === "linger")) {
            if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only set its own fields");
            this.needs.chunksStreaming = 2;
            return { kind: "plain", code: `purrChunksStreaming.${name}`, type: name === "size" ? FLOAT : INT };
        }
        if (ownObj === "Physics3D" || ownObj === "Physics2D") {
            const dim: PhysicsDim = ownObj === "Physics3D" ? 3 : 2;
            const settingType = PHYSICS_WORLD_SETTINGS[dim][name];
            if (!settingType) {
                throw this.refuse("PTS0002", node.name, `${ownObj} has no writable setting ${name}. Use ` +
                        `${Object.keys(PHYSICS_WORLD_SETTINGS[dim]).join(", ")}.`);
            }
            if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only set its own fields");
            this.needs.physics = 2;
            return { kind: "plain", code: `purrPhysics.${name}`, type: settingType };
        }
        const statics = this.staticsAt(object);
        if (statics) {
            const found = this.tree.staticField(name, statics);
            if (!found) throw this.refuse("PTS0002", node.name, `${statics.name} has no simulated static field ${name}`);
            if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only set its own fields");
            // A static is its declaring class's: Harvester.count, where Unit declares it, is Unit's
            this.needs.static(found.owner, 2);
            if (found.field === this.classes.matchResult) this.classes.matchResultSet = true;
            return { kind: "plain", code: `purr${found.owner.name}Statics.${found.field.purr}`, type: found.field.type };
        }
        if (localPose(name) && this.ownReceiver(object)) {
            this.requireTransform({ k: "entity", of: this.owner }, object);
            this.needs.transform = 2;
            return { kind: "plain", code: `purrTransform.${name}`, type: name === "localRotation" ? QUAT : VEC3 };
        }
        // Component parameter write: body.impulse = ..., crate.hp -= 10
        if (ts.isIdentifier(object)) {
            const local = this.find(object.text);
            if (local?.componentParam) {
                if (local.componentParam.kind === "animator") {
                    if (name === "speed" || name === "applyRootMotion") {
                        this.classes.usesAnimator = true;
                        this.needs.param(local.componentParam.tsName, 2);
                        return { kind: "plain", code: `${local.purr}.${name}`, type: name === "speed" ? FLOAT : BOOL };
                    }
                    throw this.refuse("PTS0002", node.name, `PurrAnimator.${name} is read-only in simulated code. Only speed and applyRootMotion can be set.`);
                }
                if (local.componentParam.part && local.type.k === "physicsComp") {
                    return this.partTarget(node, local.type.dim, local.type.name, this.partOf(local));
                }
                if (local.componentParam.kind === "physics" && local.type.k === "physicsComp") {
                    if (local.type.name === "CharacterController" && (name === "isGrounded" || name === "velocity" || name === "collisionFlags")) {
                        throw this.refuse("PTS0002", node.name,
                            `Physics3D.CharacterController.${name} is read-only. Use move or simpleMove.`);
                    }
                    const spec = physicsComponentSpec(local.type.dim, local.type.name);
                    const field = spec?.fields[name];
                    if (!field) {
                        throw this.refuse("PTS0002", node.name,
                            noPhysicsMember(local.type.dim, local.type.name, "field", name));
                    }
                    if (field.read) throw this.leftByStep(node, local.type.dim, local.type.name);
                    if (field.target === "self") {
                        this.needs.param(local.componentParam.tsName, 2);
                        return { kind: "plain", code: `${local.purr}.${field.purr}`, type: field.type, ...(field.not ? { not: true } : {}) };
                    }
                    if (field.target === "capsule") {
                        if (this.capsuleParamName) {
                            this.needs.param(this.capsuleParamName, 2);
                            return { kind: "plain", code: `${this.purrName(this.capsuleParamName)}.${field.purr}`, type: field.type };
                        }
                        this.needs.capsule = 2;
                        return { kind: "plain", code: `purrCapsule.${field.purr}`, type: field.type };
                    }
                    this.needs.world = 2;
                    return {
                        kind: "edit",
                        component: field.target === "filter" ? `${PACKAGE}CollisionFilter` : `${PACKAGE}BodySettings`,
                        entity: this.self(),
                        field: field.purr,
                        type: field.type,
                        ...(field.asLong ? { asLong: true } : {}),
                    };
                }
                if (local.componentParam.kind === "simulated" && local.type.k === "entity" && local.type.of) {
                    const cls = local.type.of;
                    if (name === "position" || name === "rotation") {
                        return this.selfPoseTarget(name, this.method.isStatic ? cls : this.owner);
                    }
                    const { field, owner } = this.instanceField(cls, name, node);
                    if (owner === cls) {
                        this.needs.param(local.componentParam.tsName, 2);
                        return { kind: "plain", code: `${local.purr}.${field.purr}`, type: field.type };
                    }
                    this.needs.world = 2;
                    return { kind: "edit", component: owner.name, entity: this.self(), field: field.purr, type: field.type };
                }
            }
        }
        // Chained write on a defineEntity handle's slot: crate.body.velocity = ..., crate.crate.hp = ...
        if (ts.isPropertyAccessExpression(object)) {
            const baseExpr = object.expression;
            const slotKey = object.name.text;
            const baseVal = this.tryDefinedExpr(baseExpr);
            if (baseVal) {
                const ent = baseVal.ent;
                const slot = ent.slots.find(s => s.key === slotKey);
                if (!slot) throw this.refuse("PTS0002", object.name, `${ent.name} has no component ${slotKey}`);
                this.needs.world = 2;
                if (isNavSlot(slot)) {
                    // (its members are navAssignment's)
                    throw this.refuse("PTS0002", node, `Can't set a field of ${object.getText()}.${name}. Assign a whole new value.`);
                }
                if (slot.kind === "animator") {
                    if (name === "speed" || name === "applyRootMotion") {
                        this.classes.usesAnimator = true;
                        return { kind: "edit", component: "Animator.Animated", entity: baseVal.code, field: name, type: name === "speed" ? FLOAT : BOOL };
                    }
                    throw this.refuse("PTS0002", node.name, `PurrAnimator.${name} is read-only in simulated code`);
                }
                if (slot.kind === "simulated") {
                    const { field, owner } = this.instanceField(slot.cls, name, node);
                    return { kind: "edit", component: owner.name, entity: baseVal.code, field: field.purr, type: field.type };
                }
                if (slot.tsName === "CharacterController" && (name === "isGrounded" || name === "velocity" || name === "collisionFlags")) {
                    throw this.refuse("PTS0002", node.name,
                        `Physics3D.CharacterController.${name} is read-only. Use move or simpleMove.`);
                }
                if (slot.part?.kept) return this.partTarget(node, slot.dim, slot.tsName, `purrWorld.Get<${slot.part.kept}>(${baseVal.code}).of`);
                const spec = physicsComponentSpec(slot.dim, slot.tsName);
                const field = spec?.fields[name];
                if (!field) throw this.refuse("PTS0002", node.name, noPhysicsMember(slot.dim, slot.tsName, "field", name));
                if (field.read) throw this.leftByStep(node, slot.dim, slot.tsName);
                return {
                    kind: "edit",
                    component: field.target === "self" ? PACKAGE + slot.purr
                        : field.target === "capsule" ? `${PACKAGE}Capsule`
                        : field.target === "filter" ? `${PACKAGE}CollisionFilter` : `${PACKAGE}BodySettings`,
                    entity: baseVal.code,
                    field: field.purr,
                    type: field.type,
                    ...(field.asLong ? { asLong: true } : {}),
                    ...(field.not ? { not: true } : {}),
                };
            }
        }
        if (object.kind === ts.SyntaxKind.ThisKeyword) {
            const cls = this.method.owner;
            if (this.isInput) {
                const field = cls.fields.find(f => f.name === name);
                if (!field) throw this.refuse("PTS0002", node.name, `${cls.name} has no field ${name}`);
                return { kind: "plain", code: field.purr, type: field.type };
            }
            if (name === "position" || name === "rotation") {
                return this.selfPoseTarget(name);
            }
            const { field, owner } = this.instanceField(cls, name, node);
            this.need(owner, 2);
            return { kind: "plain", code: `${this.componentName(owner)}.${field.purr}`, type: field.type };
        }
        const entity = this.receiver(object);
        if (localPose(name) && (entity.type.k === "entity" || entity.type.k === "defined")) {
            this.requireTransform(entity.type, object);
            this.needs.world = 2;
            return { kind: "edit", component: "Transform", entity: entity.code, field: name,
                     type: name === "localRotation" ? QUAT : VEC3 };
        }
        if (entity.type.k === "defined") {
            const ent = entity.type.of;
            this.needs.world = 2;
            if (name === "position" || name === "rotation") {
                if (ent.hasBody && ent.physics === 3) {
                    return { kind: "edit", component: `${PACKAGE}Body`, entity: entity.code, field: name, type: name === "position" ? VEC3 : QUAT };
                }
                if (!ent.hasBody) {
                    return { kind: "edit", component: "Transform", entity: entity.code,
                             field: name === "position" ? (this.classes.parenting ? "position" : "localPosition") : "localRotation", type: name === "position" ? VEC3 : QUAT };
                }
                throw this.refuse("PTS0002", node.name, `Set this on the Body: ${object.getText()}.body.position or ${object.getText()}.body.angle`);
            }
            throw this.refuse("PTS0002", node.name, `${name} is a component of ${ent.name}. Set its fields, like ${object.getText()}.${name}.field = ...`);
        }
        if (entity.type.k === "navMesh") {
            if (name === "vertices") return { kind: "plain", code: `${entity.code}.vertices`, type: { k: "list", of: VEC3 } };
            if (name === "indices") return { kind: "plain", code: `${entity.code}.indices`, type: { k: "list", of: INT } };
            if (name === "areas") return { kind: "plain", code: `${entity.code}.areas`, type: { k: "list", of: INT } };
            if (name === "costs") return { kind: "plain", code: `${entity.code}.costs`, type: { k: "list", of: FLOAT } };
        }
        if (entity.type.k === "geoMesh") {
            if (name === "vertices") return { kind: "plain", code: `${entity.code}.vertices`, type: { k: "list", of: VEC3 } };
            if (name === "normals") return { kind: "plain", code: `${entity.code}.normals`, type: { k: "list", of: VEC3 } };
            if (name === "uvs") return { kind: "plain", code: `${entity.code}.uvs`, type: { k: "list", of: VEC2 } };
            if (name === "indices") return { kind: "plain", code: `${entity.code}.indices`, type: { k: "list", of: INT } };
        }
        if (entity.type.k === "physicsComp") {
            const of = object.getText();
            throw this.refuse("PTS0002", node, `${of} is a copy here, so setting its ${name} would change nothing. ` + (this.method.params.some(p => p.name === of)
                ? `Return the value from ${this.method.name}, and set ${name} in the @simulate or @on method that asks for the ${spoken(entity.type).replace(/^an? /, "")} as a parameter.`
                : `Set it on the entity's own, like car.body.${name} = ...`));
        }
        if (entity.type.k === "linkData") {
            throw this.refuse("PTS0002", node, `${node.getText()} is read-only: it's what the agent is told of the link. Set it on the link itself, the PurrNavMeshLink of the entity in ${object.getText()}.owner.`);
        }
        if (entity.type.k === "linkSettings") {
            throw this.refuse("PTS0002", node, `Can't set one of a link's settings here. Assign them whole: ${object.getText()} = { ...${object.getText()}, ${name}: ... }.`);
        }
        if (entity.type.k !== "entity") {
            throw this.refuse("PTS0002", node, `Can't set a field of ${object.getText()} (${spoken(entity.type)}). Assign a whole new value.`);
        }
        const of = entity.type.of ?? this.narrowedAny(object);
        if (!of && (name === "position" || name === "rotation")) {
            this.needs.world = 2;
            const type = name === "position" ? VEC3 : QUAT, field = name === "rotation" ? "localRotation" : this.classes.parenting ? "position" : "localPosition";
            return { kind: "edit", component: "Transform", entity: entity.code, field, type, ...(this.classes.physics ? { set: this.anyPose(name, "Set") } : {}) };
        }
        if (!of) {
            throw this.refuse("PTS0002", node, `Can't set a field of ${object.getText()} (${spoken(entity.type)}). Narrow it with instanceof first.`);
        }
        this.needs.world = 2;
        if (name === "position" || name === "rotation") {
            if (this.classes.bodyOnSome(of)) return this.eitherPose(name, entity.code);
            if (this.classes.bodyDimFor(of) === 3) {
                return { kind: "edit", component: `${PACKAGE}Body`, entity: entity.code, field: name, type: name === "position" ? VEC3 : QUAT };
            }
            if (this.classes.bodyDimFor(of) === 2) {
                return { kind: "edit", component: `${PACKAGE}Body`, entity: entity.code, ...name === "position" ? { field: name, type: VEC3, flat: "place" as const } : { field: "angle", type: QUAT, flat: "angle" as const } };
            }
            return { kind: "edit", component: "Transform", entity: entity.code,
                     field: name === "position" ? (this.classes.parenting ? "position" : "localPosition") : "localRotation", type: name === "position" ? VEC3 : QUAT };
        }
        const { field, owner } = this.instanceField(this.narrowed(object, of), name, node);
        return { kind: "edit", component: owner.name, entity: entity.type.of ? this.cast(entity.code, entity.type.of, owner) : `Entity<${owner.name}>(${entity.code})`,
                 field: field.purr, type: field.type };
    }

    /** `cell.x`, `this.cells[i].x`, `mesh.from.seed` as what an assignment changes: a field of the struct `object` is. */
    private structTarget(node: ts.PropertyAccessExpression, object: ts.Expression, struct: SimStruct): Target {
        const name = node.name.text;
        this.ownObject(node, object, struct);
        const base = this.target(object);
        const field = base.type.k === "struct" ? base.type.of.fields.find(f => f.name === name) : undefined;
        if (!field) {
            if (struct.broken) throw new Refused(); // Said where the struct is declared
            const method = struct.plain && this.classes.plainMethod(node.name);
            if (method && ts.isGetAccessor(method.node)) throw this.refuse("PTS0002", node, `${node.getText()} is a getter, which gives the match a copy. Change the field itself.`);
            throw this.refuse("PTS0002", node.name, `${struct.said} has no field ${name}. It has ${struct.fields.map(f => f.name).join(", ")}.`);
        }
        const runs = struct.plain ? this.classes.plainRuns(node.name) : undefined;
        if (runs?.cases.length && runs.fields.length) throw this.refuse("PTS0002", node.name, `${name} has no setter. Add set ${name}(v).`); // (In some of its classes)
        const within = base.element ? { element: "in" as const } : {};
        return base.kind === "plain" ? { ...base, code: `${base.code}.${name}`, type: field.type, in: undefined, ...within }
            : { ...base, field: `${base.field}.${name}`, type: field.type, ...within };
    }

    /** Refuses a change of a struct's field, or a plain class's method that changes it, where `object` is a copy the match made. */
    private ownObject(node: ts.PropertyAccessExpression, object: ts.Expression, struct: SimStruct): void {
        if (saysCopies) {
            this.givesBack(object);
            return;
        }
        const name = node.name.text, found = ts.isCallExpression(object) && this.classes.heldAt(object) === object;
        if ((ts.isCallExpression(object) || ts.isNewExpression(object)) && !found) {
            throw this.refuse("PTS0002", node, struct.plain ? `${object.getText()} is a copy the match made of ${articled(struct.said)}, so ${name} would change nothing it keeps. ` +
                `Keep it in a variable first: const item = ${object.getText()};`
                : `${object.getText()} is a copy of ${articled(struct.said)}, so changing its ${name} changes nothing. Keep it in a variable: const item = ${object.getText()}; item.${name} = ...;`);
        }
        this.ownRoot(node, object, struct, name);
    }

    /** ...of a list, a Map or a Set in another: `copy[0]!.push(1)` of `const copy = [...this.rows]`. */
    private inOwn(node: ts.Node, of: ts.Expression): void {
        const place = skipOuter(of);
        if (!ts.isIdentifier(place)) this.ownRoot(node, place, undefined);
    }

    /** ...where what `object` is in is a parameter's, or a list whose objects another has too. `name`: what of it is changed, where the line says. */
    private ownRoot(node: ts.Node, object: ts.Expression, struct: SimStruct | undefined, name = "a field"): void {
        const root = this.rootLocal(object);
        if (!root) return;
        const { local, at } = root;
        if (local.given && ["struct", "list", "map", "set"].includes(valueOf(local.type).k)) {
            const way = node.getStart() === at.getStart() ? node.getText().slice(at.text.length) : "", called = ts.isCallExpression(node.parent) && node.parent.expression === node;
            throw this.refuse("PTS0002", node, `${at.text} is a copy here, so this change would be lost. ` +
                `Change it where it's kept, like this.${valueOf(local.type).k === "struct" ? "items[i]" : at.text}${way}${called ? "(...)" : ""}.`);
        }
        if (local.shares) {
            if (local.had) throw this.refuse("PTS0002", node, local.had);
            if (!struct && ts.isIdentifier(node) && node !== at) {
                throw this.refuse("PTS0002", node, `${node.text} is one of ${local.shares}'s own in TypeScript, and a copy in ${object.getText()}, so changing it here wouldn't change ${local.shares}. ` +
                    `Loop over ${local.shares} itself, and ask inside: for (const ${node.text} of ${local.shares}) if (...) { ... }`);
            }
            throw this.refuse("PTS0002", node, `${object.getText()} is ${local.shares}'s own ${struct?.said ?? "list"} in TypeScript and a copy in the match, so changing ` +
                `it wouldn't change ${local.shares}. Change it there${!struct || struct.plain ? "" : `, or put a copy back: const item = { ...${object.getText()} }; item.${name === "a field" ? struct.fields[0]?.name ?? "field" : name} = ...;`}`);
        }
    }

    /** The variable that what `e` is in is: `low` of `low[0]!.at`. Null for what a field has. */
    private rootLocal(e: ts.Expression): { readonly at: ts.Identifier; readonly local: Local } | null {
        for (let at = skipOuter(e); ;) {
            if (ts.isIdentifier(at)) {
                const local = this.find(at.text);
                return local && !local.target ? { at, local } : null;
            }
            if (ts.isPropertyAccessExpression(at) && this.classes.isReference(at.expression)) return null;
            if (ts.isPropertyAccessExpression(at) || ts.isElementAccessExpression(at)) at = skipOuter(at.expression);
            else if (ts.isCallExpression(at) && this.classes.heldAt(at) === at) at = skipOuter((at.expression as ts.PropertyAccessExpression).expression);
            else return null;
        }
    }

    private readonly places = new Map<ts.Node, Kept>();

    /**
     * Where the match keeps the object that `e` gives (Classes.heldAt), which stays that one: what finds it is worked out on
     * a line before, where it could be another later (`this.cells[this.at]`, `this.bag.find(...)`).
     */
    private keepPlace(e: ts.Expression): Kept {
        e = skipOuter(e);
        while (ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) e = skipOuter(e.expression);
        if (ts.isCallExpression(e)) return this.foundPlace(e);
        if (pickedBy(e)) return this.pickedPlace(e as ts.ElementAccessExpression);
        this.holdStill(e);
        const value = this.asItIs(e), element = this.elementOf(e), there = value.optional && this.isNone(value, false).code;
        return { code: there ? found(value).code : value.code, target: this.target(e), ...(there ? { there } : {}), ...(element ? { element } : {}) };
    }

    /** `this.bag.find(...)` or `this.byId.get(id)` as the place it finds. */
    private foundPlace(node: ts.CallExpression): Kept {
        const known = this.places.get(node);
        if (known) return known;
        const { expression: on, name } = node.expression as ts.PropertyAccessExpression;
        this.holdStill(on);
        const list = this.receiver(on), target = this.target(on), n = ++this.temps;
        let index: string, there: string, type: PType, guard: string | undefined;
        if (name.text === "find") {
            if (list.type.k !== "list") throw this.refuse("PTS0002", on, `${spoken(list.type)} isn't a list`);
            type = list.type.of;
            this.ahead(`int purrAt${n} = ${this.listFunction(list, "findIndex", node).code};`);
            index = `purrAt${n}`;
            there = `purrAt${n} >= 0`;
        } else {
            if (list.type.k !== "map") throw this.refuse("PTS0002", on, `${spoken(list.type)} isn't a Map`);
            type = list.type.value;
            index = this.keptKey(node.arguments[0]!, list.type.key);
            guard = there = `${list.code}.Has(${index})`;
        }
        const code = `${list.code}[${index}]`, more = { type, element: "is" as const, ...(guard ? { guard } : {}) };
        const kept: Kept = { code, there, element: on, ...(name.text === "find" ? { at: index } : {}), target: target.kind === "plain" ? { ...target, code: `${target.code}[${index}]`, ...more } : { ...target, field: `${target.field}[${index}]`, ...more } };
        this.places.set(node, kept);
        this.done.set(node, { code, type });
        return kept;
    }

    /** The place of what `[...this.ps].sort(...)[0]` picks (pickedBy): which one of the list's it is is worked out on a line before. */
    private pickedPlace(place: ts.ElementAccessExpression): Kept {
        const known = this.places.get(place);
        if (known) return known;
        const on = place.expression, by = pickedBy(place)!;
        this.holdStill(on);
        const list = this.receiver(on), target = this.target(on);
        if (list.type.k !== "list") throw this.refuse("PTS0002", on, `${spoken(list.type)} isn't a list`);
        const at = this.placeBy(by, target.kind === "plain" ? { ...list, code: target.code } : list, on), more = { type: list.type.of, element: "is" as const };
        const kept: Kept = { code: `${target.kind === "plain" ? target.code : list.code}[${at}]`, there: `${at} >= 0`, element: on, at, target: target.kind === "plain" ? { ...target, code: `${target.code}[${at}]`, ...more } : { ...target, field: `${target.field}[${at}]`, ...more } };
        this.places.set(place, kept);
        return kept;
    }

    /** The variable with which one of `list`, which is what `on` has, `by` picks (listPicked), worked out on the lines before. Under 0 where it picks none. */
    private placeBy(by: ts.Expression, list: Value, on: ts.Expression, picks?: Picks): string {
        const from = ts.isElementAccessExpression(by) ? by.expression : ((by as ts.CallExpression).expression as ts.PropertyAccessExpression).expression;
        const places = this.placesPicked(picks ?? pickOf(from) ?? { of: on, steps: [] }, list, on), { of: type } = list.type as PType & { k: "list" }, whole = this.whole.list(on), at = `purrAt${++this.temps}`;
        const inIt = (place: string) => `${/^\d+$/.test(place) ? "" : `${place} >= 0 && `}${place} < ${places}.count ? ${places}[${place}] : -1`;
        if (ts.isElementAccessExpression(by)) {
            let place = this.index(by.argumentExpression);
            if (!/^\w+$/.test(place)) {
                this.ahead(`int purrPlace${this.temps} = ${place};`);
                place = `purrPlace${this.temps}`;
            }
            this.ahead(`int ${at} = ${inIt(place)};`);
            return at;
        }
        const call = by as ts.CallExpression, { text } = (call.expression as ts.PropertyAccessExpression).name, item = { type, rounded: whole, list: list.code };
        this.effects?.wrote(call);
        if (text === "pop" || text === "shift") this.ahead(`int ${at} = ${places}.count > 0 ? ${places}[${text === "pop" ? `${places}.count - 1` : "0"}] : -1;`);
        else if (text === "find") {
            this.ahead(`int purrPlace${at.slice(6)} = ${places}.FindIndex${this.listBlock(this.args(call, 1)[0]!, text, [{ ...item, given: true }], e => this.condition(e).code)};`);
            this.ahead(`int ${at} = ${inIt(`purrPlace${at.slice(6)}`)};`);
        } else {
            const [f, start] = this.args(call, [1, 2]), first = start && this.placeOf(start, list);
            this.ahead(`int ${at} = ${places}.${first ? "Fold<int>" : "Reduce"}${this.listBlock(f!, text, [{ ...item, given: true, ...(start && this.absentToo(start) ? { none: true } : {}) }, { ...item, given: true }], e => this.placeOf(e, list), first ?? "")};`);
        }
        return at;
    }

    /** Which one of `list`, which `e` gives one of, that is: `e` is given to a variable that keeps the place of what it has (NamedPlace.gets). Under 0 where it gives none. */
    private placeOf(e: ts.Expression, list: Value): string {
        e = bare(orNothing(e));
        if (isNothing(e)) return "-1";
        if (ts.isConditionalExpression(e)) return `(${this.condition(e.condition).code} ? ${this.placeOf(e.whenTrue, list)} : ${this.placeOf(e.whenFalse, list)})`;
        if (ts.isBinaryExpression(e)) {
            const first = this.placeOf(e.left, list);
            return `(${first} >= 0 ? ${first} : ${this.placeOf(e.right, list)})`;
        }
        if (ts.isIdentifier(e)) {
            const known = this.indexes.get(this.ctx.helpers.naming.madeBy(e) ?? this.checker.getSymbolAtLocation(e)!.valueDeclaration!);
            if (!known) throw new Refused(); // (What is wrong with it was said where it's made)
            return known.at;
        }
        if (!ts.isElementAccessExpression(e) || pickOf(e.expression)) {
            const held = this.classes.pickAt(e);
            return this.keepPlace(held).at!;
        }
        return this.inListAt(this.index(e.argumentExpression), list);
    }

    /** `at`, or -1 where `list` has none there. */
    private inListAt(at: string, list: Value): string {
        if (!/^\w+$/.test(at)) {
            const n = ++this.temps;
            this.ahead(`int purrPlace${n} = ${at};`);
            at = `purrPlace${n}`;
        }
        return `(${/^\d+$/.test(at) ? "" : `${at} >= 0 && `}${at} < ${list.code}.count ? ${at} : -1)`;
    }

    /** The key `key` of a Map, of the type `type`, worked out on a line before where it may be another later. */
    private keptKey(key: ts.Expression, type: PType): string {
        const code = this.typed(key, type);
        if (this.done.has(key) || this.stays(key)) return code;
        const kept = `purrKey${++this.temps}`;
        this.ahead(`${purrType(type)} ${kept} = ${code};`);
        this.done.set(key, { code: kept, type });
        return kept;
    }

    /** `this.byId.get(id)`: what a Map has. */
    private isGotten(e: ts.Expression): e is ts.CallExpression & { readonly expression: ts.PropertyAccessExpression } {
        return ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "get" && e.arguments.length === 1 && this.isMap(e.expression.expression);
    }

    /** Works out on a line before what `e` finds its place by, where it may be another later: its indexes and keys, the entity it's of. */
    private holdStill(e: ts.Expression): void {
        const at = skipOuter(e);
        if (ts.isElementAccessExpression(at)) {
            const index = at.argumentExpression;
            this.holdStill(at.expression); // (What it's in comes first)
            if (this.done.has(index) || this.stays(index)) return;
            const kept = `purrAt${++this.temps}`, type = this.ctx.helpers.wholes.tables.keyAt(at) ?? INT;
            this.ahead(`${purrType(type)} ${kept} = ${this.typed(index, type)};`);
            this.done.set(index, { code: kept, type });
        } else if (ts.isPropertyAccessExpression(at)) {
            const on = skipOuter(at.expression);
            if (!this.classes.isReference(on)) return this.holdStill(on);
            if (this.stays(on) || this.done.has(on)) return;
            const value = this.expression(on), kept = `purrOf${++this.temps}`;
            this.ahead(`var ${kept} = ${value.code};`);
            for (let of: ts.Expression = at.expression; ; of = (of as ts.NonNullExpression).expression) {
                this.done.set(of, { ...value, code: kept, strength: undefined });
                if (of === on) return;
            }
        } else if (this.isGotten(at)) {
            this.holdStill(at.expression.expression);
            const map = this.receiver(at.expression.expression).type;
            if (map.k === "map") this.keptKey(at.arguments[0]!, map.key);
        } else if (ts.isCallExpression(at) && this.classes.heldAt(at) === at) this.foundPlace(at);
    }

    /** Whether what `e` gives is the same for as long as this method can name it: a constant, `this`, a const. */
    private stays(e: ts.Expression): boolean {
        const at = skipOuter(e);
        if (isConstant(this.classes, at) || at.kind === ts.SyntaxKind.ThisKeyword || this.staticsAt(at)) return true;
        const made = ts.isIdentifier(at) ? this.checker.getSymbolAtLocation(at)?.valueDeclaration : undefined;
        if (ts.isIdentifier(at) && at.text === "Math" && !this.find("Math")) return true;
        return !!made && (ts.isParameter(made) || ts.isBindingElement(made) || ts.isVariableDeclaration(made) && !!(ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const));
    }

    /** Whether `e` is the same number, text or truth whatever runs before it's read: `2`, a parameter, a const. */
    private keepsValue(e: ts.Expression): boolean {
        return this.stays(e) && isAll(this.checker.getTypeAtLocation(e), ts.TypeFlags.NumberLike | ts.TypeFlags.StringLike | ts.TypeFlags.BooleanLike);
    }

    /** A line before the statement being written. */
    private ahead(code: string): void {
        this.out.line(this.line!.indent, code, this.line!.node);
    }

    /** The list or the Map that what `e` is is in, itself or in one of its elements. */
    private elementOf(e: ts.Expression): ts.Expression | undefined {
        for (let at = skipOuter(e); ;) {
            if (ts.isIdentifier(at)) return this.find(at.text)?.element;
            if (ts.isElementAccessExpression(at)) return at.expression;
            if (ts.isCallExpression(at) && this.classes.heldAt(at) === at) return (at.expression as ts.PropertyAccessExpression).expression;
            if (!ts.isPropertyAccessExpression(at) || this.classes.isReference(at.expression)) return undefined;
            at = skipOuter(at.expression);
        }
    }

    /** Whether a change of what `place` is of is written as a change of the caller's own: only where the Purr says each copy (PURR_SAY_COPIES). */
    private givesBack(place: ts.Expression): boolean {
        if (!saysCopies) return false;
        let root = skipOuter(place);
        while (ts.isElementAccessExpression(root) || ts.isPropertyAccessExpression(root)) root = skipOuter(root.expression);
        const symbol = ts.isIdentifier(root) ? this.checker.getSymbolAtLocation(root) : undefined;
        const param = symbol && this.method.params.find(p => ["list", "map", "set", "struct"].includes(p.type.k) && this.checker.getSymbolAtLocation(p.node.name) === symbol);
        if (param && !this.taken.has(param.name)) this.handedBack.add(param.name); // (One of its own is a name for the same object)
        return !!param;
    }

    /**
     * `const slot = this.bag.find(...)`, which names an object that a place keeps (Names). False where the match's variable is
     * a copy, which is written as any other.
     */
    private nameObject(name: ts.Identifier, indent: number, node: ts.Node): boolean {
        const named = this.named(name);
        if (!named) return false;
        const plan = this.ctx.helpers.naming.plan(name), found = this.lookedUp(name);
        if (plan.how === "copy" && !found) return false;
        const type = this.checker.getTypeAtLocation(name), struct = this.classes.structOfType(type);
        const one = struct?.said ?? (this.checker.isArrayType(this.checker.getNonNullableType(type)) ? "list" : "collection");
        if (plan.how === "renamed") {
            const key = /^(.*)\.get\((.*)\)$/s.exec(named.of.getText());
            throw this.refuse("PTS0002", plan.use, `${name.text} names one ${one} and then another (line ${lineOf(plan.by)}), and this line changes the one it names, which the match can't follow. ` +
                (key ? `Put one there first, and name it after: if (!${key[1]}.has(${key[2]})) ${key[1]}.set(${key[2]}, ...); const ${name.text} = ${named.of.getText()}!;` : `Keep its place in the list in a variable instead, and change it there: let at = 0; ... list[at]!${plan.use.getText().slice(name.text.length)};`));
        }
        if (plan.how === "moved") throw this.movedOn(name.text, one, named.of, plan.by, plan.use);
        if (named.gets) return this.nameGiven(name, named, plan, indent, node);
        const changes = this.ctx.helpers.naming.changes(name);
        if (!changes && plan.how === "place" && this.rootLocal(named.of)?.local.given) {
            // const items = bag.items; of a parameter's, which only reads it: a copy only where it has to be looked for
            if (callsIn(named.of)) return false;
            this.holdStill(named.of);
            const value = this.asItIs(named.of);
            if (value.optional || value.missing) return false;
            this.checkName(name.text, name);
            this.scopes[this.scopes.length - 1]!.set(name.text, { purr: value.code, type: value.type, given: true, ...(value.rounded ? { rounded: true } : {}) });
            this.because(node, ANOTHER_NAME);
            return true;
        }
        // (const best = sorted[0]!; that only reads the list is right for as long as nothing changes what `sorted` is of)
        if (!struct && !changes && this.rootLocal(named.of)?.local.shares) this.unchangedFrom(name, this.holdersOf(named.of), blockOf(name));
        else if (!struct || changes) this.ownRoot(named.of, named.of, struct);
        const kept = this.keepPlace(named.of), optional = !!kept.there && (this.absentToo(name) || this.asksOf(name)) && (noneIn(type) ?? true), { target: { type: of } } = kept;
        const whole = this.staysWhole(name, of, named.of);
        if (plan.how === "own" || plan.how === "copy") {
            const purr = this.declare(name.text, of, name, whole, false, undefined, optional);
            if (optional) {
                const scope = this.scopes[this.scopes.length - 1]!;
                // (Asked of what was found, whatever the place has by then)
                const there = /^\w+ >= 0$/.test(kept.there!) ? kept.there! : `purrThere${++this.temps}`;
                if (there !== kept.there) this.ahead(`bool ${there} = ${kept.there};`);
                scope.set(name.text, { ...scope.get(name.text)!, there });
            }
            this.out.line(indent, `${plan.how === "own" ? "mut " : ""}${purrType(of)} ${purr} = ${kept.code};`, node);
            return true;
        }
        this.checkName(name.text, name);
        this.takenBy(name, plan);
        const { guard, ...target } = kept.target;
        this.scopes[this.scopes.length - 1]!.set(name.text, {
            purr: kept.code, type: of, target: optional || !guard ? target as Target : kept.target, ...(whole ? { rounded: true } : {}),
            ...(kept.element ? { element: kept.element } : {}), ...(optional ? { optional, there: kept.there! } : {}),
        });
        this.because(node, ANOTHER_NAME);
        return true;
    }

    /** `let best = this.ps[0]!;`, which names one of a list's objects and then another (NamedPlace.gets), by a variable with the place of the one it has. */
    private nameGiven(name: ts.Identifier, named: NamedPlace, plan: Plan, indent: number, node: ts.Node): boolean {
        const { expression: on } = named.of as ts.ElementAccessExpression, { initializer } = name.parent as ts.VariableDeclaration, at = `purrAt${++this.temps}`;
        this.ownRoot(named.of, on, undefined);
        this.holdStill(on);
        const list = this.receiver(on), target = this.target(on);
        if (list.type.k !== "list") throw this.refuse("PTS0002", on, `${spoken(list.type)} isn't a list`);
        this.out.line(indent, `mut int ${at} = ${initializer ? this.placeOf(initializer, list) : "-1"};`, node);
        this.checkName(name.text, name);
        this.takenBy(name, plan);
        const { of: type } = list.type, code = `${target.kind === "plain" ? target.code : list.code}[${at}]`, more = { type, element: "is" as const };
        this.scopes[this.scopes.length - 1]!.set(name.text, {
            purr: code, type, element: on, at, target: target.kind === "plain" ? { ...target, code: `${target.code}[${at}]`, ...more } : { ...target, field: `${target.field}[${at}]`, ...more },
            ...(this.absentToo(name) || this.asksOf(name) ? { optional: noneIn(this.checker.getTypeAtLocation(name)) ?? "undefined", there: `${at} >= 0` } : {}),
        });
        this.indexes.set(name.parent, { at, there: `${at} >= 0` });
        return true;
    }

    /** Whether the list `name`, one of what `from` has, has whole numbers alone, and gets no other. */
    private staysWhole(name: ts.Identifier, type: PType, from: ts.Expression): boolean {
        return type.k === "list" && inmost(type).k === "float" && this.whole.list(from) && this.whole.isListKept(name);
    }

    /** The variables whose object a statement takes out of the place they name (`taken` of Names). */
    private readonly takings = new Map<ts.Statement, { readonly name: string; readonly scope: ReadonlyMap<string, Local> }[]>();
    /** The line that says where the loop over a copy of a list goes on, after one that takes the one it's at out of that. */
    private readonly stepsBack = new Map<ts.Statement, string>();

    private takenBy(name: ts.Identifier, plan: Plan): void {
        if (plan.how === "taken") for (const out of plan.out) this.takings.set(out, [...this.takings.get(out) ?? [], { name: name.text, scope: this.scopes[this.scopes.length - 1]! }]);
    }

    /** Gives the variable `name` its object on the line before one that takes that out of the place it named until then. */
    private takeOut(name: string, scope: ReadonlyMap<string, Local>): void {
        const inner = this.scopes.slice(this.scopes.indexOf(scope as Map<string, Local>) + 1).find(s => s.has(name));
        if (inner && !inner.get(name)!.taken) throw this.twice(name, this.line!.node); // (Another variable has the name here)
        const { purr: place, type, optional, there } = this.find(name)!, purr = `purrTaken${++this.temps}`;
        let had = there;
        if (had && !/^\w+ >= 0$/.test(had)) {
            had = `purrThere${this.temps}`;
            this.ahead(`bool ${had} = ${there};`);
        }
        this.ahead(`mut ${purrType(type)} ${purr} = ${place};`);
        this.scopes[this.scopes.length - 1]!.set(name, { purr, type, taken: true, ...(optional ? { optional } : {}), ...(had ? { there: had } : {}) });
    }

    /** Where in their lists the objects are that a line looks up by a variable (Names.sought), by the variable. */
    private readonly indexes = new Map<ts.Node, { readonly at: string; readonly there: string }>();

    /** Keeps where in its list the object is that `name` names, for the lines that look it up: `this.bag.indexOf(slot)`. True where that is what a `find` gives. */
    private lookedUp(name: ts.Identifier): boolean {
        const sought = this.ctx.helpers.naming.looksUp(name) ?? this.ctx.helpers.naming.givesPlace(name);
        if (!sought || this.classes.named(name)!.gets) return false;
        if (ts.isCallExpression(sought.of) || pickedBy(sought.of)) {
            const { at, there } = this.keepPlace(sought.of);
            this.indexes.set(sought.made, { at: at!, there: there! });
            return true;
        }
        this.holdStill(sought.of);
        const { expression: on, argumentExpression } = sought.of as ts.ElementAccessExpression, index = this.index(argumentExpression);
        if (this.ctx.helpers.naming.looksUp(name) || !this.absentToo(name) && !this.asksOf(name)) this.indexes.set(sought.made, { at: index, there: "true" });
        else {
            const at = `purrAt${++this.temps}`;
            this.ahead(`int ${at} = ${this.inListAt(index, this.receiver(on))};`);
            this.indexes.set(sought.made, { at, there: `${at} >= 0` });
        }
        return false;
    }

    /** `p !== best` of two of one list's objects (Names.same), by where each is there. Null for any other two. */
    private samePlace(node: ts.BinaryExpression, equal: boolean): Value | null {
        const two = this.ctx.helpers.naming.same(node);
        if (!two) return null;
        const nones = [node.left, node.right].map(e => noneIn(this.checker.getTypeAtLocation(e)));
        if (nones[0] && nones[1] && (nones[0] !== nones[1] || nones[0] === "either")) return null; // (null is never undefined)
        const at = two.map(({ list, made, index }) => made ? this.indexes.get(made)?.at : this.inListAt(this.index(index!), this.receiver(list)));
        return at[0] && at[1] ? beside({ code: at[0], type: INT }, equal ? "==" : "!=", at[1]) : null;
    }

    /** What a variable that names an object is refused with where its place may have another before it's last used. */
    private movedOn(name: string, one: string, place: ts.Expression, by: ts.Node, use: ts.Node): Refused {
        const list = this.elementOf(place)?.getText() ?? place.getText(), e = skipOuter(place), whole = !this.classes.structAt(use);
        const again = whole && (ts.isIdentifier(e) || ts.isPropertyAccessExpression(e)) ? `name ${place.getText()} again after it` : `look in ${list} again after it`;
        return this.refuse("PTS0002", use, `${name} is the ${one} in ${list} itself in TypeScript, and line ${lineOf(by)} ${ts.isAwaitExpression(by) ? "waits, while which other code may move it or take it out" : "may move it or take it out"}, ` +
            `so the match can't tell which one this line means. Do this before line ${lineOf(by)}, or ${again}.`);
    }

    /** Refuses `this.bag.pop()` where a variable has a copy of what it gives, and reads that once it was changed (Havings.changedSince). */
    private notHadStill(out: ts.CallExpression): void {
        const list = (out.expression as ts.PropertyAccessExpression).expression, kept = this.ctx.helpers.naming.holders({ of: list, each: false })[0]?.kept;
        const had = kept && this.ctx.helpers.having.changedSince(out, kept);
        if (!had) return;
        const said = this.classes.structOfType(this.checker.getTypeAtLocation(out))?.said ?? "object";
        throw this.refuse("PTS0002", had.use, `${had.name.name} may ${had.copied ? "have" : "be"} a copy of the ${said} that ${out.getText()} gives. Use ${had.to ? had.to.name : "what that gives"} instead.`);
    }

    private ownReceiver(object: ts.Expression): boolean {
        return !this.isInput && (object.kind === ts.SyntaxKind.ThisKeyword && !this.method.isStatic && !this.plain
            || ts.isIdentifier(object) && this.find(object.text)?.componentParam?.kind === "simulated");
    }

    private requireTransform(type: PType, node: ts.Node): void {
        if (type.k !== "entity" && type.k !== "defined") {
            throw this.refuse("PTS0002", node, "A parent must be a simulated entity or null");
        }
        if (type.k === "defined" ? type.of.hasBody : type.of && this.classes.noParentFor(type.of)) {
            throw this.refuse("PTS0012", node, "An entity with a physics Body can't have a parent or local coordinates. Use one without a Body.");
        }
    }

    private parentArgument(node: ts.Expression): string {
        if (this.ownReceiver(skipOuter(node))) {
            this.requireTransform({ k: "entity", of: this.owner }, node);
            return this.self();
        }
        const up = this.expression(node);
        this.requireTransform(up.type, node);
        // Where TypeScript has it be null, that is a parent to give too, none: purrc is told it was thought of (Maybe)
        return up.code !== "default" && this.absentToo(node) ? `Maybe(${up.code})` : up.code;
    }

    /** Whether TypeScript has `node` be null or undefined here: `this.target`, and not `this.target!` or one it narrowed */
    private absentToo(node: ts.Expression): boolean {
        const type = this.checker.getTypeAtLocation(node), absent = ts.TypeFlags.Undefined | ts.TypeFlags.Null;
        return (type.flags & absent) !== 0 || (type.isUnion() && type.types.some(t => (t.flags & absent) !== 0));
    }

    private hierarchyRead(entity: Value, name: string, node: ts.Node, own: boolean): Value {
        this.requireTransform(entity.type, node);
        if (!own || name === "parent") this.needs.world = Math.max(this.needs.world, 1) as Access;
        if (name === "parent") return { code: `purrWorld.Parent(${entity.code})`, type: { k: "entity", of: null } };
        if (own) this.needs.transform = Math.max(this.needs.transform, 1) as Access;
        const transform = own ? "purrTransform" : `purrWorld.Get<Transform>(${entity.code})`;
        return { code: `${transform}.${name}`, type: name === "localRotation" ? QUAT : VEC3 };
    }

    // Like PCS0589, check later statements of the same block, up to a wait.
    private checkLocalWrites(call: ts.CallExpression, child: ts.Expression, parent: ts.Expression): void {
        const line = call.parent;
        if (!ts.isExpressionStatement(line) || !ts.isBlock(line.parent)) return;
        const visit = (n: ts.Node): boolean => {
            if (ts.isFunctionLike(n)) return false;
            if (ts.isAwaitExpression(n)) return true;
            if (ts.isBinaryExpression(n) && isAssignment(n.operatorToken.kind) && ts.isPropertyAccessExpression(n.left)
                && localPose(n.left.name.text) && skipOuter(n.left.expression).getText() === child.getText()) {
                throw this.refuse("PTS0011", call, `setParent recomputes ${n.left.getText()} at the end of the tick. To set it yourself, use ` +
                        `${child.getText()}.setParent(${parent.getText()}, false).`);
            }
            return n.forEachChild(visit) ?? false;
        };
        for (const next of line.parent.statements) if (next.pos >= line.end && visit(next)) break;
    }

    // Purr stores localRotation. Compose the chain independently of non-uniform scale.
    private rotationChain(entity: string, includeSelf = false): string {
        this.needs.world = Math.max(this.needs.world, 1) as Access;
        this.customSupport.set("purrRotationChain", [
            "quaternion purrRotationChain(World world, Entity first)",
            "{",
            "    mut Entity up = first;",
            "    mut quaternion turn = quaternion.identity;",
            "    while (up != default)",
            "    {",
            "        turn = world.Get<Transform>(up).localRotation * turn;",
            "        up = world.Parent(up);",
            "    }",
            "    return turn;",
            "}",
        ]);
        if (!includeSelf) return `purrRotationChain(purrWorld, purrWorld.Parent(${entity}))`;
        // (A chain from nothing has no turn, as one from an entity under nothing: that this one is there is asked first)
        this.customSupport.set("purrRotationOf", [
            "quaternion purrRotationOf(World world, Entity entity)",
            "{",
            "    Expected(entity);",
            "    return purrRotationChain(world, entity);",
            "}",
        ]);
        return `purrRotationOf(purrWorld, ${entity})`;
    }

    private otherPose(entity: string, name: "position" | "rotation"): Value {
        if (name === "position") return { type: VEC3, code: this.classes.parenting
            ? `purrWorld.LocalToWorld(${entity}).c3.xyz` : `purrWorld.Get<Transform>(${entity}).localPosition` };
        const local = `purrWorld.Get<Transform>(${entity}).localRotation`;
        return { type: QUAT, code: this.classes.parenting ? this.rotationChain(entity, true) : local };
    }

    /**
     * The function that reads or sets the place of an entity of any class (`owner: Simulated`) in a game with physics:
     * its Body's where it has one, as a typed reference's is, else its Transform's.
     */
    private anyPose(name: "position" | "rotation", does: "Read" | "Set"): string {
        const flat = this.classes.physics === 2, parenting = this.classes.parenting;
        const type = name === "position" ? "float3" : "quaternion", fn = `purr${does}${name === "position" ? "Position" : "Rotation"}`;
        if (does === "Read") {
            const body = flat ? flatPose("body", name) : `body.${name}`;
            this.customSupport.set(fn, [
                `${type} ${fn}(World world, Entity entity)`,
                "{",
                "    Expected(entity);",
                `    if (world.TryGet<${PACKAGE}Body>(entity, out var body)) return ${body};`,
                `    return ${this.otherPose("entity", name).code.replaceAll("purrWorld", "world")};`,
                "}",
            ]);
            return fn;
        }
        const own = name === "position" ? "value" : parenting ? `(Math.Inverse(${this.rotationChain("entity").replaceAll("purrWorld", "world")}) * value)` : "value";
        this.customSupport.set(fn, [
            `void ${fn}(mut World world, Entity entity, ${type} value)`,
            "{",
            `    if (world.Has<${PACKAGE}Body>(entity))`,
            "    {",
            `        world.Edit<${PACKAGE}Body>(entity, body) { body.${flat && name === "rotation" ? `angle = ${this.bodyAngle()}(value)` : `${name} = ${flat ? "value.xy" : "value"}`}; }`,
            "        return;",
            "    }",
            ...(own === "value" ? [] : [`    quaternion own = ${own};`]),
            `    world.Edit<Transform>(entity, at) { at.${name === "rotation" ? "localRotation" : parenting ? "position" : "localPosition"} = ${own === "value" ? "value" : "own"}; }`,
            "}",
        ]);
        return fn;
    }

    /** The function that gives the angle of a 2D body turned as a quaternion says: C#'s UnityAngle2D. */
    private bodyAngle(): string {
        this.customSupport.set("purrBodyAngle", [
            "// A rotation's turn about z, in radians from -pi to pi, as the Box2D package reads a Transform's.",
            "float purrBodyAngle(quaternion rotation)",
            "{",
            "    var q = rotation.value;",
            "    var sign = q.w < 0 ? -1.0 : 1.0;",
            "    return 2 * Math.Atan2(q.z * sign, q.w * sign);",
            "}",
        ]);
        return "purrBodyAngle";
    }

    /** The place or the turn of an object, some of whose class have a body, to set. */
    private eitherPose(name: "position" | "rotation", entity: string): Target {
        this.needs.world = 2;
        return { kind: "edit", component: "Transform", entity, type: name === "position" ? VEC3 : QUAT,
                 field: name === "rotation" ? "localRotation" : this.classes.parenting ? "position" : "localPosition", set: this.anyPose(name, "Set") };
    }

    /** ...to read. */
    private eitherPoseRead(name: "position" | "rotation", entity: string): Value {
        this.needs.world = Math.max(this.needs.world, 1) as Access;
        return { code: `${this.anyPose(name, "Read")}(purrWorld, ${entity})`, type: name === "position" ? VEC3 : QUAT };
    }

    /** Pose target (`this.position` / `this.rotation`) on the current entity: Body when 3D physics-backed, else Transform. */
    private selfPoseTarget(name: "position" | "rotation", of = this.owner): Target {
        const type = name === "position" ? VEC3 : QUAT;
        if (!this.bodyParamName && this.classes.bodyOnSome(of)) return this.eitherPose(name, this.self());
        const isFlat = this.classes.bodyDimFor(of) === 2, flat = isFlat ? { flat: name === "rotation" ? "angle" as const : "place" as const } : {}, field = isFlat && name === "rotation" ? "angle" : name;
        if (this.bodyParamName && this.classes.physics) {
            this.needs.param(this.bodyParamName, 2);
            return { kind: "plain", code: `${this.purrName(this.bodyParamName)}.${field}`, type, ...flat };
        }
        if (this.classes.bodyDimFor(of)) {
            this.needs.body = 2;
            return { kind: "plain", code: `purrBody.${field}`, type, ...flat };
        }
        this.needs.transform = 2;
        return { kind: "plain", code: name === "rotation" ? "purrTransform.localRotation"
            : this.classes.parenting ? "purrTransform.position" : "purrTransform.localPosition", type };
    }

    /** Pose read (`this.position` / `this.rotation`) on the current entity: Body when physics-backed, else Transform. */
    private selfPoseRead(name: "position" | "rotation", of = this.owner): Value {
        const type = name === "position" ? VEC3 : QUAT;
        if (!this.bodyParamName && this.classes.bodyOnSome(of)) return this.eitherPoseRead(name, this.self());
        if (this.classes.bodyDimFor(of) === 2) {
            let body = "purrBody";
            if (this.bodyParamName) {
                this.needs.param(this.bodyParamName, 1);
                body = this.purrName(this.bodyParamName);
            } else this.needs.body = Math.max(this.needs.body, 1) as Access;
            return { code: flatPose(body, name), type };
        }
        if (this.bodyParamName && this.classes.physics === 3) {
            this.needs.param(this.bodyParamName, 1);
            return { code: `${this.purrName(this.bodyParamName)}.${name}`, type };
        }
        if (this.classes.bodyDimFor(of) === 3) {
            this.needs.body = Math.max(this.needs.body, 1) as Access;
            return { code: `purrBody.${name}`, type };
        }
        this.needs.transform = Math.max(this.needs.transform, 1) as Access;
        if (this.classes.parenting) return { type, code: name === "position" ? "purrTransform.position"
            : `(${this.rotationChain(this.self())} * purrTransform.localRotation)` };
        return { code: `purrTransform.local${name === "position" ? "Position" : "Rotation"}`, type };
    }

    /** Checks whether `expr` evaluates to a `defined` entity handle without throwing on non-defined targets. */
    private tryDefinedExpr(expr: ts.Expression): { code: string; ent: SimEntity } | null {
        const clean = skipOuter(expr);
        if (ts.isIdentifier(clean)) {
            const local = this.find(clean.text);
            if (local?.type.k === "defined") return { code: local.purr, ent: local.type.of };
        }
        return null;
    }

    /** Why a field a step leaves can't be set. */
    private leftByStep(node: ts.PropertyAccessExpression, dim: PhysicsDim, tsName: string): Error {
        return this.refuse("PTS0002", node.name, `Physics${dim}D.${tsName}.${node.name.text} is read-only: it's what the last step left.`);
    }

    // ---------------------------------------------------------------------------------------- colliders that are parts

    /** The entity of the collider a parameter asks for by its name: kept by this entity's component, or handed to a function. */
    private partOf(local: Local): string {
        this.needs.param(local.componentParam!.tsName, 1);
        return this.form === "entry" ? `${local.purr}.of` : local.purr;
    }

    /** `lid.size = ...`, `crate.lid.size = ...`: a field of a second collider of a kind, on its own entity. */
    private partTarget(node: ts.PropertyAccessExpression, dim: PhysicsDim, tsName: string, part: string): Target {
        const spec = physicsComponentSpec(dim, tsName)!;
        const field = spec.fields[node.name.text];
        if (!field) throw this.refuse("PTS0002", node.name, `Physics${dim}D.${tsName} has no field ${node.name.text}`);
        this.needs.world = 2;
        return { kind: "edit", component: PACKAGE + spec.purr, entity: part, field: field.purr, type: field.type, ...(field.not ? { not: true } : {}) };
    }

    /** Whether TypeScript has `node` as a wheel. */
    private isWheel(node: ts.Expression): boolean {
        if (this.classes.physics !== 3) return false;
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(node));
        return ownName(this.checker, type.getSymbol()) === "Physics3D.WheelCollider";
    }

    /** A wheel's Wheel, to read. */
    private wheelRead(wheel: Value): string {
        this.needs.world = Math.max(this.needs.world, 1) as Access;
        return `purrWorld.Get<${WHEEL_COMPONENT}>(${wheel.code})`;
    }

    private wheelMember(name: string, node: ts.PropertyAccessExpression): WheelMember {
        const member = Object.hasOwn(WHEEL_MEMBERS, name) ? WHEEL_MEMBERS[name] : undefined;
        if (member) return member;
        if (Object.hasOwn(WHEEL_REFUSED, name)) throw this.refuse("PTS0002", node.name, `Physics3D.WheelCollider.${name} ${WHEEL_REFUSED[name]}`);
        throw this.refuse("PTS0002", node.name, WHEEL_METHODS.includes(name) ? `${name} is a method. Call it: ${node.getText()}()`
            : `Physics3D.WheelCollider has no field ${name}. It has ${Object.keys(WHEEL_MEMBERS).join(", ")}.`);
    }

    /** The type of a wheel's member: a curve's and a spring's is a struct of the match's, by TypeScript's own type of it. */
    private wheelType(member: WheelMember, node: ts.Expression): PType {
        if (typeof member.type !== "string") return member.type;
        return { k: "struct", of: this.classes.structAt(node)! };
    }

    /** `wheel.rpm`, `car.frontLeft.steerAngle`: read of the wheel, as the last step and the code before left it. */
    private wheelProperty(wheel: Value, node: ts.PropertyAccessExpression): Value {
        const member = this.wheelMember(node.name.text, node);
        if (member.type === "spring") this.support.add("purrWheelSpring");
        return { code: member.read(this.wheelRead(wheel)), type: this.wheelType(member, node) };
    }

    /**
     * `wheel.motorTorque = 300`, `wheel.steerAngle += turn`, `wheel.sidewaysFriction.stiffness = 2`: set in an Edit of the
     * wheel, held to what Unity holds it to. False for what is no wheel's.
     */
    private wheelAssignment(left: ts.Expression, operator: string, right: ts.Expression, node: ts.Node, indent: number): boolean {
        if (!ts.isPropertyAccessExpression(left)) return false;
        let access = left;
        let inner: string | null = null;
        if (!this.isWheel(skipOuter(access.expression))) {
            // A field of its friction curve or its spring, set where it is
            const outer = skipOuter(access.expression);
            if (!ts.isPropertyAccessExpression(outer) || !this.isWheel(skipOuter(outer.expression))) return false;
            inner = access.name.text;
            access = outer;
        }
        const name = access.name.text;
        const of = this.wheelMember(name, access);
        const whole = this.wheelType(of, access);
        let type = whole;
        let member = of;
        if (inner !== null) {
            if (whole.k !== "struct") {
                throw this.refuse("PTS0002", node, `Can't set a field of ${access.getText()} (${spoken(whole)}). Assign a whole new value.`);
            }
            const field = whole.of.fields.find(f => f.name === inner);
            if (!field) {
                throw this.refuse("PTS0002", left.name, `${whole.of.said} has no field ${inner}. It has ${whole.of.fields.map(f => f.name).join(", ")}.`);
            }
            const place = `${of.field}.${inner}`;
            type = field.type;
            member = of.type === "spring" ? SPRING_FIELDS[inner]! : { type, field: place, read: w => `${w}.${place}`, hold: v => v };
        }
        if (!member.hold && !member.set) {
            throw this.refuse("PTS0002", access.name, name === "rpm"
                ? "Physics3D.WheelCollider.rpm is read-only. Set rotationSpeed, in degrees a second: 6 for each turn a minute."
                : `Physics3D.WheelCollider.${name} is read-only: it's what the last step left.`);
        }
        const object = skipOuter(access.expression);
        const wheel = this.receiver(object);
        const value = this.expression(right, type);
        if (operator === "=") this.notShared(right, value, false, false);
        else if (!isNumber(type)) {
            throw this.refuse("PTS0002", node, `${operator} only works on numbers. For ${spoken(type)}, assign the result.`);
        }
        const n = ++this.temps, edit = `purrEdit${n}`;
        let given = operator === "=" ? this.coerce(value, type, right) : this.operand(value, type, right);
        if (!/^-?[\w.]+$/.test(given)) {
            // Worked out before the Edit, which has the wheel to itself
            this.out.line(indent, `${purrType(type)} purrValue${n} = ${given};`, node);
            given = `purrValue${n}`;
        }
        if (of.type === "spring" && inner === null) this.support.add("purrSetWheelSpring");
        const plain = !!member.hold && member.hold("purr") === "purr";
        const result = operator === "=" ? given : `${member.read(edit)} ${operator.slice(0, -1)} ${given}`;
        this.needs.world = 2;
        this.out.line(indent, this.edit(WHEEL_COMPONENT, wheel.code, edit), node);
        this.out.line(indent, "{", null);
        this.out.line(indent + 1, member.set ? `${member.set(edit, result)};`
            : plain ? `${edit}.${member.field!} ${operator} ${given};` : `${edit}.${member.field!} = ${member.hold!(result)};`, node);
        this.out.line(indent, "}", null);
        return true;
    }

    /** `wheel.groundHit()`, `wheel.worldPose()`, and what changes the wheel, which is a statement of its own. */
    private wheelMethod(wheel: Value, name: string, node: ts.CallExpression, callee: ts.PropertyAccessExpression): Value {
        if (WHEEL_CHANGES.has(name)) {
            if (this.statementCall !== node) {
                throw this.refuse("PTS0002", node, `${name} changes the wheel and gives nothing back, so call it on its own line: ${node.getText()};`);
            }
            const args = this.args(node, name === "configureVehicleSubsteps" ? 3 : 0).map((a, i) => this.typed(a, i ? INT : FLOAT));
            const edit = `purrEdit${++this.temps}`;
            this.needs.world = 2;
            this.edits.push(this.edit(WHEEL_COMPONENT, wheel.code, edit));
            return { code: `Box3D.${name === "resetSprungMasses" ? "ShareWeight" : "ConfigureWheels"}(${[edit, ...args].join(", ")})`, type: VOID };
        }
        if (name === "groundHit") {
            this.args(node, 0);
            this.needs.physics = Math.max(this.needs.physics, 1) as Access;
            this.support.add("purrGroundHit3D");
            return { code: `purrGroundHit3D(purrPhysics, ${this.wheelRead(wheel)})`, type: { k: "rayHit", dim: 3, wheel: true } };
        }
        if (name === "worldPose") {
            this.args(node, 0);
            this.support.add("purrWheelPose");
            return { code: `purrWheelPose(${this.wheelRead(wheel)}, ${this.wheelBody(wheel)})`,
                     type: { k: "struct", of: this.classes.structAt(node)! } };
        }
        throw this.refuse("PTS0002", callee.name, `Physics3D.WheelCollider has no method ${name}. It has ${WHEEL_METHODS.map(m => `${m}()`).join(", ")}.`);
    }

    /** The Body a wheel holds up: this entity's own, the one it was reached through, or the one it's a part of. */
    private wheelBody(wheel: Value): string {
        if (wheel.own) return this.ownBody();
        this.needs.world = Math.max(this.needs.world, 1) as Access;
        return `purrWorld.Get<${PACKAGE}Body>(${wheel.ownerEntity ?? `purrWorld.Get<${PACKAGE}Part>(${wheel.code}).of`})`;
    }

    /** This entity's Body, to read. */
    private ownBody(): string {
        if (this.bodyParamName) {
            this.needs.param(this.bodyParamName, 1);
            return this.purrName(this.bodyParamName);
        }
        if (!this.method.isStatic && this.classes.bodyDimFor(this.owner) !== null) {
            this.needs.body = Math.max(this.needs.body, 1) as Access;
            return "purrBody";
        }
        this.needs.world = Math.max(this.needs.world, 1) as Access;
        return `purrWorld.Get<${PACKAGE}Body>(${this.self()})`;
    }

    // ------------------------------------------------------------------------------------------------------ agents, obstacles and links

    /** Whether TypeScript has `node` as an agent, an obstacle or a link, and which. */
    private navOf(node: ts.Expression): NavKind | undefined {
        if (!this.classes.usesNav.size) return undefined;
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(node));
        return navNamed(ownName(this.checker, type.getSymbol()));
    }

    private navMember(kind: NavKind, name: string, node: ts.PropertyAccessExpression): NavMember {
        const part = NAV_PARTS[kind], member = Object.hasOwn(part.members, name) ? part.members[name] : undefined;
        if (member) return member;
        if (Object.hasOwn(part.refused, name)) throw this.refuse("PTS0002", node.name, `${part.name}.${name} ${part.refused[name]}`);
        throw this.refuse("PTS0002", node.name, Object.hasOwn(part.methods, name) ? `${name} is a method. Call it: ${node.getText()}(${part.methods[name]!.takes?.[0] ?? ""})`
            : `${part.name} has no field ${name}. It has ${Object.keys(part.members).join(", ")}.`);
    }

    private navReadOnly(kind: NavKind, name: string, node: ts.Node): Refused {
        const { name: said, members } = NAV_PARTS[kind], why = members[name]!.why;
        return this.refuse("PTS0002", node, `${said}.${name} is read-only.${why ? ` ${why}` : ""}`);
    }

    /** What asks or changes the agent, the obstacle or the link of the entity `code` names, in a function of its own. */
    private navFunction(kind: NavKind, name: string, text: string, gives: PType, changes: boolean, takes?: readonly [string, PType], reads = false): string {
        const [fn, lines] = navReferenced(kind, name, text, gives, changes, takes, reads);
        this.customSupport.set(fn, lines);
        this.needs.world = Math.max(this.needs.world, changes ? 2 : 1) as Access;
        return fn;
    }

    /** `agent.speed`, `dog.agent.remainingDistance`: read of this entity's own, which the method has in hand (`Local`), or another's. */
    private navProperty(kind: NavKind, of: Local | Value, node: ts.PropertyAccessExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        const name = node.name.text, member = this.navMember(kind, name, node);
        const text = member.read ?? `{0}.${member.field}`;
        const read = (code: string): Value => member.opposite ? not({ code, type: BOOL }) : { code, type: member.type };
        if (member.support) this.support.add(member.support);
        if ("purr" in of) {
            if (text.includes("{0}")) this.needs.param(of.componentParam!.tsName, 1);
            return read(navText(text, of.purr, text.includes("{1}") ? this.self() : ""));
        }
        if (text.includes("{1}")) return read(`${this.navFunction(kind, name, text, member.type, false)}(purrWorld, ${of.code})`);
        if (text.includes("{0}")) this.needs.world = Math.max(this.needs.world, 1) as Access;
        return read(navText(text, `purrWorld.Get<${NAV_PARTS[kind].component}>(${of.code})`, ""));
    }

    /** Whether every value `given` can have is known here and in `member`'s range. One that's known and isn't is refused, and so is a size of nothing. */
    private navKnown(kind: NavKind, name: string, member: NavMember, given: ts.Expression): boolean {
        if (!member.range && !member.large) return true;
        const value = this.unwrapConst(given);
        if (ts.isConditionalExpression(value)) {
            const yes = this.navKnown(kind, name, member, value.whenTrue);
            return this.navKnown(kind, name, member, value.whenFalse) && yes;
        }
        if (!member.range) {
            if (this.isNothing(value)) {
                throw this.refuse("PTS0002", given, `${NAV_PARTS[kind].name}.${name} is ${value.getText()}, so it's in nobody's way. Give it one above 0` +
                    `${member.type.k === "vec3" ? " each way" : ""}, or turn it off with enabled.`);
            }
            return true;
        }
        const known = this.classes.enumNumber(value) ?? this.constNumber(value);
        if (known === null) return false;
        const { least, most, said } = member.range;
        if (known < least || known > most) {
            throw this.refuse("PTS0002", given, `${NAV_PARTS[kind].name}.${name} goes ${said}, and this is ${known}. Use ${known < least ? least : most}.`);
        }
        return true;
    }

    /** Whether a size is known to be none: a number that isn't above 0, or a Vec3 that's 0 some way. */
    private isNothing(value: ts.Expression): boolean {
        if (value.getText() === "Vec3.zero") return true;
        if (!ts.isNewExpression(value) || value.expression.getText() !== "Vec3") return (this.constNumber(value) ?? 1) <= 0;
        return [0, 1, 2].some(i => { const side = value.arguments?.[i]; return !side || this.constNumber(side) === 0; });
    }

    /** What sets a member that's a field, at `place`: kept in its range where it isn't `known` to be. */
    private navField(member: NavMember, place: string, operator: string, given: string, known: boolean): string {
        if (!member.range || member.range.asGiven || known) return `${place} ${operator} ${given};`;
        return `${place} = ${navHeld(member, operator === "=" ? given : `${place} ${operator.slice(0, -1)} (${given})`)};`;
    }

    /** `agent.speed = 5`, `dog.agent.destination = home`, `door.obstacle.enabled = false`, `link.activated = open`. False for what is of none of them. */
    private navAssignment(left: ts.Expression, operator: string, right: ts.Expression, node: ts.Node, indent: number): boolean {
        if (!ts.isPropertyAccessExpression(left)) return false;
        const object = skipOuter(left.expression);
        const kind = this.navOf(object);
        if (!kind) return false;
        const local = ts.isIdentifier(object) ? this.find(object.text) : undefined;
        const own = local?.componentParam?.kind === kind ? local : undefined;
        const name = left.name.text, member = this.navMember(kind, name, left), { component } = NAV_PARTS[kind];
        if (!member.field && !member.set) throw this.navReadOnly(kind, name, left.name);
        if (kind === "obstacle" && name === "carving") this.classes.setsCarving = true;
        if (kind === "link") this.classes.setsLink.add(name);
        const other = own ? null : this.receiver(object);
        const value = this.expression(right, member.type);
        if (operator !== "=" && !isNumber(member.type)) {
            throw this.refuse("PTS0002", node, `${operator} only works on numbers. For ${spoken(member.type)}, assign the result.`);
        }
        let whole = operator === "=" ? this.coerce(value, member.type, right) : this.changeBy(left, operator, right, member.type, value, node);
        if (member.opposite) whole = turned(whole);
        const change = operator.slice(0, -1), known = operator === "=" && this.navKnown(kind, name, member, right);
        if (own) this.needs.param(own.componentParam!.tsName, 2);
        if (own && member.field) {
            this.out.line(indent, this.navField(member, `${own.purr}.${member.field}`, operator, whole, known), node);
            return true;
        }
        if (own) {
            const given = change ? `${navText(member.read!, own.purr, this.self())} ${change} (${whole})` : whole;
            this.out.line(indent, `${navText(member.set!, own.purr, this.self(), given)};`, node);
            return true;
        }
        if (member.set) {
            const given = change ? `${navText(member.read!, `purrWorld.Get<${component}>(${other!.code})`, "")} ${change} (${whole})` : whole;
            const fn = this.navFunction(kind, `set_${name}`, member.set, VOID, true, ["to", member.type]);
            this.out.line(indent, `${fn}(purrWorld, ${other!.code}, ${given});`, node);
            return true;
        }
        // Worked out before the Edit, which has the component to itself
        const n = ++this.temps;
        let given = whole;
        if (!/^-?[\w.]+$/.test(given)) {
            this.out.line(indent, `${purrType(member.type)} purrValue${n} = ${given};`, node);
            given = `purrValue${n}`;
        }
        this.needs.world = 2;
        this.out.line(indent, this.edit(component, other!.code, `purrEdit${n}`), node);
        this.out.line(indent, "{", null);
        this.out.line(indent + 1, this.navField(member, `purrEdit${n}.${member.field}`, operator, given, known), node);
        this.out.line(indent, "}", null);
        return true;
    }

    /** `agent.setDestination(goal)`, `dog.agent.warp(home)`. */
    private navMethod(kind: NavKind, of: Local | Value, name: string, node: ts.CallExpression, callee: ts.PropertyAccessExpression): Value {
        const { name: said, members, methods, refused } = NAV_PARTS[kind];
        const method = Object.hasOwn(methods, name) ? methods[name] : undefined;
        if (!method) {
            throw this.refuse("PTS0002", callee.name, Object.hasOwn(refused, name) ? `${said}.${name} ${refused[name]}`
                : Object.hasOwn(members, name) ? `${said}.${name} is no method. Read it: ${callee.getText()}`
                : `${said} has no method ${name}. ${Object.keys(methods).length ? `It has ${Object.keys(methods).join(", ")}.` : `Set its fields: ${Object.keys(members).filter(m => !members[m]!.why).join(", ")}.`}`);
        }
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        const [given] = this.args(node, method.takes ? 1 : 0).map(a => this.typed(a, method.takes![1]));
        if ("purr" in of) {
            this.needs.param(of.componentParam!.tsName, method.reads ? 1 : 2);
            return { code: navText(method.call, of.purr, method.call.includes("{1}") ? this.self() : "", given), type: method.gives };
        }
        const fn = this.navFunction(kind, name, method.call, method.gives, true, method.takes, method.reads);
        return { code: `${fn}(${["purrWorld", of.code, ...given === undefined ? [] : [given]].join(", ")})`, type: method.gives };
    }

    /**
     * A new obstacle, `Navigation.Obstacle { ... }`: what its options say, and `over` them what a spawn's do. Its size is said one
     * way, and one that says no shape is round where that is by a radius, and else a box.
     */
    private obstacleMade(options: ReadonlyMap<string, ts.Expression>, over: ReadonlyMap<string, ts.Expression> = new Map()): string {
        const { component, members } = NAV_PARTS.obstacle;
        const merged = new Map([...options, ...over]), sizes = new Map<keyof typeof OBSTACLE_SIZES, ts.Expression>();
        for (const given of [options, over]) {
            const twice = given.has("size") ? given.get("radius") ?? given.get("height") : undefined;
            if (twice) throw this.refuse("PTS0002", twice, "This obstacle is given its size twice. Give it size for a box, or radius and height for a round one.");
            if (given.has("size")) sizes.clear(); // All of what it was
            for (const by of ["size", "radius", "height"] as const) if (given.has(by)) sizes.set(by, given.get(by)!);
        }
        const fields: string[] = [];
        if (!merged.has("shape") && (over.has("size") || over.has("radius") ? over : options).has("radius")) fields.push("shape = Navigation.ObstacleShape.Round");
        for (const [name, expr] of merged) {
            const { type, field } = this.navOption("obstacle", name, expr);
            if (field) fields.push(`${field} = ${this.typed(expr, type)}`);
        }
        let made = fields.length ? `${component} { ${fields.join(", ")} }` : component;
        for (const [name, expr] of sizes) {
            const [fn] = OBSTACLE_SIZES[name];
            this.support.add(fn);
            this.navKnown("obstacle", name, members[name]!, expr);
            made = `${fn}(${componentValue(made)}, ${this.typed(expr, members[name]!.type)})`;
        }
        return made;
    }

    /** The member that a new obstacle or link is given by the option `name`. */
    private navOption(kind: NavKind, name: string, expr: ts.Expression): NavMember {
        const { name: said, members, options, refused } = NAV_PARTS[kind];
        if (options.includes(name)) {
            const member = members[name]!, value = namesNone(member.type) || !noneIn(this.checker.getTypeAtLocation(expr)) ? null : this.expression(expr, member.type);
            if (value?.optional || value?.missing) {
                throw this.refuse("PTS0002", expr, `${expr.getText()} can be ${noneOf(value) === "undefined" ? "undefined" : "null"}. Say what ${name} is then, like ${expr.getText()} ?? ${member.type.k === "vec3" ? "Vec3.zero" : member.type.k === "bool" ? "true" : "1"}.`);
            }
            return member;
        }
        if (Object.hasOwn(members, name)) throw this.navReadOnly(kind, name, expr);
        throw this.refuse("PTS0002", expr, Object.hasOwn(refused, name) ? `${said}.${name} ${refused[name]}` : `${said} has no option ${name}. It has ${options.join(", ")}.`);
    }

    /** What a new link is like, `Navigation.LinkInfo { ... }`. `later`: it's one of defineEntity's, whose ends the game's code may set after it's spawned. */
    private linkMade({ options: merged, whole }: NavSettings, given: ts.Node, later = false): string {
        const said = [...merged].map(([name, expr]) => {
            const member = this.navOption("link", name, expr);
            this.navKnown("link", name, member, expr);
            return { name, expr, member };
        });
        if (whole) {
            if (!said.length) return whole;
            const [fn, lines] = linkFrom(said);
            this.customSupport.set(fn, lines);
            return `${fn}(${[whole, ...said.map(({ expr, member }) => this.typed(expr, member.type))].join(", ")})`;
        }
        const fields = said.filter(({ member }) => member.field).map(({ expr, member }) => {
            const value = this.typed(expr, member.type);
            return `${member.field!.replace("info.", "")} = ${member.opposite ? turned(value) : value}`;
        });
        const area = merged.get("area"), cost = merged.get("costModifier");
        const wrong = (at: ts.Node, why: string, unless: readonly string[]) => {
            if (!later) throw this.refuse("PTS0004", at, why);
            this.classes.linkAsks.set(at, { why, unless });
        };
        for (const [point, transform, does] of LINK_ENDS) {
            const at = merged.get(point), other = merged.get(transform);
            if (!at || at.parent.parent !== other?.parent.parent) continue; // (A spawn's own goes before what defineEntity has, or a const)
            const type = this.checker.getTypeAtLocation(other);
            if (type === this.checker.getNonNullableType(type)) wrong(at, `${point} does nothing here: the link ${does} at the ${transform}. Remove one of the two.`, [transform]);
        }
        const place = (name: string) => merged.has(name) ? this.constVec3(merged.get(name)!)?.join() : "0,0,0";
        if (!merged.has("startTransform") && !merged.has("endTransform") && place("startPoint") !== undefined && place("startPoint") === place("endPoint")) {
            wrong(merged.get("endPoint") ?? merged.get("startPoint") ?? given, merged.has("startPoint") || merged.has("endPoint")
                ? "This link begins where it leads, so it's no way to anywhere. Give it a startPoint and an endPoint in two places."
                : "This link has no ends, so it's no way to anywhere. Give it an endPoint, in its entity's own space, like endPoint: new Vec3(0, 0, 3), and a startPoint where it doesn't begin at the entity.",
            ["startPoint", "endPoint", "startTransform", "endTransform"]);
        }
        const knownArea = area ? this.constNumber(area) : 0, knownCost = cost ? this.constNumber(cost) : -1;
        if (knownArea !== null && knownCost !== null) return linkInfo(fields, knownArea, knownCost < 0 ? undefined : this.typed(cost!, FLOAT));
        this.support.add("purrLinkWith");
        return `purrLinkWith(${linkInfo(fields)}, ${area ? this.typed(area, INT) : "0"}, ${cost ? this.typed(cost, FLOAT) : "-1.0"})`;
    }

    /** Notes the settings that are only a hole's, of an obstacle that nothing says cuts one: they do nothing unless the game turns `carving` on somewhere. */
    private carvingAsked(options: ReadonlyMap<string, ts.Expression>): void {
        for (const name of CARVING_OPTIONS) if (options.has(name)) this.classes.carvingAsks.set(options.get(name)!, name);
    }

    /** The settings `given` writes out, as `Navigation.setObstacle` and `Navigation.setLinks` take them: there, in a const at the top of a file, or in a `new PurrNavMeshObstacle`. Null for any other. */
    private settingsOf(kind: NavKind, given: ts.Expression): NavSettings | null {
        const into: NavSettings = { options: new Map() };
        return this.settingsRead(kind, given, into) ? into : null;
    }

    private settingsRead(kind: NavKind, given: ts.Expression, into: NavSettings): boolean {
        const value = skipOuter(given), made = this.newNav(value) === kind, from = made ? (value as ts.NewExpression).arguments?.[0] : value;
        if (made) this.effects?.wrote(value); // Its settings are read here, each held to account by itself
        if (!from) return true;
        const named = skipOuter(from), object = ts.isIdentifier(named) && this.find(named.text) ? undefined : this.classes.constantObject(from);
        if (!object && made) this.settingsWhole(kind, from, into);
        if (!object) return made;
        for (const p of object.properties) {
            if (ts.isSpreadAssignment(p)) {
                if (!this.settingsRead(kind, p.expression, into)) this.settingsWhole(kind, p.expression, into);
            } else if ((ts.isPropertyAssignment(p) || ts.isShorthandPropertyAssignment(p)) && ts.isIdentifier(p.name)) into.options.set(p.name.text, ts.isPropertyAssignment(p) ? p.initializer : p.name);
            else throw this.refuse("PTS0002", p, `Name each setting of the ${kind}, like ${{ agent: "speed: 5", obstacle: "radius: 0.5", link: "width: 2" }[kind]}`);
        }
        return true;
    }

    /** A link's settings the code keeps, `this.jump`: each of them, over what's said before. */
    private settingsWhole(kind: NavKind, node: ts.Expression, into: NavSettings): void {
        const value = kind === "link" ? this.expression(node, LINK_SETTINGS) : null;
        if (value?.type.k !== "linkSettings" && value?.type.k !== "link") throw this.settingsUnread(kind, node);
        into.options.clear();
        into.whole = this.coerce(value, LINK_SETTINGS, node);
    }

    /** Whether `node` makes an obstacle or a link, whose settings are a value: `new PurrNavMeshObstacle({ ... })`. */
    private isNewSettings(node: ts.Expression): node is ts.NewExpression {
        const made = this.newNav(node);
        return made === "obstacle" || made === "link";
    }

    /** Which of them `node` makes: `new PurrNavMeshLink({ ... })`. */
    private newNav(node: ts.Expression): NavKind | undefined {
        return ts.isNewExpression(node) ? navNamed(ownName(this.checker, this.checker.getSymbolAtLocation(node.expression))) : undefined;
    }

    private settingsUnread(kind: NavKind, node: ts.Node): Refused {
        const like = { agent: "{ speed: 5 }", obstacle: "{ size: new Vec3(2, 2, 0.3), carving: true }", link: "{ endPoint: new Vec3(0, 4, 1), width: 2 }" }[kind];
        return this.refuse("PTS0002", node, `Write the ${kind}'s settings here, like ${like}, or in a const at the top of a file.`);
    }

    /** The settings of an obstacle, a link or a list of links that a variable with no type starts from, where what's done with `name` asks for them. */
    private settingsNamed(name: ts.Identifier, init: ts.Expression): PType | null {
        const made = this.newNav(init);
        if (made) return made === "obstacle" ? OBSTACLE_SETTINGS : made === "link" ? LINK_SETTINGS : null;
        const written = (e: ts.Expression): boolean => ts.isConditionalExpression(e) ? written(skipOuter(e.whenTrue)) || written(skipOuter(e.whenFalse))
            : ts.isObjectLiteralExpression(e) || ts.isArrayLiteralExpression(e);
        if (!written(init)) return null;
        const symbol = this.checker.getSymbolAtLocation(name);
        const asked = (node: ts.Node): PType | undefined => ts.isIdentifier(node) && node !== name && node.text === name.text && this.checker.getSymbolAtLocation(node) === symbol
            ? this.classes.settingsAsked(this.checker.getContextualType(node)) ?? undefined : ts.forEachChild(node, asked);
        return asked(blockOf(name)) ?? null;
    }

    /** A new wheel, `Box3D.Wheel { ... }`: what defineEntity says of it, then what spawn does, a curve's or a spring's field by field. */
    private wheelComponent(ent: SimEntity, slot: PhysicsSlot, over: ReadonlyMap<string, ts.Expression> | undefined,
                           body: ReadonlyMap<string, ts.Expression>): string {
        const fields = new Map<string, string>();
        const nested = new Map<string, Map<string, string>>();
        const option = (name: string, expr: ts.Expression): void => {
            const member = Object.hasOwn(WHEEL_MEMBERS, name) ? WHEEL_MEMBERS[name] : undefined;
            if (!member || (!member.hold && !member.set)) {
                throw this.refuse("PTS0002", expr, Object.hasOwn(WHEEL_REFUSED, name) ? `Physics3D.WheelCollider.${name} ${WHEEL_REFUSED[name]}`
                    : `Physics3D.WheelCollider has no option ${name}. It has ${Object.keys(WHEEL_MEMBERS)
                        .filter(k => WHEEL_MEMBERS[k]!.hold || WHEEL_MEMBERS[k]!.set).join(", ")}.`);
            }
            if (typeof member.type === "string") return this.wheelValue(name, member.type, expr, nested);
            const code = this.renderPhysicsOption(expr, member.type);
            if (name === "sprungMass") {
                for (const field of ["ownSprungMass", "sprungMass"]) fields.set(field, `Math.Max(${code}, 0)`);
            } else fields.set(member.field!, member.hold!(code));
        };
        for (const [name, expr] of slot.options) if (name !== "mesh") option(name, expr); // The mesh is the page's
        for (const [name, expr] of over ?? []) {
            if (name === "mesh") {
                throw this.refuse("PTS0002", expr, `A spawn can't set ${slot.key}'s mesh: it's what the page shows, the same for every ${ent.name}. Set it in defineEntity.`);
            }
            option(name, expr);
        }
        // A wheel meets what its car's body does, but where it says otherwise itself: a body with no layer is on the first,
        // and Box3D's wheel with none on every one. Where code sets a body's, the wheel follows it (FiltersAsBody), but for
        // what it has of its own
        let own = 0;
        for (const [name, into, bit] of [["layer", "category", 8], ["mask", "mask", 16]] as const) {
            const expr = body.get(name);
            if (fields.has(into)) {
                own |= bit;
                continue;
            }
            if (expr) fields.set(into, this.renderPhysicsOption(expr, INT, true));
            else if (name === "layer") fields.set(into, "1");
        }
        if (own && this.classes.setsLayers) fields.set("asks", `${own}`);
        for (const [name, given] of nested) {
            if (name === "suspensionSpring") {
                for (const [k, v] of given) fields.set(SPRING_FIELDS[k]!.field!, SPRING_FIELDS[k]!.hold!(v));
            } else {
                fields.set(name, `Box3D.WheelFriction { ${Object.entries(FRICTION_DEFAULTS[name]!).map(([k, v]) => `${k} = ${given.get(k) ?? v}`).join(", ")} }`);
            }
        }
        return fields.size ? `${WHEEL_COMPONENT} { ${[...fields].map(([k, v]) => `${k} = ${v}`).join(", ")} }` : WHEEL_COMPONENT;
    }

    /** `sidewaysFriction: { stiffness: 1.5 }`: the fields it gives, over those given before. */
    private wheelValue(name: string, kind: "friction" | "spring", expr: ts.Expression, into: Map<string, Map<string, string>>): void {
        const known = kind === "spring" ? Object.keys(SPRING_FIELDS) : Object.keys(FRICTION_DEFAULTS[name]!);
        const given = into.get(name) ?? new Map<string, string>();
        into.set(name, given);
        const literal = this.classes.constantObject(expr);
        if (!literal) {
            // A whole one the code has, in a variable or a field: each of its fields
            const value = this.expression(expr);
            if (value.type.k !== "struct" || value.type.of.fields.map(f => f.name).join() !== known.join() || !/^[\w.]+$/.test(value.code)) {
                throw this.refuse("PTS0002", expr, `Give ${name} an object literal, like ${name}: { ${known.at(-1)}: 1 }`);
            }
            for (const k of known) given.set(k, `${value.code}.${k}`);
            return;
        }
        for (const p of literal.properties) {
            if (ts.isSpreadAssignment(p)) {
                this.wheelValue(name, kind, p.expression, into);
                continue;
            }
            if ((!ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) || !ts.isIdentifier(p.name)) {
                throw this.refuse("PTS0002", p, `Write each field of ${name} as field: value`);
            }
            if (!known.includes(p.name.text)) throw this.refuse("PTS0002", p.name, `${name} has no field ${p.name.text}. It has ${known.join(", ")}.`);
            given.set(p.name.text, this.typed(ts.isPropertyAssignment(p) ? p.initializer : p.name, FLOAT));
        }
    }

    /** A field of an entity of `cls`, and the class that declares it: its component holds it. */
    private instanceField(cls: SimClass, name: string, node: ts.Node) {
        const found = this.tree.field(name, cls);
        if (found) return found;
        if (this.tree.isLocal(name, cls)) {
            throw this.refuse("PTS0002", node, this.pagesOwn(cls, name) ?? `${cls.name}.${name} is @local. Use it in a @view method.`);
        }
        if (name === "owner" || name === "isOwner" || name === "alive") {
            throw this.refuse("PTS0002", node, name === "owner"
                ? "owner is read-only. Use giveOwnership(player), removeOwnership() or spawn({ owner })."
                : `${name} is read-only`);
        }
        if (this.classes.refusedField(cls, name)) throw new Refused();
        throw this.refuse("PTS0002", node, `${cls.name} has no simulated field ${name}`);
    }

    // ---------------------------------------------------------------------------------------------------- expressions

    /**
     * What an `if`, a loop, a `?:` or a `!` asks of a value, as TypeScript does: a reference is true where it names an
     * object, a whole number where it isn't 0, text where it has some. `a && b` of those is asked here alone: as a value
     * it is one of the two, not whether they are true.
     */
    private condition(node: ts.Expression): Value {
        const at = skipOuter(node);
        if (ts.isBinaryExpression(at) && (at.operatorToken.kind === ts.SyntaxKind.AmpersandAmpersandToken || at.operatorToken.kind === ts.SyntaxKind.BarBarToken)) {
            const both = joined(this.condition(at.left), at.operatorToken.getText() as Operator, this.condition(at.right), BOOL);
            return at === node ? both : { code: `(${both.code})`, type: BOOL };
        }
        return this.hasMethod(node) ?? this.truth(node, this.asItIs(node, BOOL), true);
    }

    /** Whether a value is what JavaScript takes for true (`names`), or that it isn't. */
    private truth(node: ts.Expression, value: Value, names: boolean): Value {
        if (value.missing) {
            // target?.hp: there is one, and it isn't 0. One that can't be asked twice gives zero where there is none
            const { value: found, tests, once } = value.missing;
            const is = this.truth(node, found, true);
            const all = once || !tests.length ? is : joined(allOf(tests), "&&", is, BOOL);
            return names ? all : not(all);
        }
        const op = names ? "!=" : "==";
        // A value or nothing (`if (p)`): whether it has one, where TypeScript's truth is that too
        if (value.optional && !["bool", "text"].includes(value.type.k) && !isNumber(value.type) && !isEnum(value.type)) return this.isNone(value, !names);
        if (!value.optional) {
            switch (value.type.k) {
            case "entity": return this.namesOne(node, value, names);
            case "int": return beside(value, op, "0");
            case "float": { // (NaN is as false as 0)
                this.support.add("purrTrue");
                const is: Value = { code: `purrTrue(${value.code})`, type: BOOL };
                return names ? is : not(is);
            }
            case "enum": case "navPathStatus": case "navAvoidance": case "navObstacleShape": case "behaviorStatus": return beside(counted(value), op, "0");
            case "text": return beside(value, op, "\"\"");
            case "struct": if (value.type.of.family) return this.isThere(value, value.type.of, names); break;
            case "rayHit": return beside({ code: `${held(value, STRENGTH["."])}.entity`, type: value.type }, op, "default");
            case "wheel": case "agent": case "obstacle": case "link": return beside(value, op, "default");
            case "bool": return names ? value : not(value);
            }
        }
        if (value.optional) {
            // 0, "" and false are as false as nothing is
            const zero = zeroOf(value.type), or = STRENGTH["??"];
            return this.truth(node, value.there ? { code: `(${value.there} ? ${value.code} : ${zero})`, type: value.type }
                : { code: `${held(value, or + 1)} ?? ${zero}`, type: value.type, strength: or }, names);
        }
        if (this.always(node, value.type)) return this.known(node, value, names); // A list, a vector, an object
        if (value.type.k === "player" || this.unsetSaid(node, value.type)) throw this.neverNone(node, value.type, "null", names ? "!==" : "===");
        throw this.refuse("PTS0002", node, `A condition must be a boolean, and this is ${spoken(value.type)}. Compare it, like x !== 0 or other !== null.`);
    }

    /** Whether `node` names a method its object has, `if (state.exit) state.exit();`: one always has its class's. Null where it names none. */
    private hasMethod(node: ts.Expression): Value | null {
        const at = skipOuter(node), symbol = ts.isPropertyAccessExpression(at) ? this.checker.getSymbolAtLocation(at.name) : undefined;
        if (!symbol || !(symbol.flags & ts.SymbolFlags.Method) || symbol.valueDeclaration?.getSourceFile().isDeclarationFile) return null;
        const { expression: of, name } = at as ts.PropertyAccessExpression, runs = this.classes.plainRuns(name);
        if (runs?.missing) {
            const on = this.expression(of);
            if (on.type.k === "struct" && on.type.of.family) return this.isKind(on, on.type.of, runs.cases.flatMap(c => c.kinds));
        }
        return symbol.flags & ts.SymbolFlags.Optional || !this.placed(of) ? null : { code: "true", type: BOOL };
    }

    /** Whether a value that may be missing is (`none`), or isn't. */
    private isNone(value: Value, none: boolean): Value {
        if (!value.there) return beside(value, none ? "==" : "!=", "null");
        const there: Value = { code: value.there, type: BOOL, strength: value.there.endsWith(">= 0") ? STRENGTH[">="] : STRENGTH["."] };
        return none ? not(there) : there;
    }

    /**
     * What `node` before a dot, a bracket or a call is, its code tight enough for one: `(near ? a : b).hp`. The
     * parentheses TypeScript has there were for its own reading, and are put again where Purr's needs them.
     */
    private receiver(node: ts.Expression): Value {
        if (asksBefore(node)) {
            const at = skipOuter(node);
            if (ts.isElementAccessExpression(at) && !this.steadily(at) && !this.mayNotRun(at) && this.first(at)) this.holdStill(at); // this.rows[this.next()]?.length
            this.ask(node);
        }
        let value = this.expression(node);
        if (value.missing) throw this.mayBeUndefined(node);
        if (value.optional && asksBefore(node)) value = found(value); // `this.path?.length`: the chain asks whether there is one (chained)
        if (value.optional && (value.type.k === "entity" || value.type.k === "defined")) { // `this.byId.get(3)!.hp -= 1`, where skipOuter took the ! off
            let at: ts.Node = node.parent;
            while (ts.isParenthesizedExpression(at)) at = at.parent;
            if (ts.isNonNullExpression(at)) return this.receiver(at);
        }
        return value.strength === undefined ? value : { ...value, code: held(value, STRENGTH["."]), strength: undefined };
    }

    /** `target?.armed` where a value is taken: a bool that is false where there is no target, a reference that names none. Any other keeps that there is none only in a variable (`named`). */
    private settled(value: Value, node: ts.Node, named = false): Value {
        if (!value.missing) return value;
        const { type, missing: { value: of, tests, once } } = value;
        if (type.k === "bool" && !named || type.k === "entity") return { ...value, missing: undefined };
        if (!named || !orNone(type, "undefined")) throw this.mayBeUndefined(node);
        if (once) throw this.inConstFirst(once); // const hp = target?.hp
        return { code: `(${allOf(tests).code} ? ${of.code} : null)`, type, optional: noneOf(value) };
    }

    /** What a chain that may find nothing is refused with, where the match needs what it gives. */
    private mayBeUndefined(node: ts.Node): Refused {
        const chain = skipOuter(node as ts.Expression), family = this.familyIn(chain);
        return this.refuse("PTS0002", node, `This is undefined where there is no ${family ?? "object to read"}. Give what it is then, ${node.getText()} ?? ..., or check for null first.`);
    }

    /** ...what `node` is, where it's a list, a Map or a Set: `this.rows.get(1)!` is one that is there. */
    private beforeDot(node: ts.Expression): Value {
        const object = skipOuter(node);
        while (ts.isParenthesizedExpression(node)) node = node.expression; // skipOuter takes the ! off too
        const told = ts.isNonNullExpression(node), value = this.receiver(told && (this.isList(node) || this.isMap(node) || this.isSet(node)) ? node : object);
        return told && value.optional && value.type.k !== "struct" ? this.receiver(node) : value;
    }

    private expression(node: ts.Expression, want?: PType): Value {
        // What a statement reached before this (an assignment's target) is the statement's to say
        const before = !this.worker || this.needs.reached();
        const value = this.effect(node, () => this.expressionOf(node, want));
        if (!this.done.has(node)) this.made.set(node, value);
        if (!before) this.alone(node);
        if (this.filter) this.reads(node);
        return value;
    }

    private expressionOf(node: ts.Expression, want?: PType): Value {
        const known = this.done.get(node);
        if (known) return known;
        const none = nothing(node);
        if (want?.k === "maybe") this.ask(node); // (Where it goes may have none, so a none is not to be a zero there)
        if (want?.k === "maybe" && ts.isNonNullExpression(node)) return this.expression(node.expression, want); // `const name: string | undefined = this.names[i]!`
        if (none && want?.k === "maybe") return { code: "null", type: want.of, optional: none };
        if (none === "undefined" && want && namesNone(want)) return { code: want.k === "struct" ? `${want.of.name} { }` : "default", type: want };
        // (What is written in one of these is written in the place itself)
        if (want?.k === "maybe" && !ts.isParenthesizedExpression(node) && !ts.isAsExpression(node) && !ts.isSatisfiesExpression(node)
            && !ts.isConditionalExpression(node) && !isEitherOf(node)) {
            want = want.of;
            if (ts.isElementAccessExpression(node)) this.ask(node); // this.best = this.items[i], which is undefined past its end
        }
        if (want?.k === "obstacleSettings" || want?.k === "linkSettings") {
            const type = want, kind = type.k === "linkSettings" ? "link" : "obstacle", its = skipOuter(node);
            const made = (): Value | null => {
                const given = this.settingsOf(kind, node);
                if (given && kind === "link") return { code: this.linkMade(given, node), type };
                if (given && !given.options.has("carving")) this.carvingAsked(given.options);
                return given && { code: componentValue(this.obstacleMade(given.options)), type };
            };
            let up = its.parent;
            while (skipOuter(up as ts.Expression) === its) up = up.parent;
            // (what one of the engine's own calls is given is that call's to put in turn)
            const is = this.isNewSettings(its) && !(ts.isCallExpression(up) && this.givenCall(up)) ? this.inTurn(its, type, () => made()!) : made();
            if (is) return is;
        }
        switch (node.kind) {
        case ts.SyntaxKind.NumericLiteral: return this.number((node as ts.NumericLiteral).text, node, want);
        case ts.SyntaxKind.TrueKeyword: return { code: "true", type: BOOL };
        case ts.SyntaxKind.FalseKeyword: return { code: "false", type: BOOL };
        case ts.SyntaxKind.NullKeyword:
            if (want?.k === "entity") return { code: "default", type: want };
            if (want?.k === "struct" && want.of.family) return { code: `${want.of.name} { }`, type: want };
            return { code: "default", type: { k: "entity", of: null } };
        case ts.SyntaxKind.SuperKeyword:
        case ts.SyntaxKind.ThisKeyword: {
            if (this.plain) return { code: "purrMe", type: { k: "struct", of: this.plain } };
            if (this.worker) throw this.workerCant(node, "use `this`", "Pass the values it needs as parameters.");
            if (this.method.isStatic || this.isInput) {
                throw this.refuse("PTS0002", node, "A static method has no entity. Use this only to read statics, like this.count.");
            }
            return { code: this.self(), type: { k: "entity", of: this.method.owner } };
        }
        }
        if (ts.isParenthesizedExpression(node)) {
            const inner = this.expression(node.expression, want);
            return { ...inner, code: `(${inner.code})`, strength: undefined };
        }
        if (ts.isAwaitExpression(node)) {
            if (this.worker) throw this.workerAwait(node);
            if (!this.method.isAsync) {
                throw this.refuse("PTS0002", node, "await needs an async method, like async reload() { await Match.wait(1.5); }");
            }
            if (this.inQueryLoop > 0) {
                throw this.refuse("PTS0002", node, "await can't be used inside a findAll() loop. Collect the entities in a list, then loop over the list.");
            }
            const awaited = skipOuter(node.expression);
            if (ts.isCallExpression(awaited)) {
                const asyncCall = this.tryAwaitHelper(awaited);
                if (asyncCall) {
                    if (asyncCall.type.k === "void") {
                        throw this.refuse("PTS0002", node, "This async method returns nothing. Await it on its own line.");
                    }
                    return this.read(node, { code: `(await ${asyncCall.code})`, type: asyncCall.type, ...(asyncCall.rounded ? { rounded: true } : {}) });
                }
            }
            throw this.refuse("PTS0002", node, "Simulated code can only await Match.wait(seconds), Match.nextTick() or an async simulated method");
        }
        if (ts.isNonNullExpression(node)) {
            const innerExpr = skipOuter(node.expression), done = this.done.get(innerExpr);
            if (done) return done.optional ? found(done) : done;
            if (ts.isCallExpression(innerExpr) && ts.isPropertyAccessExpression(innerExpr.expression)
                && innerExpr.expression.name.text === "get" && this.isMap(innerExpr.expression.expression)) {
                const map = this.receiver(innerExpr.expression.expression);
                if (map.type.k === "map") {
                    const [keyExpr] = this.args(innerExpr, 1);
                    const key = this.coerce(this.expression(keyExpr!, map.type.key), map.type.key, keyExpr!);
                    return { code: `${map.code}[${key}]`, type: map.type.value };
                }
            }
            const inner = this.expression(node.expression, want);
            if (inner.optional) return found(inner);
            return this.settled(inner, node.expression);
        }
        if (ts.isAsExpression(node) || ts.isSatisfiesExpression(node)) {
            // `[] as number[]`: a list says its type so where nothing around it does
            const list = !want && ts.isAsExpression(node) && ts.isArrayLiteralExpression(skipOuter(node.expression)) && !ts.isConstTypeReference(node.type);
            return this.expression(node.expression, list ? this.classes.typeOfNode(node.type, node.type) ?? undefined : want);
        }
        if (ts.isIdentifier(node)) return this.read(node, this.identifier(node, want));
        if (ts.isPropertyAccessExpression(node)) {
            this.askOnce(node);
            return this.chained(node, this.read(node, this.property(node, want)));
        }
        if (ts.isCallExpression(node)) {
            this.askOnce(node);
            return this.chained(node, this.read(node, this.inTurn(node, want)));
        }
        if (ts.isNewExpression(node)) return this.inTurn(node, want);
        if (ts.isBinaryExpression(node)) return this.binary(node, want);
        if (ts.isPrefixUnaryExpression(node)) return this.prefix(node, want);
        if (ts.isConditionalExpression(node)) {
            const condition = held(this.condition(node.condition), STRENGTH["?"] + 1);
            // near ? 3 : null: what the other side is says what may be missing here
            const none = want ? undefined : nothing(node.whenTrue), beside = (other: Value, e: ts.Expression) => nothing(e) ? orNone(other.type, nothing(e)!) ?? other.type : other.type;
            const last = none ? this.expression(node.whenFalse) : null;
            const a = this.expression(node.whenTrue, last ? beside(last, node.whenTrue) : want);
            const b = last ?? this.expression(node.whenFalse, want ?? beside(a, node.whenFalse));
            return this.oneOf(node, condition, [node.whenTrue, a], [node.whenFalse, b], want);
        }
        if (ts.isStringLiteral(node) || ts.isNoSubstitutionTemplateLiteral(node)) {
            if (isWordType(want)) {
                const code = wordPurr(want, node.text), { said, list } = wordsOf(want);
                if (!code) throw this.refuse("PTS0002", node, `Unknown ${said} ${JSON.stringify(node.text)}. Use ${list}.`);
                return { code, type: want };
            }
            return this.textLiteral(node.text, node);
        }
        if (ts.isTemplateExpression(node)) {
            // Joined as + joins: the head first, so the first value joins text
            const parts = [this.textLiteral(node.head.text, node.head).code];
            for (const span of node.templateSpans) {
                parts.push(`(${this.textShown(span.expression).code})`);
                if (span.literal.text) parts.push(this.textLiteral(span.literal.text, span.literal).code);
            }
            return { code: parts.join(" + "), type: TEXT, strength: STRENGTH["+"] };
        }
        if (ts.isArrowFunction(node) || ts.isFunctionExpression(node)) {
            throw this.refuse("PTS0002", node, "Functions can't be used as values here. Write a method. Only a list's methods take one: items.filter(x => x > 0).");
        }
        if (ts.isArrayLiteralExpression(node)) return this.listLiteral(node, want);
        if (ts.isElementAccessExpression(node)) return this.chained(node, this.element(node, want));
        if (ts.isObjectLiteralExpression(node)) return this.structLiteral(node, want);
        if (ts.isPostfixUnaryExpression(node)) return this.stepped(node);
        throw this.refuse("PTS0002", node, "This isn't supported in simulated code");
    }

    /** What a place that may have no value is read as: its value where TypeScript knows there is one, else one that may be missing. */
    private read(node: ts.Expression, value: Value): Value {
        if (value.type.k !== "maybe") return value;
        const { of: type, none: optional } = value.type;
        return this.unsure.has(node) || this.absentToo(node) ? { ...value, type, optional } : found({ ...value, type });
    }

    /**
     * `node` where whether it has a value is asked (`this.best === undefined`, `this.best ?? 0`, `if (this.best)`): as one
     * that may have none, whatever TypeScript has it be. It takes `this.best = 3; this.reset(); this.best` for a 3 still.
     */
    private asItIs(node: ts.Expression, want?: PType): Value {
        node = unsaid(node);
        this.ask(node);
        return this.expression(node, want);
    }

    private ask(node: ts.Expression): void {
        while (ts.isParenthesizedExpression(node)) node = node.expression;
        this.unsure.add(node);
    }

    /** `value` for a place that may have none. */
    private orNothing(value: Value, type: PType & { k: "maybe" }, node: ts.Node, least: number): string {
        if (value.code === "null") return "null";
        if (value.missing) {
            const { value: of, tests, once } = value.missing;
            if (once) throw this.inConstFirst(once);
            return `(${allOf(tests).code} ? ${of.optional ? this.orNothing(of, type, node, STRENGTH["?"] + 1) : this.coerce(of, type.of, node, STRENGTH["?"] + 1)} : null)`;
        }
        if (!value.optional) {
            // `default` would be none here, and an empty list or noPlayer is a value
            const code = this.coerce(value, type.of, node, least);
            if (code !== "default") return code;
            const zero = typedZero(type.of);
            if (!zero) this.support.add("purrZero");
            return zero ?? `purrZero<${purrType(type.of)}>()`;
        }
        if (!value.there && sameType(value.type, type.of)) return held(value, least);
        if (!this.steadily(node)) throw this.inConstFirst(node as ts.Expression);
        return `(${this.isNone(value, false).code} ? ${this.coerce(found(value), type.of, node, STRENGTH["?"] + 1)} : null)`;
    }

    /** Whether `node` can be worked out twice: it has no call in it but a Map's `get` and `has`, and Math's own. */
    private steadily(node: ts.Node): boolean {
        const calls = (n: ts.Node): boolean => !this.done.has(n) && (ts.isNewExpression(n) || !!writes(n)
            || ts.isCallExpression(n) && !isCalmRead(n) && !(ts.isPropertyAccessExpression(n.expression) && (["get", "has"].includes(n.expression.name.text) && this.isMap(n.expression.expression)
                || n.expression.name.text !== "random" && n.expression.expression.getText() === "Math" && !this.find("Math")) && !callsThreeMath(this.checker, n))
            || ts.isPropertyAccessExpression(n) && runsAsRead(n)
            || !!ts.forEachChild(n, calls));
        return !calls(node);
    }

    /** A value that may be missing, with what asks whether it is, as a chain's has. */
    private asked(value: Value, node: ts.Expression): Value {
        if (!value.optional) return value;
        const { type } = value, missing: Missing = { value: found(value), tests: [this.isNone(value, false).code], none: noneOf(value), once: this.steadily(node) ? undefined : node };
        return { code: value.code, type, missing };
    }

    /** What TypeScript has `node`, a name or a call, be where it has no value, whatever it knows of it here. */
    private declaredNone(node: ts.Expression): None | null {
        const at = skipOuter(node), name = ts.isIdentifier(at) ? at : ts.isPropertyAccessExpression(at) ? at.name : null;
        const symbol = name && this.checker.getSymbolAtLocation(name);
        return noneIn(symbol ? this.checker.getTypeOfSymbol(symbol) : this.checker.getTypeAtLocation(at));
    }

    /** Refuses `one === null` of what is undefined where it has no value, and the other way round: never true in TypeScript. */
    private asksRight(node: ts.BinaryExpression, one: ts.Expression, none: None, asked: "null" | "undefined"): void {
        const op = node.operatorToken.kind, equal = op === ts.SyntaxKind.EqualsEqualsEqualsToken, text = one.getText();
        if (none === asked || !equal && op !== ts.SyntaxKind.ExclamationEqualsEqualsToken) return;
        throw this.refuse("PTS0002", node, none === "either" ? `${text} can be null or undefined, and the match can't tell which. Use ${asks(none, equal)}.`
            : `${text} is ${none} when empty, never ${asked}. Use ${asks(none, equal)}.`);
    }

    // ---------------------------------------------------------------------------------------------------- text and lists

    /** Whether TypeScript says `node` is an array: a list, where the match has one. */
    private isList(node: ts.Expression): boolean {
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(node));
        return this.checker.isArrayType(type) || (type.isUnion() ? type.types : [type]).every(t => this.checker.isTupleType(t)) && (this.isWrittenList(node) || !!this.classes.outside.root(node)
            || ts.isIdentifier(node) && this.find(node.text)?.type.k === "list"); // (`for (const shape of SHAPES)`, each of its own length)
    }

    /** What to write where a loop over `list` can't take each item apart as `pattern` does. */
    private notApart(pattern: ts.BindingPattern, list: ts.Expression): string {
        let root = bare(list);
        while (ts.isCallExpression(root) && ts.isPropertyAccessExpression(root.expression) && REORDERS.has(root.expression.name.text)) root = bare(root.expression.expression);
        const pairs = mapCopied(root);
        if (pairs?.mode === "entries" && this.isMap(pairs.target)) return noPairs(root, pairs.target);
        const names = pattern.elements.flatMap(e => ts.isBindingElement(e) && ts.isIdentifier(e.name) ? [e.name.text] : []), of = this.checker.getIndexTypeOfType(this.checker.getNonNullableType(this.checker.getTypeAtLocation(list)), ts.IndexKind.Number);
        const rest = pattern.elements.findIndex(e => ts.isBindingElement(e) && !!e.dotDotDotToken), [first] = pattern.elements, from = names.includes("item") ? "one" : "item";
        if (ts.isArrayBindingPattern(pattern) && of && (of.isUnion() ? of.types : [of]).every(t => this.checker.isTupleType(t)) && rest < 0) {
            return `Each item of ${list.getText()} holds values of different types. Write it as an object: { ${names.map(n => `${n}: ...`).join(", ")} }.`;
        }
        const key = first && ts.isBindingElement(first) ? first.propertyName ?? first.name : null, read = !key ? "" : ts.isComputedPropertyName(key) ? key.getText() : ts.isIdentifier(key) ? `.${key.text}` : `[${key.getText()}]`;
        return `for ... of can't take ${pattern.getText()} apart. Write const ${from}, and read ${from}${ts.isObjectBindingPattern(pattern) ? read : rest >= 0 ? `.slice(${rest})` : "[0]"} in the loop.`;
    }

    /** Whether `node` is `[4, 6, 9] as const`, or a variable made with one. */
    private isWrittenList(node: ts.Expression): boolean {
        let e = skipOuter(node);
        while (ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) e = skipOuter(e.expression);
        if (ts.isArrayLiteralExpression(e)) return true;
        const made = ts.isIdentifier(e) ? this.checker.getSymbolAtLocation(e)?.valueDeclaration : undefined;
        return !!made && ts.isVariableDeclaration(made) && !made.type && !!made.initializer && this.isWrittenList(made.initializer);
    }

    /** ...a text. */
    private isText(node: ts.Expression): boolean {
        return isAll(this.checker.getTypeAtLocation(node), ts.TypeFlags.StringLike);
    }

    /** Whether TypeScript says `node` is a Map (or ReadonlyMap). */
    private isMap(node: ts.Expression): boolean {
        return this.classes.isMap(node);
    }

    /** Whether TypeScript says `node` is a Set (or ReadonlySet). */
    private isSet(node: ts.Expression): boolean {
        const name = this.checker.getNonNullableType(this.checker.getTypeAtLocation(node)).getSymbol()?.getName();
        return name === "Set" || name === "ReadonlySet";
    }

    private textLiteral(text: string, node: ts.Node): Value {
        const code = purrText(text);
        if (code === null) {
            throw this.refuse("PTS0002", node, "Text can't contain control characters other than \\n, \\r and \\t");
        }
        return { code, type: TEXT, textLiteral: text };
    }

    /** What a template and String(x) show of `node`. */
    private textShown(node: ts.Expression): Value {
        return this.eitherText(node) ?? this.asText(this.asItIs(node), node);
    }

    /** `node` beside a + or a += that joins text: an item that isn't there is undefined there too. */
    private joinedOn(node: ts.Expression, want?: PType): Value {
        return this.eitherText(node) ?? this.asItIs(node, want);
    }

    /** `this.best ?? "none"`, `armed ? this.hp : "-"` as text shows it: each side by itself, where the two are of no one type. null for any other. */
    private eitherText(node: ts.Expression): Value | null {
        const either = eitherShown(this.checker, node);
        if (!either) return null;
        const text = (value: Value) => value.type.k === "text" ? held(value, STRENGTH["?"] + 1) : `$"{${value.code}}"`;
        const side = (e: ts.Expression) => nothing(e) ? `"${nothing(e)}"` : text(this.textShown(e));
        if (ts.isConditionalExpression(either)) {
            const condition = held(this.condition(either.condition), STRENGTH["?"] + 1);
            return { code: `(${condition} ? ${side(either.whenTrue)} : ${side(either.whenFalse)})`, type: TEXT };
        }
        const { left, right } = either;
        if (eitherShown(this.checker, left)) throw this.inConstFirst(left);
        const value = this.asItIs(left);
        if (!value.optional && !value.missing) {
            if (this.always(left, value.type)) return this.textOfValue(value, left);
            throw this.neverOther(left, value.type, "??");
        }
        const missing = this.asked(value, left).missing!;
        if (missing.once) {
            if (!value.optional || value.there || !this.placed(right)) throw this.inConstFirst(missing.once);
            // `${this.pick() ?? "none"}`: the call runs once
            return this.textOr(value, side(right));
        }
        return { code: `(${allOf(missing.tests).code} ? ${text(this.textOfValue(missing.value, left))} : ${side(right)})`, type: TEXT };
    }

    /** `node`'s value as text shows it (in a template, joined by +, String(x)): text, a number or a boolean. */
    private asText(value: Value, node: ts.Expression): Value {
        if (eitherShown(this.checker, node)) return value; // Its text already
        if ((value.optional || value.missing) && (value.type.k === "text" || value.type.k === "bool" || isNumber(value.type) || isEnum(value.type))) {
            const none = noneOf(value), { missing } = this.asked(value, node);
            if (none !== "either" && value.optional && !value.there && missing!.once) { // `${this.pick()}`, which runs once
                return this.textOr(value, `"${none}"`);
            }
            if (none === "either" && value.reached) return { code: `(${value.reached} ? ${this.asText({ ...value, optional: "null", reached: undefined }, node).code} : "undefined")`, type: TEXT };
            if (none === "either") throw this.refuse("PTS0002", node, `${node.getText()} can be null or undefined, and the match can't tell which. Add ?? with the text to show.`);
            if (missing!.once) throw this.inConstFirst(missing!.once);
            const is = this.textOfValue(missing!.value, node);
            return { code: `(${allOf(missing!.tests).code} ? ${is.type.k === "text" ? is.code : `$"{${is.code}}"`} : "${none}")`, type: TEXT };
        }
        if (value.optional) throw this.mayBeMissing(value, node);
        if (value.missing || this.maybeUndefined(node) && this.classes.outside.value(node) === undefined) throw this.mayBeUndefined(node);
        return this.textOfValue(value, node);
    }

    /** The text of a value that may be missing, and is worked out once: `none` where it is. */
    private textOr(value: Value, none: string): Value {
        this.support.add("purrTextOr");
        const chain = value.code.startsWith("(") ? `<${purrType(isEnum(value.type) ? INT : value.type)}>` : ""; // `(there ? it : null)` doesn't say of what type it is
        return { code: `purrTextOr${chain}(${isEnum(value.type) ? this.numberOf(value.code, value.type, INT) : value.code}, ${none})`, type: TEXT };
    }

    /** ...one that is there. */
    private textOfValue(value: Value, node: ts.Expression): Value {
        if (value.type.k === "text") return value;
        if (isEnum(value.type)) return counted(value);
        if (value.type.k === "player") {
            throw this.refuse("PTS0002", node, "A PlayerID can't be shown in simulated text. " + (filterOf(this.method) ? "Show a comparison, like this.target === player."
                : "Use a display name, or format the ID in a View or @local handler."));
        }
        if (isNumber(value.type) || value.type.k === "bool") return { ...value, code: this.operand(value, value.type, node, value.strength) };
        throw this.refuse("PTS0002", node, `Can't turn ${spoken(value.type)} into text. Use its ` +
            `parts${isVector(value.type) ? `, like \`\${${node.getText()}.x}\`` : ""}.`);
    }

    /** `[1, 2]`, `[]` where the list's type is known, `[...items]`, a copy of a list, and `[...items, 3]`. */
    private listLiteral(node: ts.ArrayLiteralExpression, want?: PType): Value {
        const only = node.elements.length === 1 ? node.elements[0]! : null;
        if (only && ts.isSpreadElement(only)) {
            const copied = this.listedFrom(only.expression) ?? this.eachOf(this.expression(only.expression, want));
            if (copied.type.k !== "list") {
                throw this.refuse("PTS0002", only, `[...] can only copy a list, and this is ${spoken(copied.type)}. Loop over it, and push what it has.`);
            }
            return { code: copied.code + saidCopy, type: copied.type, ...(copied.rounded ? { rounded: true } : {}) }; // The match copies a list wherever it's put
        }
        for (const e of node.elements) {
            if (ts.isOmittedExpression(e)) throw this.refuse("PTS0002", e, "A list can't have empty places. Give each one a value.");
        }
        if (isConcat(node)) this.readsAfter(node.elements);
        if (node.elements.some(ts.isSpreadElement)) return this.listJoined(node.elements, want, !!this.readBy(node));
        const by = this.readBy(node);
        if (by) return this.listRead(node, by, want?.k === "list" ? want.of : undefined);
        const type = want?.k === "list" ? want : null;
        if (!type) {
            if (node.elements.length) return this.listRead(node, null);
            throw this.refuse("PTS0001", node, "Give this list a type, like const scores: i32[] = [1, 2]");
        }
        return { code: `[${node.elements.map(e => this.stored(e, type.of)).join(", ")}]`, type };
    }

    /** Refuses `this.hand.concat(this.draw())` where draw() changes the hand: TypeScript reads it after, and `[...this.hand, this.draw()]` before. */
    private readsAfter(elements: readonly ts.Expression[]): void {
        for (const [i, e] of elements.entries()) {
            const list = ts.isSpreadElement(e) ? skipOuter(e.expression) : null, places = list ? this.placesOf(list) : [];
            if (!list || ts.isArrayLiteralExpression(list)) continue;
            const by = elements.slice(i + 1).find(a => places.some(({ kept, least }) => this.ctx.helpers.changesIn(a, kept, least).length));
            const said = by && (ts.isSpreadElement(by) ? by.expression : by).getText();
            if (by) throw this.refuse("PTS0002", by, `${said} changes ${list.getText()}, which concat reads after it. Do it on a line before: const first = ${said};`);
        }
    }

    /** Refuses `[this.a, this.ps[this.hurt()]!]` where hurt() changes this.a: the match's list has a copy from before it, and TypeScript's the one that changed. */
    private itemsStay(elements: readonly ts.Expression[], of: PType): void {
        if (elements.length < 2 || !["struct", "list", "map", "set"].includes(of.k)) return;
        const items = (e: ts.Expression): ts.Expression[] => ts.isArrayLiteralExpression(skipOuter(e)) ? (skipOuter(e) as ts.ArrayLiteralExpression).elements.flatMap(items) : [e], all = elements.flatMap(items);
        for (const [i, e] of all.entries()) {
            const given = skipOuter(ts.isSpreadElement(e) ? e.expression : e);
            for (const { kept, least } of all.slice(i + 1).some(a => this.acts(a)) ? this.placesOf(given) : []) {
                const [by] = all.slice(i + 1).flatMap(a => this.ctx.helpers.changesIn(a, kept, ts.isSpreadElement(e) ? 2 : least));
                if (by) throw this.refuse("PTS0002", by, `${by.getText()} changes ${given.getText()}, which this list has already. Do it on a line before: const first = ${by.getText()};`);
            }
        }
    }

    /** `[...items, 3]`: a new list of all of them, in the order they're written, which `[...items]` alone gives the type of. `isRead`: only its line has it (readBy). */
    private listJoined(elements: readonly ts.Expression[], want?: PType, isRead = false): Value {
        const type = want?.k === "list" ? want : this.spreadList(elements.find(ts.isSpreadElement)!).type;
        // A first list is read before what's joined to it: `[...this.all, this.grow()]` has the items from before `grow` ran
        const rest = elements.slice(1), to = rest.findIndex(ts.isSpreadElement), next = to < 0 ? rest : rest.slice(0, Math.max(to, 1));
        const parts: string[] = [];
        let run: string[] = [], whole = inmost(type).k === "float";
        const ended = (): void => {
            if (run.length) parts.push(`[${run.join(", ")}]`);
            run = [];
        };
        for (const e of elements) {
            if (ts.isSpreadElement(e)) {
                const value = this.spreadList(e, want);
                whole &&= isWhole(value);
                ended();
                parts.push(this.coerce(value, type, e.expression) + (e === elements[0] && (elements.length === 1 || next.some(callsIn)) ? saidCopy : ""));
            } else {
                run.push(isRead ? this.coerce(this.expression(e, type.of), type.of, e) : this.stored(e, type.of));
                whole &&= type.of.k === "list" ? this.whole.list(e) : this.whole.number(e);
            }
        }
        ended();
        this.itemsStay(elements, type.of);
        if (parts.length > 1) this.support.add("purrJoined");
        return { code: parts.reduce((all, more) => `purrJoined<${purrType(type.of)}>(${all}, ${more})`), type, ...(whole ? { rounded: true } : {}) };
    }

    /** What reads a list where it's written: `[1, 2].includes(x)`, `[a, b][i]`, `for (const x of [a, b])`. Null for one put in a place. */
    private readBy(node: ts.ArrayLiteralExpression): ts.Node | null {
        let at: ts.Node = node;
        while (ts.isParenthesizedExpression(at.parent) || ts.isNonNullExpression(at.parent)
            || ts.isAsExpression(at.parent) || ts.isSatisfiesExpression(at.parent)) at = at.parent;
        const by = at.parent;
        return node.elements.length && (ts.isPropertyAccessExpression(by) || ts.isElementAccessExpression(by) || ts.isForOfStatement(by))
            && by.expression === at ? by : null;
    }

    /**
     * A list that no place says the type of: one read where it's written, by `by`, and one a variable is made with (null).
     * Its items say it, unless `[1, 2] as i32[]` did (`of`). Whole numbers beside no fraction are i32s where one is looked for, and take any i32's place as they are.
     */
    private listRead(node: ts.ArrayLiteralExpression, by: ts.Node | null, of?: PType): Value {
        // (`[[1, 2], []]`: an empty one is of the others' type)
        const isNone = (e: ts.Expression) => !of && isEmptyList(skipOuter(e)), first = node.elements.find(e => !isNone(e)), others = first && node.elements.some(isNone) ? this.expression(first, of) : undefined;
        const items = node.elements.map(e => e === first && others ? others : isNone(e) && others?.type.k === "list" ? { code: "[]", type: others.type, rounded: true } : this.expression(e, of)), whole = items.every(isWhole);
        if (!by) items.forEach((item, i) => { if (["struct", "list"].includes(item.type.k)) this.notShared(node.elements[i]!, item); });
        if (!of) {
            const all = items.reduce((a, b, i) => ({
                code: a.code === "default" ? b.code : a.code, type: this.common(a, b, node.elements[i]!),
                ...(a.whole !== undefined && b.whole !== undefined ? { whole: a.whole } : {}),
            }));
            of = all.type;
            // `["dynamic", "static"].includes(body.type)`: the words are what's looked for has
            const search = by && ts.isPropertyAccessExpression(by) && ["includes", "indexOf"].includes(by.name.text)
                && ts.isCallExpression(by.parent) && by.parent.arguments.length === 1 ? by.parent.arguments[0]! : null;
            if (search && (whole || of.k === "text")) {
                const sought = this.expression(search).type;
                if (whole ? sought.k === "int" : isWordType(sought)) of = sought;
            }
        }
        const type = of, codes = items.map((item, i) => this.coerce(item, type, node.elements[i]!));
        if (!this.classes.listOf(type, node, node)) throw new Refused();
        this.itemsStay(node.elements, type);
        // An f32 list of i32s alone: Purr has what its items are
        if (type.k === "float" && items.every(item => item.type.k === "int")) codes[0] = `float(${codes[0]})`;
        return { code: `[${codes.join(", ")}]`, type: { k: "list", of: type }, ...(inmost(type).k === "float" && whole ? { rounded: true } : {}) };
    }

    /** `items[i]`: a list's element, the element type's zero past its end. */
    private element(node: ts.ElementAccessExpression, want?: PType): Value {
        const known = this.constant(node, want);
        if (known) return known;
        const row = this.row(node, want);
        if (row) return row;
        const inOrder = this.inOrder(node);
        if (!inOrder) this.staysDuring(node.expression, [node.argumentExpression]);
        const list = this.receiver(node.expression);
        if (list.type.k === "text") return this.letter(list, node);
        if (list.type.k !== "list") {
            throw this.refuse("PTS0002", node, `${spoken(list.type)} can't be indexed. [i] only works on lists.`);
        }
        const at = this.index(node.argumentExpression), { of: type } = list.type;
        if (inOrder) this.support.add("purrItemOf");
        const value: Value = { code: inOrder ? `purrItemOf<${purrType(type)}>(${list.code}, ${at})` : `${list.code}[${at}]`, type, ...list.each?.(at), ...(list.rounded || this.isWholeConstant(node, type) ? { rounded: true } : {}) };
        // `this.items[i] ?? 0`: undefined past the list's ends (one that names nothing says so itself)
        if (namesNone(type) || !this.unsure.has(node) && !this.absentToo(node)) return value;
        if (!this.steadily(node)) {
            if (!this.unsure.has(node)) return value;
            // `this.names[this.next()]`, asked for: found once. The place is worked out before what the list has is looked at, as it may change that
            const alone = !inOrder && this.steadily(node.expression), find = alone ? "purrAt" : "purrAtOf";
            this.support.add(find);
            return { ...value, code: `${find}<${purrType(type)}>(${alone ? `${at}, ${list.code}` : `${list.code}, ${at}`})`, optional: true };
        }
        return { ...value, optional: true, there: inList(list, at) };
    }

    /**
     * Whether `this.rows[i]![--i]!` in the middle of a line goes to a function, which has the list found before the index is worked
     * out: where the index only counts, so that the list has the same items after it.
     */
    private inOrder(node: ts.ElementAccessExpression): boolean {
        const { expression: on, argumentExpression: at } = node, counts = (n: ts.Node): boolean => {
            const to = writes(n), name = to && skipOuter(to);
            return !ts.isCallExpression(n) && !ts.isNewExpression(n) && !(ts.isPropertyAccessExpression(n) && runsAsRead(n))
                && (!name || ts.isIdentifier(name) || ts.isPropertyAccessExpression(name) && name.expression.kind === ts.SyntaxKind.ThisKeyword) && !ts.forEachChild(n, c => !counts(c));
        };
        return this.acts(at) && !this.first(on) && this.isList(on) && counts(at) && !!this.movedIn(on, [at]);
    }

    /** `text[i]`: the character at a place in it, and "" past its end, where TypeScript has nothing. */
    private letter(text: Value, node: ts.ElementAccessExpression): Value {
        const at = this.index(node.argumentExpression), code = text.strength === undefined ? text.code : `(${text.code})`;
        if (!this.unsure.has(node) && !this.absentToo(node)) return { code: `("" + ${code}[${at}])`, type: TEXT };
        if (this.steadily(node)) return { code: `("" + ${code}[${at}])`, type: TEXT, optional: "undefined", there: inList({ code, count: `${code}.length` }, at) };
        this.support.add("purrLetter");
        return { code: `purrLetter(${text.code}, ${at})`, type: TEXT, optional: "undefined" };
    }

    /** What `[...set]`, `[...map.keys()]` and `[...map.values()]` go over, as a list, in the order that TypeScript has it. Null where `e` is none of those. */
    private listedFrom(e: ts.Expression): Value | null {
        const count = countOf(e);
        if (count) {
            this.support.add("purrPlaces");
            this.effects?.wrote(e);
            this.effects?.wrote(count.parent as ts.CallExpression);
            return { code: `purrPlaces(${this.index(count)})`, type: { k: "list", of: INT } };
        }
        const from = this.iteratedContainer(e);
        if (!from) return null;
        const { target } = from, { code, type } = this.expression(target), isValues = from.kind === "map" && from.mode === "values";
        if (type.k !== "map" && type.k !== "set") throw this.refuse("PTS0002", target, `${spoken(type)} isn't a ${from.kind === "map" ? "Map" : "Set"}`);
        if (from.kind === "map" && from.mode === "entries") throw this.refuse("PTS0002", e, noPairs(e, target));
        const of = type.k === "set" ? type.of : isValues ? type.value : type.key, item = type.k === "set" ? "one" : isValues ? "one.value" : "one.key";
        if (!VALUES.has(of.k) && of.k !== "defined") throw this.refuse("PTS0002", e, `A list can't hold the Map's own ${of.k === "struct" ? `${of.of.said}s` : "values"}. Loop over them: for (const value of ${e.getText()}).`);
        const name = `purr${isValues ? "Values" : "Keys"}_${purrType(type).replace(/\W+/g, "_")}`;
        this.customSupport.set(name, [`List<${purrType(of)}> ${name}(${purrType(type)} all)`, "{", `    mut List<${purrType(of)}> items = [];`, `    foreach (var one in all) items.Add(${isValues ? item : keyCode(item, of)});`, "    return items;", "}"]);
        this.effects?.wrote(e);
        return { code: `${name}(${code})`, type: { k: "list", of } };
    }

    /** A text as the list of its characters, as a loop and `[...text]` go over it. */
    private eachOf(value: Value): Value {
        if (value.type.k !== "text" || value.optional || value.missing) return value;
        this.support.add("purrLetters");
        return { code: `purrLetters(${value.code})`, type: { k: "list", of: TEXT } };
    }

    /** What `list.slice(...)` and `list.join(...)` are given goes ahead of the list, which TypeScript looks into once that is worked out. */
    private listLast(list: Value, given: readonly ts.Expression[], node: ts.CallExpression, of: (arg: ts.Expression) => string): string[] {
        const { expression: from } = node.expression as ts.PropertyAccessExpression;
        const { code } = this.heldBefore(from, given) ? this.receiver(from) : this.foundFirst(list, from, given);
        if (!this.steadily(from) && !given.every(arg => this.steadily(arg))) throw this.inConstFirst(from);
        return [...given.map(of), code];
    }

    /** The list `from`, found on a line before where that may change what its method is given: `this.bags[this.next()]!.items.slice(this.n)`. */
    private foundFirst(list: Value, from: ts.Expression, given: readonly ts.Expression[]): Value {
        if (!this.acts(from) || !given.some(a => this.mayMove(a, [from]))) return list;
        if (this.first(from) && !this.leavesOut(from)) this.holdStill(from);
        else if (given.some(a => this.readsChanged(a, from))) throw this.inConstFirst(from);
        if (!this.acts(from)) return this.receiver(from);
        if (given.some(a => this.readsChanged(a, from))) throw this.inConstFirst(from);
        return list;
    }

    /** Whether `part` reads something that working `by` out changes. */
    private readsChanged(part: ts.Node, by: ts.Expression): boolean {
        if (ts.isCallExpression(part) || ts.isPropertyAccessExpression(part) && this.changedBy(part, by)) return true;
        return ts.isIdentifier(part) && this.setsVariableOf(part, by) || !!ts.forEachChild(part, n => this.readsChanged(n, by));
    }

    /** `names.join(", ")`: the text of each item, with what is given between them. */
    private joinedText(list: Value, node: ts.CallExpression): Value {
        const { of } = list.type as { k: "list"; of: PType }, given = this.args(node, [0, 1]), from = (node.expression as ts.PropertyAccessExpression).expression.getText();
        if (of.k !== "text" && of.k !== "bool" && !isNumber(of) && !isEnum(of)) {
            throw this.refuse("PTS0002", node, `join can't write ${spoken(list.type)} as text. Loop over ${from} and add the text of each.`);
        }
        const [between, all] = this.listLast(list, given, node, arg => this.coerce(this.expression(arg, TEXT), TEXT, arg)) as [string, string];
        const texts = of.k === "text" ? "" : `.Select<string>(purrItem) { return "" + (${this.textOfValue({ code: "purrItem", type: of }, node).code}); }`;
        this.support.add("purrJoinText");
        return { code: `purrJoinText(${given.length ? between : '","'}, ${given.length ? all : list.code}${texts})`, type: TEXT };
    }

    /** Whether `e`, a number of the type `type` or a list of those, is whole in all a constant has there: `STATS[this.kind].hp`, `MAP[y]`. */
    private isWholeConstant(e: ts.Expression, type: PType): boolean {
        return inmost(type).k === "float" && this.ctx.helpers.wholes.readsWhole(e);
    }

    /** `STATS[this.kind]`, `DAMAGE[this.kind].rat`: what a constant object has by a key that is worked out. Null for anything else. */
    private row(node: ts.ElementAccessExpression | ts.PropertyAccessExpression, want?: PType): Value | null {
        const orNone = this.unsure.has(node) || this.absentToo(node), table = this.ctx.helpers.wholes.tables.of(node, orNone, want);
        if (typeof table === "string") throw this.refuse(table.includes("no type of its own") ? "PTS0003" : "PTS0002", node, table);
        if (!table) return null;
        this.classes.outside.use(node);
        this.customSupport.set(table.name, table.lines);
        const keys = table.keys.map(k => this.coerce(this.expression(k.node, k.type), k.type, k.node));
        return { code: `${table.name}(${keys.join(", ")})`, type: table.type, ...(this.isWholeConstant(node, table.type) ? { rounded: true } : {}), ...(orNone ? { optional: true } : {}) };
    }

    /** `Object.keys(STATS)` of a constant object: its names, in the order that JavaScript has them. */
    private namesOf(node: ts.CallExpression, name: string): Value {
        const [of] = this.args(node, 1), { outside } = this.classes, at = outside.root(of!) && !outside.isChanged(of!) ? outside.literal(of!) : undefined;
        const fields = name === "keys" && at && ts.isObjectLiteralExpression(at) && !at.properties.some(ts.isMethodDeclaration) ? outside.fields(at) : undefined;
        if (!fields) throw this.refuse("PTS0003", node, name === "entries" ? "Object.entries only works in a loop here. Write for (const [key, value] of Object.entries(...))." : `Object.${name} needs a constant object here. Use a Map for one that changes.`);
        outside.use(of!);
        this.effects?.wrote(node);
        const isCount = (k: string): boolean => /^(?:0|[1-9]\d{0,9})$/.test(k) && Number(k) < 2 ** 32 - 1, names = [...fields.keys()];
        const sorted = [...names.filter(isCount).sort((a, b) => Number(a) - Number(b)), ...names.filter(k => !isCount(k))];
        if (!sorted.length) this.support.add("purrNoNames"); // (Where a list goes says what an empty one is of, which a loop doesn't)
        return { code: sorted.length ? `[${sorted.map(k => this.textLiteral(k, node).code).join(", ")}]` : "purrNoNames()", type: { k: "list", of: TEXT } };
    }

    /** What to write for the `at` that isn't read as an index (forms.ts). */
    private notAt(node: ts.CallExpression): Refused {
        const { expression: from } = node.expression as ts.PropertyAccessExpression, [i] = this.args(node, 1);
        return this.refuse("PTS0002", node, `at can't take a call here. Put ${(this.steadily(from) ? i! : from).getText()} in a variable first.`);
    }

    /** A place in a list or text: an i32 (a number may be a fraction, which names no place). */
    private index(node: ts.Expression): string {
        const value = this.expression(node, INT), of = givenToAt(node);
        if (of && value.type.k === "float" && value.whole === undefined && !value.rounded) {
            throw this.refuse("PTS0005", of, `at needs a whole number, and ${of.getText()} may be a fraction. Use Math.trunc(${of.getText()}).`);
        }
        return this.coerce(value, INT, node);
    }

    /** `text.method(...)`: what Purr's text has of TypeScript's string's. */
    private textMethod(text: Value, name: string, node: ts.CallExpression): Value {
        const of = (i: number) => this.coerce(this.expression(node.arguments[i]!, TEXT), TEXT, node.arguments[i]!);
        switch (name) {
        case "includes": case "startsWith": case "endsWith": {
            this.args(node, 1);
            const purr = name === "includes" ? "Contains" : name === "startsWith" ? "StartsWith" : "EndsWith";
            return { code: `${text.code}.${purr}(${of(0)})`, type: BOOL };
        }
        case "indexOf":
            this.args(node, 1);
            return { code: `${text.code}.IndexOf(${of(0)})`, type: INT };
        case "slice": {
            const args = this.args(node, [0, 2]);
            if (!args.length) return text;
            this.support.add("purrTextSlice");
            const end = args[1] ? this.index(args[1]) : "2147483647";
            return { code: `purrTextSlice(${text.code}, ${this.index(args[0]!)}, ${end})`, type: TEXT };
        }
        case "charAt":
            this.args(node, 1);
            return { code: `("" + ${text.code}[${this.index(node.arguments[0]!)}])`, type: TEXT };
        case "replaceAll": {
            this.args(node, 2);
            if (textOf(node.arguments[0]!) === "") {
                throw this.refuse("PTS0002", node.arguments[0]!, "Can't replace an empty string. Pass the text to replace.");
            }
            // JavaScript reads some of what follows a $ in the new text: $$ is one $, $& what was found
            const by = textOf(node.arguments[1]!), odd = by?.match(/\$[&`']/)?.[0];
            if (odd) {
                throw this.refuse("PTS0002", node.arguments[1]!, `${odd} in replaceAll's new text stands for ${odd === "$&" ? "what was found" : "the text beside it"}, which the match can't put there. ` +
                    `Write the text itself, or $$${odd[1]} for the characters ${odd}.`);
            }
            const put = by?.includes("$$") ? this.textLiteral(by.replaceAll("$$", () => "$"), node.arguments[1]!).code : of(1);
            return { code: `${text.code}.Replace(${of(0)}, ${put})`, type: TEXT };
        }
        case "at":
            throw this.notAt(node);
        case "trim":
            this.args(node, 0);
            return { code: `${text.code}.Trim()`, type: TEXT };
        case "split": {
            const [by, most] = this.args(node, [1, 2]), type: PType = { k: "list", of: TEXT }, from = node.expression.getText();
            if (most) throw this.refuse("PTS0002", most, `split can't take a limit here. Use ${from}(${by!.getText()}).slice(0, ${most.getText()}).`);
            if (!isAll(this.checker.getTypeAtLocation(by!), ts.TypeFlags.StringLike)) throw this.refuse("PTS0002", by!, `split needs a text here. Use ${from}(" ").`);
            if (textOf(by!)) return { code: `${text.code}.Split(${of(0)})`, type };
            this.support.add("purrSplit");
            return { code: `purrSplit(${text.code}, ${of(0)})`, type };
        }
        case "repeat":
            return { code: `${text.code}.Repeat(${this.index(this.args(node, 1)[0]!)})`, type: TEXT };
        case "padStart": case "padEnd": {
            const [width, fill] = this.args(node, [1, 2]), purr = name === "padStart" ? "purrPadStart" : "purrPadEnd";
            this.support.add("purrPadding");
            this.support.add(purr);
            return { code: `${purr}(${text.code}, ${this.index(width!)}, ${fill ? of(1) : '" "'})`, type: TEXT };
        }
        case "toString":
            this.args(node, 0);
            return text;
        case "localeCompare":
            throw this.refuse("PTS0002", node.expression, "localeCompare differs between machines. Use < and >, or names.sort().");
        }
        throw this.refuse("PTS0002", node.expression, `Simulated strings don't support ${name}(). For display text, call it in @view.`);
    }

    /** A list's methods that read it: `items.includes(x)`, `indexOf(x)`, `slice()`. Changing it is a statement. */
    private listMethod(list: Value, name: string, node: ts.CallExpression, place: ts.Expression, want?: PType): Value {
        const type = list.type as { k: "list"; of: PType };
        switch (name) {
        case "includes": case "indexOf": {
            this.args(node, 1);
            if (type.of.k === "quat") throw this.refuse("PTS0002", node, "A list of Quats can't be searched. Loop over it and use a.equals(b).");
            if (type.of.k === "linkSettings") throw this.refuse("PTS0002", node, "A list of links' settings can't be searched: two aren't compared whole. Loop over it and compare the fields that matter.");
            if (hasObjects(type)) {
                const sought = this.ctx.helpers.naming.sought(node), found = sought && this.indexes.get(sought.made);
                if (found) return name === "includes" ? { code: found.there, type: BOOL } : { code: found.at, type: INT };
                if (type.of.k !== "struct") throw this.refuse("PTS0002", node, `${name} can't look for a list. Use findIndex, and ask for what the list has.`);
                throw this.refuse("PTS0002", node, `A list of ${type.of.of.said} can't be searched: two structs aren't compared whole. ` +
                    "Loop over it and compare the fields that matter.");
            }
            const item = this.coerce(this.expression(node.arguments[0]!, type.of), type.of, node.arguments[0]!);
            return { code: `${list.code}.${name === "includes" ? "Contains" : "IndexOf"}(${item})`, type: name === "includes" ? BOOL : INT };
        }
        case "slice": {
            const given = this.args(node, [0, 2]), rounded = list.rounded ? { rounded: true } : {};
            if (!given.length) return { code: list.code + saidCopy, type, ...rounded };
            const [start, end, all] = this.listLast(list, given, node, arg => this.index(arg)).flatMap((code, i) => i === 1 && given.length === 1 ? ["2147483647", code] : [code]);
            this.support.add("purrSlice");
            return { code: `purrSlice<${purrType(type.of)}>(${start}, ${end}, ${all})`, type, ...rounded };
        }
        case "join":
            return this.joinedText(list, node);
        case "flat": {
            this.args(node, 0);
            const of = type.of.k === "list" ? type.of.of : null;
            if (!of) throw this.refuse("PTS0002", node, `flat needs a list of lists. Use ${node.expression.getText().replace(/\??\.flat$/, "")} itself.`);
            if (!VALUES.has(of.k)) throw this.refuse("PTS0002", node, "flat can't put objects in a second list. Loop over the lists, one in the other.");
            this.support.add("purrFlat");
            return { code: `purrFlat<${purrType(of)}>(${list.code})`, type: type.of };
        }
        case "filter": case "some": case "every": case "find": case "findIndex": case "map": case "reduce":
            return this.listFunction(list, name, node, want);
        case "at":
            throw this.notAt(node);
        case "sort": case "toSorted": case "reverse": case "toReversed": {
            const sorted = this.sortOfCopy(node);
            if (!sorted) break;
            if (!this.first(node)) {
                throw this.refuse("PTS0002", node, `Keep the ${sorts(name) ? "sorted" : "reversed"} list in a variable on a line before, and use that: const ${sorts(name) ? "sorted" : "reversed"} = ${node.getText()};`);
            }
            const kept = `purrSorted${++this.temps}`;
            this.ahead(`mut ${purrType(type)} ${kept} = ${list.code}${list.code.endsWith(saidCopy) ? "" : saidCopy};`);
            this.ahead(this.sortLine(kept, type.of, node));
            const value: Value = { code: kept, type, ...(list.rounded ? { rounded: true } : {}) };
            this.done.set(node, value);
            return value;
        }
        case "pop": case "shift": {
            const target = this.target(place), local = ts.isIdentifier(skipOuter(place)) ? this.find((skipOuter(place) as ts.Identifier).text) : undefined;
            if (target.kind !== "plain" || target.guard || local?.given) throw this.refuse("PTS0002", node, `Put ${node.getText()}; on its own line because it changes the list, or store it: const item = items.${name}();`);
            this.args(node, 0);
            this.notHadStill(node);
            const none = namesNone(type.of), by = `${name === "pop" ? "purrPop" : "purrShift"}${none ? "Or" : ""}`;
            this.support.add(by);
            return { code: `${by}<${purrType(type.of)}>(${target.code})`, type: type.of, ...(none ? {} : { optional: "undefined" }), ...(list.rounded ? { rounded: true } : {}) };
        }
        case "splice": {
            const chain = ts.isOptionalChain(node) ? askedFirst(node) : null;
            if (chain) throw this.refuse("PTS0002", node, `splice can't follow ?. here. Ask if ${chain.getText()} is there first.`);
            return this.cutOut(node, place, type.of, !!list.rounded);
        }
        case "push": case "unshift": case "fill":
            throw this.refuse("PTS0002", node, `Put ${node.getText()}; on its own line because it changes the list`);
        }
        if (ORDERS.has(name) && ts.isPropertyAccessExpression(node.expression)) {
            const from = node.expression.expression.getText();
            throw this.refuse("PTS0002", node, `${name} changes ${from} itself. Copy it first: [...${from}].${name}(${node.arguments.map(a => a.getText()).join(", ")})`);
        }
        if (name === "clear" && ts.isPropertyAccessExpression(node.expression)) {
            throw this.refuse("PTS0002", node.expression,
                `To empty a list, use ${node.expression.expression.getText()}.length = 0. Only maps and sets have clear().`);
        }
        throw this.refuse("PTS0002", node.expression, `Simulated lists don't support ${name}(). Use indexing or a for...of loop.`);
    }

    /**
     * `items.filter(x => x > 0)` and the others that take a function, which is written there: Purr's list has them as
     * blocks, each the loop a person would write, so nothing is called for an item.
     */
    private listFunction(list: Value, name: string, node: ts.CallExpression, want?: PType): Value {
        const type = list.type as { k: "list"; of: PType };
        const item = { type: type.of, given: true, ...(list.rounded ? { rounded: true } : {}) };
        const yes = (e: ts.Expression) => this.condition(e).code;
        const [written, start] = this.args(node, name === "reduce" ? [1, 2] : 1);
        const from = (node.expression as ts.PropertyAccessExpression).expression; // (A call alone runs in its turn, `reduce(add, this.next())`)
        if (start && (readsState(start) || this.setsVariableOf(start, from))) list = this.foundFirst(list, from, [start]);
        const f = skipOuter(written!), one = ts.isArrowFunction(f) ? f.parameters[name === "reduce" ? 1 : 0] : undefined;
        if (one && ts.isIdentifier(one.name) && hasObjects(type)) this.unchangedTurns((f as ts.ArrowFunction).body, one.name, from, name);
        switch (name) {
        case "filter":
            return { code: `${list.code}.Where${this.listBlock(written!, name, [item], yes)}`, type, ...(list.rounded ? { rounded: true } : {}) };
        case "some":
            return { code: `${list.code}.Any${this.listBlock(written!, name, [item], yes)}`, type: BOOL };
        case "every":
            return { code: `${list.code}.All${this.listBlock(written!, name, [item], yes)}`, type: BOOL };
        case "findIndex":
            return { code: `${list.code}.FindIndex${this.listBlock(written!, name, [item], yes)}`, type: INT };
        case "find":
            if (type.of.k === "struct") this.ownStructs.add(node);
            return { code: `${list.code}.First${this.listBlock(written!, name, [item], yes)}`, type: type.of, optional: true, ...(list.rounded ? { rounded: true } : {}) };
        case "map": {
            const said = node.typeArguments?.[0];
            let of = said ? this.classes.typeOfNode(said, said) : null;
            if (said && !of) throw new Refused();
            if (!of && want?.k === "list") of = want.of;
            let whole = true;
            const block = this.listBlock(written!, name, [item], e => {
                const value = this.expression(e, of ?? undefined);
                if (!isWhole(value)) whole = false;
                if (!of) {
                    if (value.optional) throw this.mayBeMissing(value, e);
                    if (["void", "map", "set"].includes(value.type.k)) {
                        throw this.refuse("PTS0002", e, value.type.k === "void" ? "map's function must return a value. To only do something for each item, use for...of."
                            : `A list can't hold ${value.type.k === "map" ? "Maps" : "Sets"}`);
                    }
                    of = value.whole !== undefined ? FLOAT : value.type;
                }
                this.notShared(e, value);
                return this.coerce(value, of, e);
            });
            return { code: `${list.code}.Select<${purrType(of!)}>${block}`, type: { k: "list", of: of! }, ...(whole && inmost(of!).k === "float" ? { rounded: true } : {}) };
        }
        default: { // reduce
            const said = node.typeArguments?.[0];
            let of = start ? said ? this.classes.typeOfNode(said, said) : want ?? null : type.of;
            if (said && !of) throw new Refused();
            let from = "", whole = false;
            if (start && of?.k === "maybe") { // reduce((best, x) => best === null || x > best ? x : best, null), by the place of the one it has
                if (!isNothing(start) || !givesOne(written!)) throw this.refuse("PTS0002", start, `reduce can't keep a value that may be ${of.none === "undefined" ? "undefined" : "null"}. Start from one that's always there, like 0.`);
                if (!this.first(node)) throw this.inConstFirst(node);
                if (!/^[\w.]+$/.test(list.code)) {
                    const all = `purrFrom${++this.temps}`;
                    this.ahead(`${purrType(type)} ${all} = ${list.code};`);
                    list = { ...list, code: all, strength: undefined };
                }
                const at = this.placeBy(node, list, (node.expression as ts.PropertyAccessExpression).expression, { of: node, steps: [] });
                return { code: `${list.code}[${at}]`, type: type.of, optional: of.none, there: `${at} >= 0`, ...(list.rounded ? { rounded: true } : {}) };
            }
            if (start) {
                const first = this.expression(start, of ?? undefined);
                if (!of) of = first.whole !== undefined ? FLOAT : first.type;
                this.notShared(start, first);
                from = this.coerce(first, of, start);
                whole = of.k === "float" && isWhole(first);
            }
            const lower = () => {
                let still = true;
                const block = this.listBlock(written!, name, [{ type: of!, given: false, rounded: whole }, item], e => {
                    const value = this.expression(e, of!);
                    if (!isWhole(value)) still = false;
                    if (of!.k === "struct" && !ts.isObjectLiteralExpression(skipOuter(e))) this.ownStructs.add(node);
                    return this.coerce(value, of!, e);
                }, from);
                return { block, still };
            };
            // A sum from 0 is whole while all that's added is: an i32's place takes it as it is
            let made = lower();
            if (whole && !made.still) {
                whole = false;
                made = lower();
            }
            return { code: `${list.code}.${start ? `Fold<${purrType(of!)}>` : "Reduce"}${made.block}`, type: of!, ...(whole ? { rounded: true } : {}) };
        }
        }
    }

    /**
     * The function a list's method is given, `(x, i) => ...`, as Purr's names and block: `(x, i) { return ...; }`. `gives`
     * writes what it returns. `before`: what goes ahead of the names (reduce's start). `list`: the one that an item is in by its place, which the block is given.
     */
    private listBlock(written: ts.Expression, name: string, takes: readonly { type: PType; given: boolean; rounded?: boolean; list?: string; none?: boolean }[],
                      gives: (value: ts.Expression) => string, before = ""): string {
        const f = skipOuter(written);
        const example = LIST_BLOCKS[name]!;
        if (!ts.isArrowFunction(f)) {
            const called = ts.isIdentifier(f) || ts.isPropertyAccessExpression(f);
            throw this.refuse("PTS0002", written, `Write ${name}'s function where it's given: ` +
                (called ? `${name}(${name === "reduce" ? "(all, x)" : "x"} => ${f.getText()}(${name === "reduce" ? "all, x" : "x"}))` : example));
        }
        if (f.modifiers?.length) throw this.refuse("PTS0002", f, `${name}'s function can't wait. Loop over the list with for...of, where await works.`);
        if (f.parameters.length > takes.length + 1) {
            throw this.refuse("PTS0002", f.parameters[takes.length + 1]!, `${name}'s function takes the item and its place. Name the list itself instead.`);
        }
        const names: string[] = [];
        const { block: outer, out, nested } = this, inner = new Out();
        this.scoped(() => {
            const [first] = f.parameters, byPlace = first && ts.isIdentifier(first.name) && !takes[0]!.list && EACH.has(name) && this.ctx.helpers.naming.isCompared(first);
            [...takes, { type: INT, given: true, rounded: false, list: undefined, none: false }].forEach((one, i) => {
                const p = f.parameters[i];
                if (!p) {
                    if (i < takes.length || byPlace) names.push(byPlace ? `purrAt${++this.temps}` : `purrUnused${++this.temps}`);
                    if (byPlace && i === takes.length) this.indexes.set(first, { at: names[i]!, there: "true" });
                    return;
                }
                if (!ts.isIdentifier(p.name) || p.initializer || p.dotDotDotToken) {
                    throw this.refuse("PTS0002", p, `${name}'s function takes plain names, like ${example}`);
                }
                if (one.given && this.assigned(p.name)) throw this.refuse("PTS0002", p.name, `${p.name.text} can't be changed. Copy it to a new variable first.`);
                names.push(one.list ? this.itemAt(p.name, one.type, one.list, one.rounded, one.none) : this.declare(p.name.text, one.type, p.name, one.rounded, one.given));
                if (byPlace && i === takes.length) this.indexes.set(first, { at: names[i]!, there: "true" });
            });
            this.block = { gives };
            this.out = inner;
            try {
                if (ts.isBlock(f.body)) this.each(f.body.statements, 0);
                else inner.line(0, `return ${gives(f.body)};`, f.body);
            } finally {
                this.block = outer;
                this.out = out;
                this.nested = nested;
            }
        });
        out.takeLost(inner);
        return `(${[...(before ? [before] : []), ...names].join(", ")}) { ${inner.written().map(line => line.trim()).join(" ")} }`;
    }

    /** Names `name` what `list` has at a place that Purr's block is given, and gives the name of that. */
    private itemAt(name: ts.Identifier, type: PType, list: string, rounded = false, none = false): string {
        const at = `purrAt${++this.temps}`;
        this.checkName(name.text, name);
        this.scopes[this.scopes.length - 1]!.set(name.text, { purr: `${list}[${at}]`, type, given: true, ...(rounded ? { rounded } : {}), ...(none ? { optional: noneIn(this.checker.getTypeAtLocation(name)) ?? "null", there: `${at} >= 0` } : {}) });
        this.indexes.set(name.parent, { at, there: none ? `${at} >= 0` : "true" });
        return at;
    }

    /** The lists and Maps whose own struct `node` gives: `this.cells` of `this.cells.find(...)`, both sides' of a `??`. */
    private ownersOf(node: ts.Expression): ts.Expression[] {
        const e = skipOuter(ts.isAsExpression(node) ? node.expression : node);
        if (ts.isConditionalExpression(e)) return [...this.ownersOf(e.whenTrue), ...this.ownersOf(e.whenFalse)];
        if (ts.isBinaryExpression(e)) return [...this.ownersOf(e.left), ...this.ownersOf(e.right)];
        return ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && ["get", "find"].includes(e.expression.name.text) ? this.listsOf(e.expression.expression) : [];
    }

    /** The lists whose structs a list has, itself the first: `this.cells` of `this.cells.filter(...)` and of a const of that. */
    private listsOf(node: ts.Expression): ts.Expression[] {
        let e = skipOuter(node);
        if (ts.isAsExpression(e)) e = skipOuter(e.expression);
        if (ts.isElementAccessExpression(e) || this.isGotten(e)) return [e];
        if (ts.isCallExpression(e)) {
            if (ts.isPropertyAccessExpression(e.expression) && REORDERS.has(e.expression.name.text)) return this.listsOf(e.expression.expression);
            return this.listsGiven(e);
        }
        if (ts.isArrayLiteralExpression(e)) return e.elements.flatMap(x => ts.isSpreadElement(x) ? this.listsOf(x.expression) : []);
        if (ts.isPropertyAccessExpression(e)) return this.ctx.helpers.callees(e).length ? this.listsGiven(e) : [e];
        if (!ts.isIdentifier(e)) return [];
        const made = this.checker.getSymbolAtLocation(e)?.valueDeclaration;
        return [e, ...made && ts.isVariableDeclaration(made) && made.initializer ? this.listsOf(made.initializer) : []];
    }

    private readonly giving = new Set<ts.Node>();
    /** ...of what the game's own method gives: `this.cells` of `this.low()`, which returns `this.cells.filter(...)`. */
    private listsGiven(call: ts.CallExpression | ts.PropertyAccessExpression): ts.Expression[] {
        if (this.giving.has(call)) return [];
        this.giving.add(call);
        const found = this.ctx.helpers.callees(call).flatMap(method => returnsOf(method).flatMap(r => this.listsOf(r)).flatMap(place => {
            if (!ts.isIdentifier(place)) return [place];
            const made = this.checker.getSymbolAtLocation(place)?.valueDeclaration; // One of its own is nobody else's
            const given = made && ts.isParameter(made) && ts.isCallExpression(call) ? call.arguments[(method as ts.MethodDeclaration).parameters.indexOf(made)] : undefined;
            return given ? this.listsOf(given) : [];
        }));
        this.giving.delete(call);
        return found;
    }

    /** What a place is by, whatever it's of: `this.cells`' field, a variable. */
    private placeName(place: ts.Expression): ts.Symbol | undefined {
        const e = skipOuter(place);
        return ts.isPropertyAccessExpression(e) || ts.isIdentifier(e) ? this.checker.getSymbolAtLocation(ts.isIdentifier(e) ? e : e.name) : undefined;
    }

    /**
     * `const cell = this.cells.find(...)!; this.cells[0]!.hp -= 1; this.sum += cell.hp;`: TypeScript's `cell` may be the one
     * that changed, and the match's is a copy from before. Refuses a copy read once what it's of may have changed.
     */
    private unchangedFrom(name: ts.Identifier, places: readonly ts.Expression[], root: ts.Node): void {
        for (const place of saysCopies ? [] : places) {
            const symbol = this.checker.getSymbolAtLocation(name), stale = symbol && this.ctx.helpers.staleOf(symbol, root, place);
            if (!stale) continue;
            const { waits } = stale;
            throw this.refuse("PTS0002", stale.use, `The match has ${name.text} as a copy of what ${place.getText()} holds, and ` +
                (waits ? `${fileLine(waits)} may change that one while line ${lineOf(stale.by)} waits, ` : `line ${lineOf(stale.by)} may have changed that one, `) +
                `which is ${name.text} itself in TypeScript. Read what you need of ${name.text} before that line, or look in ${place.getText()} again after it.`);
        }
    }

    /**
     * ...of what each turn over a copy has, which a turn before it may have changed: `for (const p of [...this.ps])`, `[this.a, this.b].map(p => ...)`.
     * `turn`: what each runs, with `name` for what it's of.
     */
    private unchangedTurns(turn: ts.Node, name: ts.Identifier, over: ts.Expression, by: string): void {
        if (saysCopies || this.classes.heldAt(over)) return; // (The list itself, or a variable, which is asked of where it's made)
        const symbol = this.checker.getSymbolAtLocation(name)!;
        for (const place of this.listsOf(over)) {
            const change = this.ctx.helpers.staleTurn(turn, symbol, place);
            if (change) throw this.refuse("PTS0002", change, `This changes what ${place.getText()} has, and ${by} goes over a copy of it. Loop over ${place.getText()} itself, and ask inside.`);
        }
        const told = this.ctx.helpers.naming.apart(name.parent as ts.VariableDeclaration | ts.ParameterDeclaration, (this.listedIn(over, true) ?? []).flatMap(e => this.picksOf(e)));
        if (told) throw this.refuse("PTS0002", told.by, `This changes ${told.place.getText()}, and ${by} goes over a copy of it. Change it before or after ${by}.`);
    }

    /** ...of `const row = high ? this.top : this.low`, a copy of the one it picks, and refuses a change of that, which TypeScript makes in the one it's of. */
    private unchangedPick(d: ts.VariableDeclaration): void {
        const told = !saysCopies && this.ctx.helpers.naming.apart(d, this.picksOf(d.initializer!));
        if (!told) return;
        // (What a method of the game's gives is named by its call)
        const own = told.place.pos >= d.pos && told.place.end <= d.end && told.place.getSourceFile() === d.getSourceFile();
        const name = d.name.getText(), place = own ? told.place.getText() : `what ${d.initializer!.getText()} gives`, key = own ? /^(.*)\.get\((.*)\)$/s.exec(place) : null;
        if (told.by === told.use) {
            throw this.refuse("PTS0002", told.use, `${name} is a copy of ${place} in the match, and in TypeScript this line changes that one itself. ` +
                (key ? `Put it back right after its changes: ${key[1]}.set(${key[2]}, ${name});` : !own ? `Change it where it's kept, like this.items${told.use.getText().slice(name.length)};`
                    : `Change it where it's kept, in an if and an else: ${place}${told.use.getText().slice(name.length)};`));
        }
        const does = ts.isAwaitExpression(told.by) ? `other code may change that one while line ${lineOf(told.by)} waits` : `line ${lineOf(told.by)} may have changed that one`;
        throw this.refuse("PTS0002", told.use, `The match has ${name} as a copy of ${place}, and ${does}, which is ${name} itself in TypeScript. ` +
            `Read what you need of ${name} before that line, or pick it again after it.`);
    }

    /** What `[this.top, this.low][i]` is one of, or any other way to take one out of a list written there. `whole`: what that list itself has. Null for any other `node`. */
    private listedIn(node: ts.Expression, whole = false): ts.Expression[] | null {
        let e = skipOuter(node);
        const method = (of: ReadonlySet<string>): ts.Expression | null => ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && of.has(e.expression.name.text) ? e.expression.expression : null;
        if (!whole) {
            const on = ts.isElementAccessExpression(e) ? e.expression : method(PICKS);
            if (!on) return null;
            e = skipOuter(on);
        }
        for (let on = method(REORDERS); on; on = method(REORDERS)) e = skipOuter(on);
        if (ts.isAsExpression(e)) e = skipOuter(e.expression);
        return ts.isArrayLiteralExpression(e) ? e.elements.filter(x => !ts.isSpreadElement(x)) : null;
    }

    /** The places whose list, Map or Set `node` may give, where it picks one: both sides' of a `? :` or a `??`, and what a method of the game's gives back. */
    private picksOf(node: ts.Expression): ts.Expression[] {
        const e = skipOuter(ts.isAsExpression(node) ? node.expression : node);
        if (ts.isConditionalExpression(e)) return [...this.picksOf(e.whenTrue), ...this.picksOf(e.whenFalse)];
        if (ts.isBinaryExpression(e)) return e.operatorToken.kind === ts.SyntaxKind.QuestionQuestionToken ? [...this.picksOf(e.left), ...this.picksOf(e.right)] : [];
        const listed = this.listedIn(e);
        if (listed) return listed.flatMap(x => this.picksOf(x));
        const place = this.classes.heldAt(e);
        if (place) return [place];
        if (!ts.isCallExpression(e) || this.giving.has(e)) return [];
        this.giving.add(e);
        const found = this.ctx.helpers.callees(e).flatMap(method => returnsOf(method).flatMap(r => this.picksOf(r)).flatMap(place => this.pickedFrom(place, method, e)));
        this.giving.delete(e);
        return found;
    }

    /** What `place`, which `method` gives back, is to the `call` of it: nothing of the caller's where it's in a variable of the method's own, and what it was given for a parameter. */
    private pickedFrom(place: ts.Expression, method: ts.Node, call: ts.CallExpression): ts.Expression[] {
        let of = skipOuter(place);
        for (let named = this.named(of); ; named = this.named(of)) {
            if (named) of = skipOuter(named.of);
            else if (ts.isElementAccessExpression(of) || ts.isPropertyAccessExpression(of) && !this.classes.isReference(of.expression)) of = skipOuter(of.expression);
            else if (ts.isCallExpression(of) && ts.isPropertyAccessExpression(of.expression)) of = skipOuter(of.expression.expression);
            else break;
        }
        const made = ts.isIdentifier(of) ? this.checker.getSymbolAtLocation(of)?.valueDeclaration : undefined;
        if (!made) return [place];
        const given = ts.isParameter(made) ? call.arguments[(method as ts.MethodDeclaration).parameters.indexOf(made)] : undefined;
        if (given) return this.picksOf(given);
        return ts.isVariableDeclaration(made) && made.initializer && of === skipOuter(place) ? this.picksOf(made.initializer).flatMap(p => this.pickedFrom(p, method, call)) : [];
    }

    /** The list whose structs `node`'s list has too, in TypeScript: `[...cells]`, `[...cells, more]` and `cells.filter(...)` of `cells`. */
    private sharedFrom(node: ts.Expression): string | null {
        const e = skipOuter(node);
        if (ts.isArrayLiteralExpression(e)) {
            const spread = e.elements.find(ts.isSpreadElement);
            return spread ? this.sharedFrom(spread.expression) ?? (this.isNewCopy(e) ? null : spread.expression.getText()) : null;
        }
        if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && ["filter", "slice", "sort", "toSorted", "reverse", "toReversed"].includes(e.expression.name.text)) {
            const from = e.expression.expression;
            return this.sharedFrom(from) ?? (ts.isCallExpression(skipOuter(from)) || this.isNewCopy(skipOuter(from)) ? null : from.getText());
        }
        return ts.isCallExpression(e) || ts.isPropertyAccessExpression(e) && this.ctx.helpers.callees(e).length ? this.listsGiven(e)[0]?.getText() ?? null : null;
    }

    /** Whether `e` copies what a method of the game gives, `[...this.make(3)]`, which is nobody else's unless that gives a list's own. */
    private isNewCopy(e: ts.Expression): boolean {
        return ts.isArrayLiteralExpression(e) && e.elements.length === 1 && e.elements.every(one => ts.isSpreadElement(one) && ts.isCallExpression(skipOuter(one.expression)) && this.ctx.helpers.callees(skipOuter(one.expression) as ts.CallExpression).length > 0);
    }

    /** The line that puts the list `list`, of `of`, in the order the call `node` gives. `places`: the list that `list` has the places in, of what the order is asked of. */
    private sortLine(list: string, of: PType, node: ts.CallExpression, places?: string): string {
        if (!sorts((node.expression as ts.PropertyAccessExpression).name.text)) {
            this.args(node, 0);
            const n = ++this.temps, other = `${list}[${list}.count - 1 - purrTurn${n}]`;
            return `for (mut int purrTurn${n} = 0; purrTurn${n} < ${list}.count / 2; purrTurn${n}++) { ${places ? "int" : purrType(of)} purrOne${n} = ${list}[purrTurn${n}]; ${list}[purrTurn${n}] = ${other}; ${other} = purrOne${n}; }`;
        }
        const [by] = node.arguments;
        if (!by && of.k === "text") return `${list}.Sort(purrA, purrB) { return purrA.CompareTo(purrB) < 0; }`;
        if (node.arguments.length !== 1 || !by || !ts.isArrowFunction(by) || by.parameters.length !== 2
            || !by.parameters.every(p => ts.isIdentifier(p.name))) {
            throw this.refuse("PTS0002", node, "Use a numeric comparison like items.sort((a, b) => a - b). Strings also support sort().");
        }
        const body = ts.isBlock(by.body) && by.body.statements.length === 1 && ts.isReturnStatement(by.body.statements[0]!)
            ? by.body.statements[0].expression : ts.isBlock(by.body) ? undefined : by.body;
        if (!body) throw this.refuse("PTS0002", by.body, "sort needs a function that returns one value: (a, b) => a.hp - b.hp");
        let order = "";
        const [a, b] = by.parameters.map(p => (p.name as ts.Identifier).text) as [string, string];
        this.scoped(() => {
            const [pa, pb] = [a, b].map((name, i) => {
                const at = by.parameters[i]!.name as ts.Identifier;
                return places ? this.itemAt(at, of, places) : this.declare(name, of, at, false, true);
            });
            const value = this.expression(body);
            if (!isNumber(value.type)) throw this.refuse("PTS0002", body, "sort's function must return a number: (a, b) => a.hp - b.hp");
            // a.hp - b.hp of i32s is under 0 where a.hp is under b.hp, and taken away could pass what an i32 holds
            const less = value.less ?? beside({ ...value, code: this.operand(value, FLOAT, body, value.strength) }, "<", "0").code;
            order = `${list}.Sort(${pa}, ${pb}) { return ${less}; }`;
        });
        return order;
    }

    /** A statement that changes a list where it is: push, pop, splice, sort, `length = 0`. */
    private listChange(node: ts.CallExpression | null, place: ts.Expression, name: string, statement: ts.Node,
                       indent: number, into?: string, args: readonly ts.Expression[] = node?.arguments ?? []): void {
        this.staysDuring(place, name === "splice" ? givenToCut(args) : args);
        // this.bags[this.next()]!.items.pop(): the lines that do it find the list more than once
        if ((name !== "push" || args.length > 1 || args.some(ts.isSpreadElement)) && !this.placed(place)) this.holdStill(place);
        const target = this.target(place);
        if (target.type.k !== "list") throw this.refuse("PTS0002", place, `${spoken(target.type)} isn't a list`);
        this.inOwn(node ?? statement, place);
        const of = target.type.of;
        if (target.kind === "plain") {
            const local = ts.isIdentifier(skipOuter(place)) ? this.find((skipOuter(place) as ts.Identifier).text) : undefined;
            if (local?.given && !this.givesBack(place)) {
                throw this.refuse("PTS0002", place, `List parameters are copies. Change the field directly, or copy ${place.getText()} first.`);
            }
        }
        // What it's done to: the list itself, or its field in an Edit of another entity's component
        const n = ++this.temps;
        const list = target.kind === "plain" ? target.code : `purrEdit${n}.${target.field}`;
        const lines: string[] = [], maybe = into && [...this.scopes.at(-1)!.values()].find(l => l.purr === into)?.type.k === "maybe" ? `if (${list}.count > 0) ` : "";
        const at = (e: ts.Expression) => {
            let index = this.index(e);
            if (/^\d+$/.test(index)) return index;
            if (!/^-?[\w.]+$/.test(index)) { // Worked out once: a search (findIndex), or a draw of a random number
                this.out.line(indent, `int purrValue${n} = ${index};`, statement);
                index = `purrValue${n}`;
            }
            // TypeScript's place under 0 counts from the end
            return `(${index} < 0 ? Math.Max(${list}.count + ${index}, 0) : ${index})`;
        };
        switch (name) {
        case "push": {
            if (!args.length) throw this.refuse("PTS0002", node!, "push needs a value");
            if (args.some(ts.isSpreadElement)) { // push(...more): every item there is by then, whichever list it's from
                const more = this.listJoined(args, target.type);
                this.notHalved(target.type, () => args.reduce<Halved | null>((found, a) => found ?? this.ctx.sharing.halvedBy(node!, a), null));
                lines.push(`List<${purrType(of)}> purrMore${n} = ${more.code};`, `foreach (${purrType(of)} purrItem in purrMore${n}) ${list}.Add(purrItem);`);
                break;
            }
            // push(1, this.items.length): every one of them is worked out before the first goes in
            const kept = this.placeName(place), first = args.slice(1).some(a => callsIn(a) || !!kept && this.ctx.helpers.readIn(a, kept));
            const adds = args.map((a, i) => {

                let value = this.stored(a, of);
                this.notHalved(of, () => this.ctx.sharing.halvedBy(node!, a));
                if (first && !/^[\d.]+$/.test(value)) {
                    lines.push(`${purrType(of)} purrPut${n}_${i} = ${value};`);
                    value = `purrPut${n}_${i}`;
                }
                return `${list}.Add(${value});`;
            });
            lines.push(...adds);
            break;
        }
        case "pop":
            this.args(node!, 0);
            if (into) lines.push(`${maybe}${into} = ${list}[${list}.count - 1];`);
            lines.push(`${list}.RemoveAt(${list}.count - 1);`);
            break;
        case "shift":
            this.args(node!, 0);
            if (into) lines.push(`${maybe}${into} = ${list}[0];`);
            lines.push(`${list}.RemoveAt(0);`);
            break;
        case "splice": {
            const count = args[1] ? this.expression(args[1], INT) : null;
            if (args.length === 2 && count?.whole === 1) {
                lines.push(`${list}.RemoveAt(${at(args[0]!)});`);
            } else if (args.length === 3 && count?.whole === 0 && !ts.isSpreadElement(args[2]!)) {
                lines.push(`${list}.Insert(${at(args[0]!)}, ${this.stored(args[2]!, of)});`);
                this.notHalved(of, () => this.ctx.sharing.halvedBy(node!, args[2]!));
            } else {
                const [from, some, ...put] = args, isSpread = put.some(ts.isSpreadElement);
                if (!from || args.slice(0, 2).some(ts.isSpreadElement)) throw this.refuse("PTS0002", node!, "splice can't take ... here. Insert each item with items.splice(i, 0, x).");
                if ((put.length > 1 || isSpread) && ["struct", "list"].includes(valueOf(of).k)) throw this.refuse("PTS0002", node!, "Only one object can be inserted at a time. Write a line for each.");
                // (All that it's given is worked out before the list changes)
                lines.push(`int purrAt${n} = ${this.index(from)};`, ...some && count?.whole !== 0 ? [`int purrSome${n} = ${this.index(some)};`] : []);
                if (isSpread) lines.push(`List<${purrType(of)}> purrMore${n} = ${this.listJoined(put, target.type).code};`);
                put.forEach((e, i) => {
                    if (!isSpread) lines.push(`${purrType(of)} purrPut${n}_${i} = ${this.stored(e, of)};`);
                    this.notHalved(of, () => this.ctx.sharing.halvedBy(node!, e));
                });
                lines.push(`int purrFrom${n} = purrAt${n} < 0 ? Math.Max(${list}.count + purrAt${n}, 0) : Math.Min(purrAt${n}, ${list}.count);`);
                if (count?.whole !== 0) lines.push(`for (mut int purrGone${n} = ${some ? `Math.Min(purrSome${n}, ${list}.count - purrFrom${n})` : `${list}.count - purrFrom${n}`}; purrGone${n} > 0; purrGone${n}--) ${list}.RemoveAt(purrFrom${n});`);
                if (isSpread) lines.push(`for (mut int purrNext${n} = 0; purrNext${n} < purrMore${n}.count; purrNext${n}++) ${list}.Insert(purrFrom${n} + purrNext${n}, purrMore${n}[purrNext${n}]);`);
                else put.forEach((_, i) => lines.push(`${list}.Insert(purrFrom${n}${i ? ` + ${i}` : ""}, purrPut${n}_${i});`));
            }
            break;
        }
        case "fill": {
            const [value, from, to] = args, place = (e: ts.Expression | undefined, named: string, or: string): string => {
                if (e) lines.push(`int ${named} = ${this.index(e)};`);
                return e ? `(${named} < 0 ? ${list}.count + ${named} : ${named})` : or;
            };
            if (!value || args.some(ts.isSpreadElement)) throw this.refuse("PTS0002", node!, "fill needs a value, like items.fill(0)");
            if (!VALUES.has(valueOf(of).k)) throw this.refuse("PTS0002", node!, "fill puts one object in every place. Set each place in a loop.");
            lines.push(`${purrType(of)} purrPut${n} = ${this.stored(value, of)};`);
            const start = place(from, `purrFrom${n}`, "0"), end = place(to, `purrTo${n}`, `${list}.count`);
            lines.push(`for (mut int purrPlace${n} = ${from ? `Math.Max(${start}, 0)` : start}; purrPlace${n} < ${to ? `Math.Min(${end}, ${list}.count)` : end}; purrPlace${n}++) ${list}[purrPlace${n}] = purrPut${n};`);
            break;
        }
        case "sort": case "reverse":
            lines.push(this.sortLine(list, of, node!));
            break;
        case "clear":
            lines.push(`${list}.Clear();`);
            break;
        default:
            throw this.refuse("PTS0002", node?.expression ?? place, `Lists don't support ${name} in simulated code`);
        }
        this.changeAt(target, n, indent, statement, () => lines);
    }

    /** `this.hand.push(...this.deck.splice(0, 4))`: a `splice` in the middle of a line, which gives what it takes out. */
    private cutOut(node: ts.CallExpression, place: ts.Expression, of: PType, isWhole: boolean): Value {
        const [from, some, ...put] = node.arguments, on = skipOuter(place), call = ts.isCallExpression(on) && ts.isPropertyAccessExpression(on.expression) && this.isList(on.expression.expression) ? on.expression.name.text : "";
        if (from && !put.length && (ts.isArrayLiteralExpression(on) || NEW_LISTS.has(call) || ORDERS.has(call) && this.sortOfCopy(on))) { // [...this.deck].sort(...).splice(0, 3)
            const list = this.expression(place);
            this.support.add("purrTaken").add("purrTakenOf");
            return { code: `purrTakenOf<${purrType(of)}>(${[list.code, this.index(from), some ? this.index(some) : "2147483647"].join(", ")})`, type: { k: "list", of }, ...isWhole ? { rounded: true } : {} };
        }
        this.staysDuring(place, node.arguments);
        const target = this.target(place), local = ts.isIdentifier(skipOuter(place)) ? this.find((skipOuter(place) as ts.Identifier).text) : undefined;
        if (target.kind !== "plain" || target.guard || local?.given || !from || node.arguments.slice(0, 2).some(ts.isSpreadElement) || put.length && !VALUES.has(valueOf(of).k)) {
            throw this.refuse("PTS0002", node, `Keep what splice gives in a variable first: const ${takesOne(node) ? "[item]" : "cut"} = ${node.getText()};`);
        }
        this.notHadStill(node);
        const type: PType = { k: "list", of }, given = [target.code, this.index(from), some ? this.index(some) : "2147483647"], by = put.length ? "purrTakenFor" : "purrTaken";
        if (put.length) given.push(put.some(ts.isSpreadElement) ? this.listJoined(put, type).code : `[${put.map(e => this.stored(e, of)).join(", ")}]`);
        this.support.add("purrTaken").add(by);
        return { code: `${by}<${purrType(of)}>(${given.join(", ")})`, type, ...isWhole ? { rounded: true } : {} };
    }

    /** A Map's methods read in expression position: `has(k)`, `get(k)`, and `delete(k)` on a plain map. */
    private mapMethod(map: Value, name: string, node: ts.CallExpression, place: ts.Expression): Value {
        const type = map.type as { k: "map"; key: PType; value: PType };
        switch (name) {
        case "has": {
            const [keyExpr] = this.args(node, 1);
            const key = this.coerce(this.expression(keyExpr!, type.key), type.key, keyExpr!);
            return { code: map.keyed ? `${map.keyed.has}(${key})` : `${map.code}.Has(${key})`, type: BOOL };
        }
        case "get": {
            const [keyExpr] = this.args(node, 1);
            const key = this.coerce(this.expression(keyExpr!, type.key), type.key, keyExpr!);
            return { code: map.keyed ? `${map.keyed.get}(${key})` : `${map.code}.Get(${key})`, type: type.value, optional: true };
        }
        case "delete": {
            const target = this.target(place);
            if (target.kind !== "plain") {
                throw this.refuse("PTS0002", node, "Put delete on another entity's Map on its own line: other.scores.delete(k);");
            }
            const local = ts.isIdentifier(skipOuter(place)) ? this.find((skipOuter(place) as ts.Identifier).text) : undefined;
            if (local?.given && !this.givesBack(place)) {
                throw this.refuse("PTS0002", place, `Map parameters are copies. Change the field directly, or copy ${place.getText()} first.`);
            }
            const [keyExpr] = this.args(node, 1);
            const key = this.coerce(this.expression(keyExpr!, type.key), type.key, keyExpr!);
            return { code: `${target.code}.Remove(${key})`, type: BOOL };
        }
        case "set": case "clear":
            throw this.refuse("PTS0002", node, `Put ${this.chainOf(node) ?? `${node.getText()};`} on its own line because it changes the Map`);
        case "entries": case "keys": case "values":
            throw this.refuse("PTS0002", node, `Loop over a Map's ${name}() with for (const [k, v] of map)`);
        }
        throw this.refuse("PTS0002", node.expression, `Maps don't support ${name}. Use size, get, set, has, delete, clear or for...of.`);
    }

    /** A Set's methods read in expression position: `has(k)`, and `delete(k)` on a plain set. */
    private setMethod(set: Value, name: string, node: ts.CallExpression, place: ts.Expression): Value {
        const type = set.type as { k: "set"; of: PType };
        switch (name) {
        case "has": {
            const [keyExpr] = this.args(node, 1);
            const key = this.coerce(this.expression(keyExpr!, type.of), type.of, keyExpr!);
            return { code: `${set.code}.Has(${key})`, type: BOOL };
        }
        case "delete": {
            const target = this.target(place);
            if (target.kind !== "plain") {
                throw this.refuse("PTS0002", node, "Put delete on another entity's Set on its own line: other.opened.delete(k);");
            }
            const local = ts.isIdentifier(skipOuter(place)) ? this.find((skipOuter(place) as ts.Identifier).text) : undefined;
            if (local?.given && !this.givesBack(place)) {
                throw this.refuse("PTS0002", place, `Set parameters are copies. Change the field directly, or copy ${place.getText()} first.`);
            }
            const [keyExpr] = this.args(node, 1);
            const key = this.coerce(this.expression(keyExpr!, type.of), type.of, keyExpr!);
            return { code: `${target.code}.Remove(${key})`, type: BOOL };
        }
        case "add": case "clear":
            throw this.refuse("PTS0002", node, `Put ${this.chainOf(node) ?? `${node.getText()};`} on its own line because it changes the Set`);
        case "keys": case "values":
            throw this.refuse("PTS0002", node, "Loop over a Set with for (const k of set)");
        }
        throw this.refuse("PTS0002", node.expression, `Sets don't support ${name}. Use size, add, has, delete, clear or for...of.`);
    }

    /** A statement that changes a Map in place: `set(k, v)`, `delete(k)`, `clear()`. */
    private mapChange(node: ts.CallExpression, place: ts.Expression, name: string, statement: ts.Node, indent: number): void {
        this.staysDuring(place, node.arguments);
        const target = this.target(place);
        if (target.type.k !== "map") throw this.refuse("PTS0002", place, `${spoken(target.type)} isn't a Map`);
        this.inOwn(node, place);
        if (target.kind === "plain") {
            const local = ts.isIdentifier(skipOuter(place)) ? this.find((skipOuter(place) as ts.Identifier).text) : undefined;
            if (local?.given && !this.givesBack(place)) {
                throw this.refuse("PTS0002", place, `Map parameters are copies. Change the field directly, or copy ${place.getText()} first.`);
            }
        }
        const n = ++this.temps;
        const map = target.kind === "plain" ? target.code : `purrEdit${n}.${target.field}`;
        let line: string;
        if (name === "set") {
            const [keyExpr, valExpr] = this.args(node, 2);
            const key = this.coerce(this.expression(keyExpr!, target.type.key), target.type.key, keyExpr!);
            const valVal = this.expression(valExpr!, target.type.value);
            this.notShared(valExpr!, valVal);
            this.notHalved(valVal.type, () => this.ctx.sharing.halvedBy(node, valExpr!));
            const val = this.coerce(valVal, target.type.value, valExpr!);
            line = `${map}[${key}] = ${val};`;
        } else if (name === "delete") {
            const [keyExpr] = this.args(node, 1);
            const key = this.coerce(this.expression(keyExpr!, target.type.key), target.type.key, keyExpr!);
            line = `${map}.Remove(${key});`;
        } else {
            this.args(node, 0);
            line = `${map}.Clear();`;
        }
        this.changeAt(target, n, indent, statement, () => [line]);
    }

    /** A statement that changes a Set in place: `add(k)`, `delete(k)`, `clear()`. */
    private setChange(node: ts.CallExpression, place: ts.Expression, name: string, statement: ts.Node, indent: number): void {
        this.staysDuring(place, node.arguments);
        const target = this.target(place);
        if (target.type.k !== "set") throw this.refuse("PTS0002", place, `${spoken(target.type)} isn't a Set`);
        this.inOwn(node, place);
        if (target.kind === "plain") {
            const local = ts.isIdentifier(skipOuter(place)) ? this.find((skipOuter(place) as ts.Identifier).text) : undefined;
            if (local?.given && !this.givesBack(place)) {
                throw this.refuse("PTS0002", place, `Set parameters are copies. Change the field directly, or copy ${place.getText()} first.`);
            }
        }
        const n = ++this.temps;
        const set = target.kind === "plain" ? target.code : `purrEdit${n}.${target.field}`;
        let line: string;
        if (name === "add") {
            const [keyExpr] = this.args(node, 1);
            const key = this.coerce(this.expression(keyExpr!, target.type.of), target.type.of, keyExpr!);
            line = `${set}.Add(${key});`;
        } else if (name === "delete") {
            const [keyExpr] = this.args(node, 1);
            const key = this.coerce(this.expression(keyExpr!, target.type.of), target.type.of, keyExpr!);
            line = `${set}.Remove(${key});`;
        } else {
            this.args(node, 0);
            line = `${set}.Clear();`;
        }
        this.changeAt(target, n, indent, statement, () => [line]);
    }

    /**
     * A list, Map or Set put whole in a place (a variable, a field, a return): TypeScript would share it, where the
     * match puts a copy, so it's a new container or a copy written as one (`[...items]`, `new Map(m)`, `new Set(s)`).
     */
    private notShared(node: ts.Expression, value: Value, named = false, asked = true): void {
        if (saysCopies || value.type.k !== "list" && value.type.k !== "map" && value.type.k !== "set" && value.type.k !== "struct") return;
        if (value.type.k === "struct" && this.ctx.helpers.isSettled(value.type.of)) return;
        let e = skipOuter(node);
        while (ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) e = skipOuter(e.expression);
        if (nothing(e)) return;
        // Whether the two are ever told apart is Sharing's to say, of what goes in a place
        const held = asked ? this.classes.heldAt(e) : null, constant = this.classes.outside.root(e);
        if (held && (constant || !(ts.isIdentifier(held) && !this.find(held.text))) && this.goesInPlace(node)) return;
        const source = this.classes.outside.source(e);
        if (source && !this.classes.outside.changed(source.constant, [source.at], true)) return; // (Nothing ever changes it, so the match's copy is as good)
        if (ts.isConditionalExpression(e)) {
            this.notShared(e.whenTrue, value, named);
            this.notShared(e.whenFalse, value, named);
            return;
        }
        if (ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.QuestionQuestionToken) {
            // map.get(key) ?? fallback, put whole in a place: the Map's own value where there is one
            if (value.type.k === "struct" && !named && this.mapValue(e.left)) {
                throw this.refuse("PTS0002", node, `Simulated code can't share ${spoken(value.type)}: the match would keep a copy where TypeScript keeps the ` +
                    `${this.ownerOf(e.left)}'s own. Say the copy with { ...(${e.getText()}) }.`);
            }
            this.notShared(e.left, value, named);
            this.notShared(e.right, value, named);
            return;
        }
        if (value.type.k === "struct" && this.mapValue(e)) {
            // A variable may name it, and is then only read (`variable`); anywhere else it would be the same struct twice
            if (named) return;
            if (value.type.of.plain) {
                throw this.refuse("PTS0002", node, `Simulated code can't share ${spoken(value.type)}: the match would keep a copy where TypeScript keeps the ` +
                    `${this.ownerOf(e)}'s own. Use ${e.getText()} directly, or make another with new ${madeOf(value.type.of)}(...).`);
            }
            throw this.refuse("PTS0002", node, `Simulated code can't share ${spoken(value.type)}: the match would keep a copy where TypeScript keeps the ` +
                `${this.ownerOf(e)}'s own. Say the copy with { ...${e.getText()}${ts.isCallExpression(e) && /\.reduce$/.test(e.expression.getText()) ? "" : "!"} }.`);
        }
        if (ts.isArrayLiteralExpression(e) || ts.isObjectLiteralExpression(e) || ts.isCallExpression(e) || ts.isNewExpression(e)) return;
        if (this.listedIn(e)?.every(x => !this.picksOf(x).length) && !this.holdersOf(e).length) return; // ([[1, 0], [0, 1]] as const)[i]: new, all of them
        if (ts.isPropertyAccessExpression(e) && this.navOf(e.expression)) return; // Its corners: a new list each time they're read
        if (value.type.k === "struct" && value.type.of.plain) {
            const name = madeOf(value.type.of);
            if (e.kind === ts.SyntaxKind.NullKeyword) return;
            const local = ts.isIdentifier(e) ? this.find(e.text) : undefined;
            const isParameter = this.method.params.some(p => p.node === this.checker.getSymbolAtLocation(e)?.valueDeclaration);
            const gives = ts.isIdentifier(e) && local && !local.row && !local.element && !local.optional && !local.shares && (!local.given || isParameter)
                ? this.ctx.helpers.givenAway(e) : null;
            if (gives && !gives.after) return; // changeState(next) { this.state = next; }: nothing names it after, so the match's copy is the one
            if (gives) {
                const line = lineOf(gives.after!);
                throw this.refuse("PTS0002", node, `The match copies ${e.getText()} here, and line ${line} still uses it, where TypeScript has one object in both places. ` +
                    (ts.isBinaryExpression(node.parent) && node.parent.right === node ? `Do this last, or use ${node.parent.left.getText()} from here on.`
                        : `Do this last, or read what you need of ${e.getText()} first.`));
            }
            throw this.refuse("PTS0002", node, `Simulated code can't share ${spoken(value.type)}: the match would keep a copy where TypeScript keeps the ` +
                (e.kind === ts.SyntaxKind.ThisKeyword ? `same one. Give a new ${name}(...) instead.` : `same one. Use ${e.getText()} directly, or make another with new ${name}(...).`));
        }
        if (value.type.k === "struct") {
            throw this.refuse("PTS0002", node, `Simulated code can't share ${spoken(value.type)}: the match would keep a copy where TypeScript keeps the ` +
                `same one. Say the copy with { ...${e.getText()} }, or use ${e.getText()} directly.`);
        }
        const copyHint = value.type.k === "list" ? `[...${e.getText()}]`
            : value.type.k === "map" ? `new Map(${e.getText()})` : `new Set(${e.getText()})`;
        throw this.refuse("PTS0002", node, `Simulated code can't share a ${value.type.k}. Copy it with ${copyHint}, or use ${e.getText()} directly.`);
    }

    /** Whether `node` goes in a place that Sharing looks at (notHalved): a variable, an assignment's, a `push`'s, a `set`'s, itself or in a new list or struct. */
    private goesInPlace(node: ts.Expression): boolean {
        for (let at: ts.Node = node; ; at = at.parent) {
            const up = at.parent;
            if (ts.isParenthesizedExpression(up) || ts.isNonNullExpression(up) || ts.isAsExpression(up) || ts.isSatisfiesExpression(up) || ts.isArrayLiteralExpression(up)
                || ts.isObjectLiteralExpression(up) || ts.isPropertyAssignment(up) || ts.isShorthandPropertyAssignment(up) || ts.isConditionalExpression(up) && at !== up.condition
                || ts.isBinaryExpression(up) && up.operatorToken.kind === ts.SyntaxKind.QuestionQuestionToken) continue;
            if (ts.isBinaryExpression(up)) return up.operatorToken.kind === ts.SyntaxKind.EqualsToken && up.right === at;
            if (ts.isVariableDeclaration(up) || ts.isPropertyDeclaration(up)) return true;
            if (!ts.isCallExpression(up) || !ts.isPropertyAccessExpression(up.expression) || up.expression === at) return false;
            const on = up.expression.expression, name = up.expression.name.text;
            return this.isList(on) && (name === "push" || name === "splice") || !!this.isMap(on) && name === "set";
        }
    }

    /** What holds the value `node` gives (mapValue): "Map" or "list". */
    private ownerOf(node: ts.Expression): string {
        return this.ownStructs.has(skipOuter(node)) ? "list" : "Map";
    }

    /** Whether `node` is a Map's `get(key)` or a list's `find(...)`: in TypeScript the value it holds, not a copy of it. */
    private mapValue(node: ts.Expression): boolean {
        const e = skipOuter(node);
        return this.ownStructs.has(e) || ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "get"
            && this.isMap(e.expression.expression);
    }

    /** Whether what `node` gives may be a Map's own value: its `get(key)`, or one side of a `?:` or a `??` that is. */
    private holdsMapValue(node: ts.Expression): boolean {
        if (saysCopies) return false;
        let e = skipOuter(node);
        while (ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) e = skipOuter(e.expression);
        if (ts.isConditionalExpression(e)) return this.holdsMapValue(e.whenTrue) || this.holdsMapValue(e.whenFalse);
        if (ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.QuestionQuestionToken) {
            return this.holdsMapValue(e.left) || this.holdsMapValue(e.right);
        }
        return this.mapValue(e);
    }

    /** A value put in a list (push, splice, a literal's item): a struct is new there, or a copy written as one. */
    private stored(node: ts.Expression, type: PType): string {
        const value = this.expression(node, type);
        if (value.type.k === "struct") this.notShared(node, value);
        return this.coerce(value, type, node);
    }

    /** Refuses a new list or struct of `type` with objects in it that another place has too, once anything changes one (Sharing). */
    private notHalved(type: PType, found: () => Halved | null): void {
        type = valueOf(type);
        if (saysCopies || type.k !== "list" && type.k !== "map" && type.k !== "set" && type.k !== "struct") return;
        const halved = found();
        if (halved) throw this.refuse("PTS0002", halved.at, halved.said);
    }

    /** ...given as the parameter `at` of what `e`'s call may run, `bodies`. */
    private notHalvedGiven(e: ts.Expression, type: PType, bodies: readonly ts.Node[], at: number): void {
        let call: ts.Node = e.parent;
        while (ts.isParenthesizedExpression(call)) call = call.parent;
        this.notHalved(type, () => this.ctx.sharing.halvedGiven(call, e, bodies, at));
    }

    /**
     * The argument `e` for the parameter `at` of what a call may run, `bodies`: where one keeps an object of a plain class
     * (`changeState(next)`), it is given up here, as it would be the same one in two places.
     */
    private handed(e: ts.Expression, type: PType, bodies: readonly ts.Node[], at: number): string {
        const value = this.expression(e, type), place = type;
        type = valueOf(type);
        // (One that a place or a variable has is notHalvedGiven's, where what is called changes only what it put it in)
        if (type.k === "struct" && type.of.plain && bodies.some(b => this.ctx.helpers.keeps(b, at))
            && (!this.classes.heldAt(e) || bodies.some(b => this.ctx.helpers.changesGiven(b, at)))) this.notShared(e, value);
        if (["struct", "list", "map", "set"].includes(type.k)) {
            this.unchangedIn(e, bodies, at);
            this.unchangedByLater(e, e.parent);
        }
        this.notHalvedGiven(e, type, bodies, at);
        return this.coerce(value, place, e);
    }

    /** Refuses `go(this.items)` where what `go` runs changes this.items and then reads what it was given: a copy, which has them as they were. */
    private unchangedIn(e: ts.Expression, bodies: readonly ts.Node[], at: number): void {
        const given = skipOuter(e);
        for (const { place, kept, least } of this.placesOf(given)) {
            // A variable of this method's is changed by no other, so only by what comes after a call that nothing waits for
            const field = !!(kept.flags & ts.SymbolFlags.Property), after = field ? null : this.changedAfter(e, kept, least);
            for (const body of field || after ? bodies : []) {
                const stale = this.ctx.helpers.staleParameter(body, at, field ? kept : null, least);
                if (!stale) continue;
                const by = after ?? (ts.isAwaitExpression(stale.by) ? this.ctx.helpers.whileWaiting(kept, least) : null);
                throw this.refuse("PTS0002", e, `The match gives a copy of ${given.getText()} here, and ` +
                    (by ? `${fileLine(by)} changes the one it's of while ${fileLine(stale.by)} waits, before ` : `${fileLine(stale.by)} changes the one it's of before `) +
                    `${fileLine(stale.use)} reads ${stale.use.getText()}, which is that one in TypeScript. ` +
                    (field ? `Read ${place.getText()} there instead, or read` : `Change ${place.getText()} before this call, or read`) + ` ${stale.use.getText()} before the ${by ? "wait" : "change"}.`);
            }
        }
    }

    /**
     * Refuses `add(this.bag[0]!, this.spend())` where what comes after `e` in the call changes what `e` is of: the match's
     * copy is from before that, and TypeScript's `add` has the one that changed.
     */
    private unchangedByLater(e: ts.Expression, call: ts.Node): void {
        while (ts.isParenthesizedExpression(call)) call = call.parent;
        const later = ts.isCallExpression(call) || ts.isNewExpression(call) ? call.arguments?.filter(a => a.pos >= e.end) ?? [] : [];
        if (!later.length) return;
        const given = skipOuter(e);
        for (const { kept, least } of this.placesOf(given)) {
            const by = later.find(a => this.ctx.helpers.changesIn(a, kept, least).length);
            if (by) throw this.refuse("PTS0002", e, `The match has a copy of ${given.getText()} from before ${by.getText()}, which changes the one it's of, ` +
                `and in TypeScript the call has that one. Do it on a line before: const first = ${by.getText()};`);
        }
    }

    /**
     * Refuses `this.bag[0]!.count = this.spend()`, and `this.bag[0]!.hit(this.spend())`, where what is worked out after the
     * object `on` may have another there, or none: TypeScript changes the one that was there before. `isSet`: an assignment, which
     * reads its place first by itself.
     */
    private staysDuring(on: ts.Expression, after: readonly ts.Expression[], isSet = false): void {
        const object = skipOuter(on);
        if (object.kind === ts.SyntaxKind.ThisKeyword || !after.some(a => this.acts(a))) return;
        if (!this.isList(object) && !this.isMap(object) && !this.isSet(object) && !this.classes.structAt(object)) return;
        const by = after.find(a => callsIn(a) && this.ctx.helpers.naming.movesIn(a, object));
        if (!by && !isSet) this.heldBefore(object, after);
        if (by) throw this.refuse("PTS0002", by, `${by.getText()} may put another where ${object.getText()} is, or take it away, and TypeScript changes the one that ` +
            `was there before. Do it on a line before: const first = ${by.getText()};`);
    }

    /** `this.bag[i]!.items.push(i++)`: which one it is is read before what comes `after` it is worked out. Whether that took a line. */
    private heldBefore(object: ts.Expression, after: readonly ts.Expression[]): boolean {
        const moved = this.movedIn(object, after);
        if (!moved) return false;
        if (!this.first(object) || this.leavesOut(object)) throw this.refuse("PTS0002", moved, `${moved.getText()} may change later in this line. Keep it in a variable first: const at = ${moved.getText()};`);
        this.holdStill(object);
        return true;
    }

    /** Whether a `?.` before the end of `e` may leave out what comes after it: `this.near?.rows[this.next()]`. */
    private mayNotRun(e: ts.Expression): boolean {
        for (let at = skipOuter(e); ts.isPropertyAccessExpression(at) || ts.isCallExpression(at) || ts.isElementAccessExpression(at); at = skipOuter(at.expression)) {
            if (this.guarding.has(at)) return false;
            if (at.questionDotToken) return true;
        }
        return false;
    }

    /** Whether an index in the place `e` that runs something may be left out by a `?.` before it. */
    private leavesOut(e: ts.Expression): boolean {
        return placesIn(e).some(p => this.acts(p) && this.mayNotRun(p.parent as ts.Expression));
    }

    /** What `object` is found by that may be another once what comes `after` it is worked out: `i` of `this.rows[i]![--i]`. */
    private movedIn(object: ts.Expression, after: readonly ts.Expression[]): ts.Expression | undefined {
        return placesIn(object).find((p, i, all) => !this.done.has(p) && this.mayMove(p, [...all.slice(i + 1), ...after]));
    }

    /** What `given` is, or is of: a field or a variable, and how deep in it a change is one of `given` (changesIn). */
    private placesOf(given: ts.Expression): { readonly place: ts.Expression; readonly kept: ts.Symbol; readonly least: number }[] {
        if (saysCopies) return [];
        const whole = this.wholesOf(given);
        return [...whole, ...this.holdersOf(given).filter(p => !whole.includes(p))].flatMap(place => {
            const kept = this.placeName(place);
            return kept ? [{ place, kept, least: whole.includes(place) ? 1 : 2 }] : [];
        });
    }

    /** The places that have `node` itself: a field, a variable, and what that names, `this.items` of `const items = this.items;`. */
    private wholesOf(node: ts.Expression): ts.Expression[] {
        const e = skipOuter(node);
        if (ts.isConditionalExpression(e)) return [...this.wholesOf(e.whenTrue), ...this.wholesOf(e.whenFalse)];
        if (ts.isPropertyAccessExpression(e)) return [e];
        if (!ts.isIdentifier(e)) return [];
        const made = this.checker.getSymbolAtLocation(e)?.valueDeclaration;
        return [e, ...made && ts.isVariableDeclaration(made) && made.initializer && made.end <= e.pos ? this.wholesOf(made.initializer) : []];
    }

    /** The lists and Maps that an object, or the objects of a list, are in: `this.cells` of `this.cells[0]`, and of a const made of what it holds. */
    private holdersOf(node: ts.Expression): ts.Expression[] {
        const e = skipOuter(node);
        if (ts.isElementAccessExpression(e)) return this.listsOf(e.expression);
        const made = ts.isIdentifier(e) ? this.checker.getSymbolAtLocation(e)?.valueDeclaration : undefined;
        if (made && ts.isVariableDeclaration(made)) {
            if (ts.isForOfStatement(made.parent.parent)) return this.listsOf(made.parent.parent.expression);
            if (made.initializer) return this.holdersOf(made.initializer);
        }
        const owners = this.ownersOf(e);
        return owners.length ? owners : ts.isCallExpression(e) ? this.listsOf(e) : [];
    }

    /** What changes the variable `kept` once the call that `e` is an argument of has begun, where that isn't awaited. */
    private changedAfter(e: ts.Expression, kept: ts.Symbol, least: number): ts.Node | null {
        let call: ts.Node = e.parent;
        while (ts.isParenthesizedExpression(call.parent)) call = call.parent;
        if (ts.isAwaitExpression(call.parent)) return null;
        let root: ts.Node = call;
        while (!ts.isFunctionLike(root)) root = root.parent;
        return runsAfter(call, root, this.ctx.helpers.changesIn(root, kept, least)) ?? null;
    }

    /**
     * `{ x: 1, y: 2 }` where a struct is expected: Purr's struct literal, every field given. `{ ...cell }` is a copy
     * of one, as `[...items]` is of a list.
     */
    private structLiteral(node: ts.ObjectLiteralExpression, want?: PType): Value {
        const value = want?.k === "shared" ? want : this.classes.shared.typeOf(this.checker, this.checker.getContextualType(node));
        if (value?.k === "shared" && objects[value.name]) return this.objectValue(node, value.name);
        let type = want?.k === "struct" ? want : null;
        if (!type) {
            const expected = this.classes.structExpected(this.checker.getContextualType(node), node);
            if (expected === null) throw new Refused(); // Said by the classes' reading of the type
            if (expected?.k === "struct") type = expected;
        }
        const alone = node.properties.length === 1 ? node.properties[0]! : null;
        if (!type && alone && ts.isSpreadAssignment(alone)) { // const mine = { ...slot }
            const copied = this.expression(alone.expression);
            if (copied.type.k === "struct" && !copied.type.of.plain && !copied.optional) return { code: this.coerce(copied, copied.type, alone.expression) + saidCopy, type: copied.type };
        } else if (!type) {
            const of = this.classes.structSpread(node); // const mine = { ...slot, count: 1 }
            if (of && !of.plain) type = { k: "struct", of };
        }
        if (!type) {
            throw this.refuse("PTS0001", node, whyNameless(this.checker, node));
        }
        const struct = type.of;
        const only = node.properties.length === 1 ? node.properties[0]! : null;
        if (struct.family && !(only && ts.isSpreadAssignment(only))) {
            throw this.refuse("PTS0002", node, `The match keeps which class ${articled(struct.said)} is of, so make one with new: new ${madeOf(struct)}(...)`);
        }
        const from = only && ts.isSpreadAssignment(only) ? this.classes.structAt(only.expression) : undefined, isOther = from && from !== struct && !from.plain && !struct.plain && !struct.family;
        if (only && ts.isSpreadAssignment(only) && !isOther) {
            return { code: this.coerce(this.expression(only.expression, type), type, only.expression) + saidCopy, type }; // The match copies a struct wherever it's put
        }
        const given = new Map<string, string>();
        for (const property of node.properties) {
            if (ts.isSpreadAssignment(property)) {
                this.spreadInto(property, struct, given);
                continue;
            }
            const name = (ts.isPropertyAssignment(property) || ts.isShorthandPropertyAssignment(property))
                && (ts.isIdentifier(property.name) || ts.isStringLiteral(property.name)) ? property.name.text : null;
            if (name === null) throw this.refuse("PTS0002", property, `Write each field of ${struct.said} as field: value`);
            const field = struct.fields.find(f => f.name === name);
            if (!field) {
                if (struct.broken) throw new Refused(); // Said where the struct is declared
                throw this.refuse("PTS0002", property.name!, `${struct.said} has no field ${name}. It has ${struct.fields.map(f => f.name).join(", ")}.`);
            }
            let code: string;
            if (ts.isPropertyAssignment(property)) {
                const value = this.expression(property.initializer, field.type);
                this.notShared(property.initializer, value);
                code = this.coerce(value, field.type, property.initializer);
            } else {
                // { seed }: the variable of that name
                if (!this.find(name)) throw this.refuse("PTS0002", property, `Write ${name}: value. { ${name} } alone only names a variable of this method.`);
                const named = property.name as ts.Identifier, value = this.read(named, this.identifier(named));
                this.notShared(named, value);
                code = this.coerce(value, field.type, property);
            }
            given.delete(name); // (Worked out here, where a spread had it before: `{ ...next, count: this.next(), a: this.next() }`)
            given.set(name, code);
        }
        const missing = struct.fields.filter(f => !given.has(f.name) && !maySkip(f.node)).map(f => f.name);
        if (missing.length) {
            if (struct.broken) throw new Refused();
            throw this.refuse("PTS0002", node, `${struct.said} is made with every field. Add ${missing.join(", ")}: ` +
                `{ ${struct.fields.map(f => f.name + ": ...").join(", ")} }`);
        }
        // As they're written where one of them runs code: Purr works them out in the order it finds them
        const names = node.properties.some(p => callsIn(p) || this.acts(p)) ? [...given.keys()] : struct.fields.filter(f => given.has(f.name)).map(f => f.name);
        return { code: `${struct.name} { ${names.map(name => `${purrWord(name)} = ${given.get(name)!}`).join(", ")} }`, type };
    }

    /** Puts every field that `...slot` has of `struct`'s in `given`, over what is there. */
    private spreadInto(node: ts.SpreadAssignment, struct: SimStruct, given: Map<string, string>): void {
        const parts = this.ctx.helpers.wholes.parts(node.expression, struct);
        if (parts) { // A constant's, which has them or hasn't
            this.classes.outside.use(node.expression, [...parts.keys()].map(name => [name]));
            for (const [name, code] of parts) given.set(name, code);
            return;
        }
        const from = this.spreadOnce(node, given, name => purrType(struct.fields.find(f => f.name === name)!.type));
        if (from.type.k !== "struct" || from.type.of.family || !!from.type.of.plain && from.type.of !== struct) throw this.cantSpread(node, from);
        for (const f of from.type.of.fields) {
            const field = struct.fields.find(s => s.name === f.name), code = `${from.code}.${purrWord(f.name)}`;
            if (!field || isReplaced(node, f.name)) continue; // (No type of the game's can read it from there)
            if (maySkip(f.node) && given.has(f.name)) {
                // An object without it leaves what was there, and one that has it as undefined doesn't: the match has both as one
                const said = `${node.expression.getText()}.${f.name}`;
                throw this.refuse("PTS0002", node, `${said} may be missing. Write ${f.name}: ${said} ?? ... after it.`);
            }
            given.set(f.name, sameType(f.type, field.type) || field.type.k === "maybe" && sameType(f.type, field.type.of) ? code
                : this.coerce({ code, type: f.type, ...(saysWhole(f.node) ? { rounded: true } : {}) }, field.type, node.expression));
        }
    }

    /** What `...slot` spreads, which each of its fields is read from: in a variable where it's a call's, or what comes after it may change it. `given`: what is before it, and `typeOf` what each of those is. */
    private spreadOnce(node: ts.SpreadAssignment, given: Map<string, string>, typeOf: (name: string) => string): Value {
        const { properties } = node.parent, after = properties.slice(properties.indexOf(node) + 1), from = this.expression(node.expression);
        if (from.optional) throw this.mayBeMissing(from, node.expression);
        if (this.steadily(node.expression) && !after.some(callsIn)) return { code: held(from, STRENGTH["."]), type: from.type };
        if (this.isOwn(node.expression)) {
            this.spreadFirst.add(node);
            return from;
        }
        // (Those before it are on lines before, in their order: `{ ...this.low(), ...this.high(), n: this.next() }`)
        const before = properties.slice(0, properties.indexOf(node)), calm = this.steadily(node.expression);
        const isAlone = before.every(p => this.spreadFirst.has(p) || calm && !callsIn(p));
        if (!this.first(node.parent)) throw this.inConstFirst(node.expression);
        if (!isAlone) { // { id: this.next(), ...this.low() }
            for (const [name, code] of given) {
                if (/^(?:-?[\d.]+f?|"[^"]*"|true|false|null|default|purr(?:Once|From)\d+(?:\.\w+)?)$/.test(code)) continue;
                const once = `purrOnce${++this.temps}`;
                this.ahead(`${typeOf(name)} ${once} = ${code};`);
                given.set(name, once);
            }
            for (const p of before) this.spreadFirst.add(p);
        }
        const kept = `purrFrom${++this.temps}`;
        this.ahead(`${purrType(from.type)} ${kept} = ${from.code}${from.code.endsWith(saidCopy) ? "" : saidCopy};`);
        this.spreadFirst.add(node);
        return { code: kept, type: from.type };
    }
    /** What `...slot` gives that has it before the line it's in: in a variable of the match's, or of the developer's. */
    private readonly spreadFirst = new Set<ts.Node>(); // (And what is before one, which is there too)

    /** Whether `e` is a const, or a parameter, that has an object of its own in the match, which nothing changes. */
    private isOwn(e: ts.Expression): boolean {
        const at = skipOuter(e), local = ts.isIdentifier(at) ? this.find(at.text) : undefined;
        return !!local && !local.target && !local.element && !local.there && /^\w+$/.test(local.purr) && this.stays(at) && !this.ctx.helpers.naming.changes(at as ts.Identifier);
    }

    private cantSpread(node: ts.SpreadAssignment, from: Value): Refused {
        return this.refuse("PTS0002", node, `The match can't spread ${spoken(from.type)} here. Write each field as field: value.`);
    }

    /** `{ r: 1, g: 0, b: 0, a: 1 }` where a shared library has a value the page has no class for, or `{ ...stats.tint }`. */
    private objectValue(node: ts.ObjectLiteralExpression, name: string): Value {
        const type: PType = { k: "shared", name };
        const [fields, of] = objects[name]!;
        const only = node.properties.length === 1 ? node.properties[0]! : null;
        if (only && ts.isSpreadAssignment(only)) return { code: this.typed(only.expression, type), type };
        const given = new Map<string, string>();
        let last = -1;
        for (const property of node.properties) {
            if (ts.isSpreadAssignment(property)) { // { ...stats.tint, a: 0.5 }
                const from = this.spreadOnce(property, given, () => purrType(of));
                if (!sameType(from.type, type)) throw this.cantSpread(property, from);
                for (const f of fields) given.set(f, `${from.code}.${f}`);
                continue;
            }
            const field = property.name && (ts.isIdentifier(property.name) || ts.isStringLiteral(property.name)) ? property.name.text : "";
            if (!field || !fields.includes(field) || !(ts.isPropertyAssignment(property) || ts.isShorthandPropertyAssignment(property))) {
                throw this.refuse("PTS0002", property, `Write each field as field: value: { ${[...fields].map(f => f + ": ...").join(", ")} }`);
            }
            const value = ts.isPropertyAssignment(property) ? property.initializer : property.name;
            // (Purr works them out as the type has them: `{ a: this.next(), r: this.next() }` would run the second first)
            if (callsIn(value)) {
                if (fields.indexOf(field) < last) throw this.inConstFirst(value);
                last = fields.indexOf(field);
            }
            given.set(field, this.typed(value, of));
        }
        const missing = [...fields].filter(f => !given.has(f));
        if (missing.length) throw this.refuse("PTS0002", node, `Add ${missing.join(", ")}: { ${[...fields].map(f => f + ": ...").join(", ")} }`);
        return { code: `${name}(${[...fields].map(f => given.get(f)!).join(", ")})`, type };
    }

    private number(text: string, node: ts.Node, want?: PType): Value {
        const value = Number(text.replace(/_/g, ""));
        if (/^-?Infinity$/.test(text)) {
            if (want?.k === "int") {
                const below = value < 0 || ts.isPrefixUnaryExpression(node.parent) && node.parent.operator === ts.SyntaxKind.MinusToken;
                throw this.refuse("PTS0002", node, `An i32 has no Infinity. Use ${below ? "-2147483648" : "2147483647"}.`);
            }
            return { code: floatText(value), type: FLOAT };
        }
        if (!Number.isFinite(Math.fround(value))) throw this.refuse("PTS0002", node, "This number is too big for an f32");
        if (Number.isInteger(value) && value >= -2147483648 && value <= 2147483647) {
            if (want?.k === "int") return { code: intText(value), type: INT, whole: value };
            return { code: floatText(value), type: FLOAT, whole: value };
        }
        return { code: floatText(value), type: FLOAT };
    }

    private identifier(node: ts.Identifier, want?: PType): Value {
        const local = this.find(node.text);
        if (local) {
            if (local.optional) {
                // TypeScript narrowed it past a check (`if (p)`, `!== undefined`): its value
                const may = this.unsure.has(node) || this.absentToo(node), rounded = local.rounded ? { rounded: true } : {};
                if (local.there) return { code: local.purr, type: local.type, ...rounded, ...(may ? { optional: local.optional, there: local.there } : {}) };
                if (!may) return { code: `${local.purr}!`, type: local.type, ...rounded };
                return { code: local.purr, type: local.type, ...rounded, optional: local.optional };
            }
            if (local.componentParam?.part) {
                const part = this.partOf(local);
                if (local.type.k !== "physicsComp") return { code: part, type: local.type, own: true };
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                return { code: `purrWorld.Get<${local.type.purr}>(${part})`, type: local.type, part };
            }
            // This entity's agent, obstacle or link as a value: a reference to this entity, as any other's is
            if (local.componentParam && isNav(local.type)) return { code: `${purrType(local.type)}(${this.self()})`, type: local.type };
            // Another simulated class of this entity's, as a value: the reference is to this entity
            if (local.componentParam?.kind === "simulated" && local.type.k === "entity" && local.type.of) {
                return { code: this.entityAs(local.type.of), type: local.type };
            }
            if (local.componentParam) this.needs.param(local.componentParam.tsName, 1); // A body handed on, body.position's too
            return { code: local.purr, type: local.type, ...(local.row ? { row: local.row } : {}),
                     ...(local.rounded ? { rounded: true } : {}) };
        }
        const symbol = this.checker.getSymbolAtLocation(node);
        const own = ownName(this.checker, symbol);
        if (own === "noPlayer") return { code: "default", type: PLAYER };
        if (own === "Session") {
            throw this.refuse("PTS0003", node, "Session can't be used in simulated code. Use it in page code, View(() => ...), @on(T) @local or @view.");
        }
        if (node.text === "undefined") {
            throw this.refuse("PTS0002", node, "undefined isn't supported. Use null for a reference or noPlayer for a player.");
        }
        if (node.text === "Infinity") return this.number(node.text, node, want);
        if (node.text === "NaN") throw this.refuse("PTS0002", node, "NaN isn't supported in simulated code. Start from a number: 0, or Infinity for the largest one.");
        if (this.classes.classOf(symbol)) {
            throw this.refuse("PTS0002", node, `${node.text} is a class. Use its statics (${node.text}.count) or ${node.text}.findAll().`);
        }
        const known = this.constant(node, want), turned = THREE_NUMBERS.get(threeMath(this.checker, node) ?? "");
        if (known) return known;
        if (turned !== undefined) return { code: floatText(turned), type: FLOAT }; // const { DEG2RAD } = THREE.MathUtils
        if (this.worker) {
            const where = this.declaredWhere(symbol);
            if (where !== "page code") {
                throw this.workerCant(node, `use \`${node.text}\`, which is ${where}`,
                    "Use it in the @view or the page code that awaits the worker, with what the worker made.", "is written as simulated code");
            }
            throw this.workerCant(node, `use \`${node.text}\`, which is the page's`,
                "Pass it as a parameter, or make it a const with a literal value.");
        }
        const declared = symbol && (symbol.flags & ts.SymbolFlags.Alias ? this.checker.getAliasedSymbol(symbol) : symbol).valueDeclaration;
        if (declared && ts.isEnumDeclaration(declared) && ts.isElementAccessExpression(node.parent) && node.parent.expression === node) {
            throw this.refuse("PTS0002", node, `The match has no names of ${node.text}, only its values. Write a switch that gives each one's text, or read ${node.text}[...] in View(() => ...) or @view.`);
        }
        if (node.text === "Array" && ts.isPropertyAccessExpression(node.parent) && ["from", "of"].includes(node.parent.name.text) && this.declaredWhere(symbol) === "part of JavaScript or the browser")
            throw this.refuse("PTS0002", node.parent, noArray(node.parent.getText()));
        throw this.refuse("PTS0003", node, `${node.text} belongs to the page. Use it in View(() => ...).`);
    }

    /**
     * What a constant from outside the classes gives, or a part of one: `TAU`, `CONFIG.ship.size`, `STEPS`. Null for anything else, and where
     * the place is worked out as the match runs (`STEPS[i]`), which is then a place of what `STEPS` gives.
     */
    private constant(node: ts.Expression, want?: PType): Value | null {
        const { outside } = this.classes, { wholes } = this.ctx.helpers, constant = outside.root(node);
        if (!constant) {
            const member = this.classes.enumValue(node); // Side.Left, of texts
            return typeof member === "string" ? this.textLiteral(member, node) : null;
        }
        const value = outside.value(node), at = outside.follow(node);
        if (value !== undefined) outside.use(node);
        const member = value === undefined ? undefined : this.classes.enumMember(at);
        if (member) return member;
        if (typeof value === "string") return this.textLiteral(value, node);
        if (typeof value === "boolean") return { code: `${value}`, type: BOOL };
        if (value !== undefined) {
            const number = this.number(`${value}`, node, want ?? (wholes.isWhole(node) ? INT : undefined));
            const code = Object.is(value, -0) && number.type.k === "float" ? "-0.0" : number.code;
            return code.startsWith("-") ? { ...number, code, strength: STRENGTH["!"] } : number;
        }
        if (at !== node && ts.isIdentifier(at) && at.text === "NaN") {
            throw this.refuse("PTS0002", node, `${node.getText()} is NaN, which the match has no number for. Use a finite number.`);
        }
        const whole = wholes.of(node, want);
        if (whole) {
            outside.use(node);
            for (const [name, lines] of whole.lines) this.customSupport.set(name, lines);
            const { code, type, each, cell, count, keyed } = whole;
            if (keyed) return { code, type, count: `${count}`, keyed };
            return { code, type, ...(type.k === "list" && this.isWholeConstant(node, type) ? { rounded: true } : {}), ...(each ? { count: `${count}`, each: i => ({ code: `${each}(${i})`, ...(cell ? { each: j => ({ code: `${cell}(${i}, ${j})` }) } : {}) }) } : {}) };
        }
        const why = !this.worker && wholes.cannot(node);
        if (why) throw this.refuse("PTS0003", node, why);
        return null;
    }

    private property(node: ts.PropertyAccessExpression, want?: PType): Value {
        const member = this.classes.enumMember(node) ?? this.constant(node, want) ?? this.row(node, want);
        if (member) return member;
        const name = node.name.text;
        const object = skipOuter(node.expression);
        const shared = this.classes.shared;
        if (shared.enums.size) {
            const owner = shared.name(this.checker, this.checker.getSymbolAtLocation(object));
            if (shared.enums.has(owner)) return { code: owner + "." + name, type: shared.types.get(owner)! };
        }
        // @purrnet/cheetah's names: Match.*, Vec3.zero, and Math's constants
        const ownObject = ts.isIdentifier(object) ? ownName(this.checker, this.checker.getSymbolAtLocation(object)) : undefined;
        if (this.worker && ownObject && MATCH_OWN.has(ownObject)) throw this.workerCant(node, `use ${ownObject}.${name}, which is the match's`, "Pass the values it needs as parameters.");
        if (ownObject === "Match") {
            if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
            if (name === "deltaTime") {
                this.needs.time = true;
                return { code: "purrTime.delta", type: FLOAT };
            }
            if (name === "fixedDeltaTime" || name === "unscaledDeltaTime" || name === "dt") {
                this.needs.time = true;
                return { code: "purrTime.dt", type: FLOAT };
            }
            if (name === "time") {
                this.needs.time = true;
                return { code: "purrTime.now", type: FLOAT };
            }
            if (name === "fixedTime") {
                this.needs.time = true;
                return { code: "purrTime.stepNow", type: FLOAT };
            }
            if (name === "unscaledTime" || name === "t") {
                this.needs.time = true;
                return { code: "purrTime.t", type: FLOAT };
            }
            if (name === "tick") {
                this.needs.time = true;
                return { code: "purrTime.tick", type: INT };
            }
            if (name === "timeScale") {
                this.needs.timeScale = Math.max(this.needs.timeScale, 1) as Access;
                return { code: "purrTimeScale.value", type: FLOAT };
            }
            throw this.refuse("PTS0002", node.name,
                "Match only has deltaTime, fixedDeltaTime, time, fixedTime, unscaledDeltaTime, unscaledTime, timeScale, tick, dt, t, send, wait, nextTick and finish");
        }
        if (ownObject === "Session") {
            throw this.refuse("PTS0003", node, `Session.${name} can't be used in simulated code. ` +
                    "Use it in page code, View(() => ...), @on(T) @local or @view.");
        }
        if (ownObject === "Audience") {
            if (name === "all") return { code: "Audience.All", type: AUDIENCE };
            if (name === "none") return { code: "Audience.None", type: AUDIENCE };
            throw this.refuse("PTS0002", node.name, `Audience has no ${name}. Use Audience.all or Audience.none.`);
        }
        if (ownObject === "VisibilityGroup") {
            if (name === "none") return { code: "default", type: VISIBILITY_GROUP };
            throw this.refuse("PTS0002", node.name, `VisibilityGroup has no ${name}. Use VisibilityGroup.none.`);
        }
        if (ownObject === "Chunks" && (name === "size" || name === "linger")) {
            if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
            this.needs.chunksStreaming = Math.max(this.needs.chunksStreaming, 1) as Access;
            return { code: `purrChunksStreaming.${name}`, type: name === "size" ? FLOAT : INT };
        }
        if (ownObject === "Int3" && name === "zero") {
            return { code: "int3(0, 0, 0)", type: INT3 };
        }
        const named = ownEnumNamed(ownObject ?? (ts.isPropertyAccessExpression(object) ? ownName(this.checker, this.checker.getSymbolAtLocation(object)) : undefined));
        if (named) {
            const own = OWN_ENUMS[named.k];
            if (!Object.hasOwn(own.names, name)) throw this.refuse("PTS0002", node.name, `${own.said} has no ${name}. Use ${ownEnumNames(own)}.`);
            return { code: `${own.purr}.${own.names[name]}`, type: named };
        }
        if (ownObject === "Physics3D" || ownObject === "Physics2D") {
            const dim: PhysicsDim = ownObject === "Physics3D" ? 3 : 2;
            const settingType = PHYSICS_WORLD_SETTINGS[dim][name];
            if (!settingType) {
                throw this.refuse("PTS0002", node.name, `${ownObject} has no readable setting ${name}. Use ` +
                        `${Object.keys(PHYSICS_WORLD_SETTINGS[dim]).join(", ")}.`);
            }
            if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
            this.needs.physics = Math.max(this.needs.physics, 1) as Access;
            return { code: `purrPhysics.${name}`, type: settingType };
        }
        if (ownObject === "Vec2" || ownObject === "Vec3" || ownObject === "Quat") {
            const constant = VECTOR_CONSTANTS[`${ownObject}.${name}`];
            if (!constant) throw this.refuse("PTS0002", node.name, `${ownObject}.${name} is a function. Call it.`);
            return { code: constant, type: ownObject === "Vec2" ? VEC2 : ownObject === "Vec3" ? VEC3 : QUAT };
        }
        if (ts.isIdentifier(object) && object.text === "Math" && !this.find("Math")) {
            if (name === "PI") return { code: "Math.PI", type: FLOAT };
            if (name === "E") return { code: "Math.E", type: FLOAT };
            throw this.refuse("PTS0002", node, `Math.${name} isn't supported in simulated code`);
        }
        const turned = THREE_NUMBERS.get(threeMath(this.checker, node) ?? ""); // THREE.MathUtils.DEG2RAD
        if (turned !== undefined) return { code: floatText(turned), type: FLOAT };
        const statics = this.staticsAt(object);
        if (statics) {
            const found = this.tree.staticField(name, statics);
            if (!found) {
                throw this.refuse("PTS0002", node.name, this.tree.method(name, statics, true)
                    ? `${statics.name}.${name} is a method. Call it.`
                    : `${statics.name} has no simulated static field ${name}`);
            }
            if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
            this.needs.static(found.owner, 1);
            return { code: `purr${found.owner.name}Statics.${found.field.purr}`, type: found.field.type };
        }
        if ((name === "parent" || localPose(name)) && this.ownReceiver(object)) {
            return this.hierarchyRead({ code: this.self(), type: { k: "entity", of: this.owner } }, name, object, true);
        }
        // Component parameter read: body.position, crate.hp, box.sensor
        if (ts.isIdentifier(object)) {
            const local = this.find(object.text);
            if (local?.componentParam) {
                if (isNav(local.type)) return this.navProperty(local.type.k, local, node);
                if (local.componentParam.kind === "animator") {
                    this.classes.usesAnimator = true;
                    this.needs.param(local.componentParam.tsName, 1);
                    if (name === "speed") return { code: `${local.purr}.speed`, type: FLOAT };
                    if (name === "applyRootMotion") return { code: `${local.purr}.applyRootMotion`, type: BOOL };
                    if (name === "layerCount") return { code: `${local.purr}.controller.layers.count`, type: INT };
                    if (name === "parameterCount") return { code: `${local.purr}.controller.parameters.count`, type: INT };
                    if (name === "isInitialized") return { code: "true", type: BOOL };
                    throw this.refuse("PTS0002", node.name, `PurrAnimator has no property ${name} in simulated code`);
                }
                if (local.componentParam.kind === "physics" && local.type.k === "physicsComp" && !local.componentParam.part) {
                    if (local.type.name === "CharacterController" && name === "isGrounded") {
                        this.needs.param(local.componentParam.tsName, 1);
                        return { code: `((${local.purr}.collisionFlags & 4) != 0)`, type: BOOL };
                    }
                    const spec = physicsComponentSpec(local.type.dim, local.type.name);
                    const field = spec?.fields[name];
                    if (!field) {
                        throw this.refuse("PTS0002", node.name,
                            noPhysicsMember(local.type.dim, local.type.name, "field", name));
                    }
                    if (field.target === "self") {
                        this.needs.param(local.componentParam.tsName, 1);
                        return { code: fieldOf(local.purr, field), type: field.type };
                    }
                    if (field.target === "capsule") {
                        if (this.capsuleParamName) {
                            this.needs.param(this.capsuleParamName, 1);
                            return { code: `${this.purrName(this.capsuleParamName)}.${field.purr}`, type: field.type };
                        }
                        this.needs.capsule = Math.max(this.needs.capsule, 1) as Access;
                        return { code: `purrCapsule.${field.purr}`, type: field.type };
                    }
                    this.needs.world = Math.max(this.needs.world, 1) as Access;
                    const comp = field.target === "filter" ? `${PACKAGE}CollisionFilter` : `${PACKAGE}BodySettings`;
                    const expr = `purrWorld.Get<${comp}>(${this.self()}).${field.purr}`;
                    return { code: field.asLong ? `int(${expr})` : expr, type: field.type };
                }
                if (local.componentParam.kind === "simulated" && local.type.k === "entity" && local.type.of) {
                    const cls = local.type.of;
                    if (name === "position" || name === "rotation") return this.selfPoseRead(name, this.method.isStatic ? cls : this.owner);
                    if (name === "owner") {
                        this.needs.world = Math.max(this.needs.world, 1) as Access;
                        return { code: `purrWorld.Get<Owner>(${this.self()}).player`, type: PLAYER };
                    }
                    const { field, owner } = this.readableField(cls, name, node);
                    if (owner === cls) {
                        this.needs.param(local.componentParam.tsName, 1);
                        return { code: `${local.purr}.${field.purr}`, type: field.type };
                    }
                    this.needs.world = Math.max(this.needs.world, 1) as Access;
                    return { code: `purrWorld.Get<${owner.name}>(${this.self()}).${field.purr}`, type: field.type };
                }
            }
        }
        if (object.kind === ts.SyntaxKind.ThisKeyword && !this.method.isStatic && !this.plain) {
            const cls = this.method.owner;
            if (this.isInput) {
                const field = cls.fields.find(f => f.name === name);
                if (!field) throw this.refuse("PTS0002", node.name, `${cls.name} has no field ${name}`);
                return { code: field.purr, type: field.type };
            }
            if (name === "position" || name === "rotation") {
                return this.selfPoseRead(name);
            }
            if (name === "owner") {
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                return { code: `purrWorld.Get<Owner>(${this.self()}).player`, type: PLAYER };
            }
            if (name === "alive") {
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                return { code: `purrWorld.Exists(${this.self()})`, type: BOOL };
            }
            const { field, owner } = this.readableField(cls, name, node);
            this.need(owner, 1);
            return { code: `${this.componentName(owner)}.${field.purr}`, type: field.type };
        }
        const value = this.beforeDot(node.expression);
        // The struct case checks the original receiver, including a non-null assertion stripped by skipOuter.
        if (value.optional && !(value.type.k === "struct" || value.type.k === "map" || value.type.k === "list" || value.type.k === "set")) throw this.mayBeMissing(value, object);
        if ((name === "parent" || localPose(name)) && (value.type.k === "entity" || value.type.k === "defined")) {
            return this.hierarchyRead(value, name, object, false);
        }
        switch (value.type.k) {
        case "text":
            if (name === "length") return { code: `${value.code}.length`, type: INT };
            break;
        case "list":
            if (name === "length") return { code: `${value.code}.count`, type: INT };
            break;
        case "map": case "set":
            if (name === "size") return { code: `${value.code}.count`, type: INT };
            break;
        case "vec2": case "vec3":
            if (["x", "y", "z"].includes(name)) return { code: `${value.code}.${name}`, type: FLOAT };
            break;
        case "quat":
            if (["x", "y", "z", "w"].includes(name)) return { code: `${value.code}.value.${name}`, type: FLOAT };
            break;
        case "event": {
            const of = value.type.of;
            if (of) {
                const field = of.fields.find(f => f.name === name);
                if (field) return { code: `${value.code}.${field.purr}`, type: field.type };
            } else if (value.type.physics) {
                const fields = physicsEventFields(value.type.physics, value.type.name);
                const fieldSpec = fields?.[name];
                if (fieldSpec) return { code: `${value.code}.${fieldSpec.purr}`, type: fieldSpec.type };
            } else if (name === "player") return { code: `${value.code}.player`, type: PLAYER };
            else if (name === "rejoined" && value.type.name === "PlayerJoined") return { code: `${value.code}.rejoined`, type: BOOL };
            break;
        }
        case "wheel": return this.wheelProperty(value, node);
        case "agent": case "obstacle": case "link": return this.navProperty(value.type.k, value, node);
        case "rayHit": {
            const dim = value.type.dim;
            if (value.type.wheel) {
                const field = Object.hasOwn(WHEEL_HIT_FIELDS, name) ? WHEEL_HIT_FIELDS[name] : undefined;
                if (field) return { code: `${value.code}.${field[0]}`, type: field[1] };
                break;
            }
            if (name === "entity" || name === "part") return { code: `${value.code}.${name}`, type: { k: "entity", of: null } };
            if (name === "point" || name === "normal") return { code: `${value.code}.${name}`, type: dim === 3 ? VEC3 : VEC2 };
            if (name === "fraction") return { code: `${value.code}.fraction`, type: FLOAT };
            break;
        }
        case "physicsComp": {
            if (value.type.name === "CharacterController" && name === "isGrounded") {
                return { code: `((${value.code}.collisionFlags & 4) != 0)`, type: BOOL };
            }
            const spec = physicsComponentSpec(value.type.dim, value.type.name);
            const field = spec?.fields[name];
            if (!field && value.type.name === "Body") throw this.refuse("PTS0002", node.name, noPhysicsMember(value.type.dim, "Body", "field", name));
            if (!field) break;
            if (field.target === "self") return { code: fieldOf(value.code, field), type: field.type };
            if (value.ownerEntity) {
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                const comp = field.target === "capsule" ? `${PACKAGE}Capsule`
                    : field.target === "filter" ? `${PACKAGE}CollisionFilter` : `${PACKAGE}BodySettings`;
                const expr = `purrWorld.Get<${comp}>(${value.ownerEntity}).${field.purr}`;
                return { code: field.asLong ? `int(${expr})` : expr, type: field.type };
            }
            break;
        }
        case "defined": {
            const ent = value.type.of;
            const slot = ent.slots.find(s => s.key === name);
            if (slot) {
                if (slot.kind === "simulated") {
                    return { code: `Entity<${slot.cls.name}>(${value.code})`, type: { k: "entity", of: slot.cls } };
                }
                if (isNavSlot(slot)) {
                    return { code: `${purrType(NAV[slot.kind])}(${value.code})`, type: NAV[slot.kind], ownerEntity: value.code };
                }
                if (slot.kind === "animator") {
                    this.classes.usesAnimator = true;
                    this.needs.world = Math.max(this.needs.world, 1) as Access;
                    return { code: `purrWorld.Get<Animator.Animated>(${value.code})`, type: ANIMATOR, ownerEntity: value.code };
                }
                if (slot.part?.kept) {
                    // An entity of its own, which the car keeps
                    this.needs.world = Math.max(this.needs.world, 1) as Access;
                    const part = `purrWorld.Get<${slot.part.kept}>(${value.code}).of`;
                    return isWheel(slot) ? { code: part, type: WHEEL, ownerEntity: value.code }
                        : { code: `purrWorld.Get<${PACKAGE}${slot.purr}>(${part})`, type: { k: "physicsComp", dim: slot.dim, name: slot.tsName, purr: slot.purr }, part };
                }
                if (slot.tsName !== "TilemapCollider") {
                    this.needs.world = Math.max(this.needs.world, 1) as Access;
                    return {
                        code: `purrWorld.Get<${PACKAGE}${slot.purr}>(${value.code})`,
                        type: { k: "physicsComp", dim: slot.dim, name: slot.tsName, purr: slot.purr },
                        ownerEntity: value.code,
                    };
                }
            }
            if (name === "position" || name === "rotation") {
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                if (ent.hasBody && ent.physics === 3) {
                    return { code: `purrWorld.Get<${PACKAGE}Body>(${value.code}).${name}`, type: name === "position" ? VEC3 : QUAT };
                }
                if (ent.hasBody && ent.physics === 2 && name === "position") {
                    return { code: `float3(purrWorld.Get<${PACKAGE}Body>(${value.code}).position.x, purrWorld.Get<${PACKAGE}Body>(${value.code}).position.y, 0.0)`, type: VEC3 };
                }
                if (ent.hasBody && ent.physics === 2) {
                    throw this.refuse("PTS0002", node, `Read this on the 2D body: ${object.getText()}.body.angle (radians).`);
                }
                return this.otherPose(value.code, name);
            }
            if (name === "owner") {
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                return { code: `purrWorld.Get<Owner>(${value.code}).player`, type: PLAYER };
            }
            if (name === "alive") {
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                return { code: `purrWorld.Has<${ent.name}>(${value.code})`, type: BOOL };
            }
            break;
        }
        case "input": {
            const field = value.type.of.fields.find(f => f.name === name);
            if (field) return { code: `${value.code}.${field.purr}`, type: field.type };
            break;
        }
        case "devices": {
            // The devices are Purr's own, member for member: their type is TypeScript's
            const type = this.checker.getTypeAtLocation(node);
            // ...but the camera and the screen, which the page writes into a local singleton Sample takes
            const part = ownName(this.checker, type.getSymbol());
            if (part === "Camera" || part === "Screen") {
                // The page writes PurrPageCamera only for what needs it: the screen, pointerRay and screenToWorld
                // (cameraMethod); the camera's own place, turn and lens are the camera every input carries
                if (part === "Screen") this.usesCamera = true;
                return { code: "purrPage", type: part === "Camera" ? { k: "camera" } : { k: "screen" } };
            }
            const leaf = type.flags & (ts.TypeFlags.Boolean | ts.TypeFlags.BooleanLiteral) ? BOOL
                : type.flags & ts.TypeFlags.Number ? FLOAT
                : ownName(this.checker, type.getSymbol()) === "Vec2" ? VEC2 : { k: "devices" } as PType;
            return { code: `${value.code}.${name}`, type: leaf };
        }
        case "int3":
            if (name === "x" || name === "y" || name === "z") return { code: `${value.code}.${name}`, type: INT };
            break;
        case "camera": {
            const read = Object.hasOwn(DEVICE_CAMERA_READS, name) ? DEVICE_CAMERA_READS[name] : undefined;
            if (read) {
                this.usesCameraNow = true;
                return { code: read[0], type: read[1] };
            }
            throw this.refuse("PTS0002", node.name, `The camera has ${Object.keys(DEVICE_CAMERA_READS).join(", ")}, getWorldDirection(), ` +
                `pointerRay() and screenToWorld(point, depth), not ${name}`);
        }
        case "screen":
            if (name === "width") return { code: "purrPage.screen.x", type: FLOAT };
            if (name === "height") return { code: "purrPage.screen.y", type: FLOAT };
            break;
        case "ray":
            if (name === "origin" || name === "direction") return { code: `${value.code}.${name}`, type: VEC3 };
            break;
        case "playerCamera": {
            const field = Object.hasOwn(PLAYER_CAMERA_FIELDS, name) ? PLAYER_CAMERA_FIELDS[name] : undefined;
            // Sent by Unity's convention (looking along its +z); a Three.js camera looks down its -z
            if (field) return { code: name === "quaternion" ? `PurrCameraLookingBack(${value.code}.${field[0]})` : `${value.code}.${field[0]}`, type: field[1] };
            throw this.refuse("PTS0002", node.name, `A PlayerCamera has ${Object.keys(PLAYER_CAMERA_FIELDS).join(", ")}, not ${name}`);
        }
        case "shared": {
            const field = this.classes.shared.fields.get(value.type.name + "." + name);
            if (field) return { code: value.code + "." + name, type: field };
            break;
        }
        case "struct": {
            const struct = value.type.of;
            const field = struct.fields.find(f => f.name === name);
            // map.get(k)!.x: the ! is part of what is read
            const from = value.optional ? this.receiver(node.expression) : value;
            if (from.optional) {
                throw this.refuse("PTS0002", node.expression, `This may be undefined. Use (${node.expression.getText()} ?? fallback).${name}, or check !== undefined first.`);
            }
            const runs = struct.plain ? this.classes.plainRuns(node.name) : undefined;
            const method = runs && this.classes.plainMethod(node.name);
            if (runs?.fields.length && !(method && field && ts.isGetAccessor(method.node) && sameType(method.returns, field.type) && valueOf(field.type).k !== "struct" && !isKept(valueOf(field.type)))) {
                throw this.eitherOf(node, struct, runs, field);
            }
            if (method && ts.isGetAccessor(method.node)) return this.plainCall(method, node, node);
            if (method) throw this.refuse("PTS0002", node.name, `${struct.said}.${name} is a method. Call it.`);
            if (field) return { code: `${from.code}.${name}`, type: field.type, ...(saysWhole(field.node) || this.isWholeConstant(node, field.type) ? { rounded: true } : {}) };
            if (struct.broken) throw new Refused(); // Said where the struct is declared
            if (name === "constructor" && struct.family) throw this.refuse("PTS0002", node.name, `Ask which class it is of with instanceof: ${node.expression.getText()} instanceof ${madeOf(struct)}`);
            throw this.refuse("PTS0002", node.name, `${struct.said} has no field ${name}. It has ${struct.fields.map(f => f.name).join(", ")}.`);
        }
        case "geoMesh":
            if (name === "vertices") return { code: `${value.code}.vertices`, type: { k: "list", of: VEC3 } };
            if (name === "normals") return { code: `${value.code}.normals`, type: { k: "list", of: VEC3 } };
            if (name === "uvs") return { code: `${value.code}.uvs`, type: { k: "list", of: VEC2 } };
            if (name === "indices") return { code: `${value.code}.indices`, type: { k: "list", of: INT } };
            break;
        case "geoBounds":
            if (name === "min" || name === "max") return { code: `${value.code}.${name}`, type: VEC3 };
            if (name === "empty") return { code: `${value.code}.empty`, type: BOOL };
            break;
        case "navMesh":
            if (name === "vertices") return { code: `${value.code}.vertices`, type: { k: "list", of: VEC3 } };
            if (name === "indices") return { code: `${value.code}.indices`, type: { k: "list", of: INT } };
            if (name === "areas") return { code: `${value.code}.areas`, type: { k: "list", of: INT } };
            if (name === "costs") return { code: `${value.code}.costs`, type: { k: "list", of: FLOAT } };
            if (name === "built") return { code: `${value.code}.built`, type: BOOL };
            break;
        case "navPath":
            if (name === "status") return { code: `${value.code}.status`, type: NAV_PATH_STATUS };
            if (name === "corners") return { code: `${value.code}.corners`, type: { k: "list", of: VEC3 } };
            break;
        case "navHit":
            if (name === "hit") return { code: `${value.code}.hit`, type: BOOL };
            if (name === "point") return { code: `${value.code}.point`, type: VEC3 };
            break;
        case "navNearest":
            if (name === "found") return { code: `${value.code}.found`, type: BOOL };
            if (name === "triangle") return { code: `${value.code}.triangle`, type: INT };
            if (name === "point") return { code: `${value.code}.point`, type: VEC3 };
            break;
        case "navGround":
            if (name === "found") return { code: `${value.code}.found`, type: BOOL };
            if (name === "point") return { code: `${value.code}.point`, type: VEC3 };
            break;
        case "linkSettings": {
            if (!LINK_PART.options.includes(name)) break;
            const member = LINK_PART.members[name]!;
            const read: Value = { code: navText(member.read?.replace("{0}.info", "{0}") ?? `{0}.${member.field!.replace("info.", "")}`, value.code, ""), type: member.type };
            return { ...member.opposite ? not(read) : read, filled: true };
        }
        case "linkData":
            if (Object.hasOwn(LINK_DATA_FIELDS, name)) return { code: `${value.code}.${name}`, type: LINK_DATA_FIELDS[name]! };
            throw this.refuse("PTS0002", node.name, Object.hasOwn(LINK_DATA_REFUSED, name) ? `OffMeshLinkData.${name} ${LINK_DATA_REFUSED[name]}`
                : `OffMeshLinkData has no field ${name}. It has ${Object.keys(LINK_DATA_FIELDS).join(", ")}.`);
        case "animator":
            this.classes.usesAnimator = true;
            if (name === "speed") return { code: `${value.code}.speed`, type: FLOAT };
            if (name === "applyRootMotion") return { code: `${value.code}.applyRootMotion`, type: BOOL };
            if (name === "layerCount") return { code: `${value.code}.controller.layers.count`, type: INT };
            if (name === "parameterCount") return { code: `${value.code}.controller.parameters.count`, type: INT };
            if (name === "isInitialized") return { code: "true", type: BOOL };
            break;
        case "animStateInfo":
            this.classes.usesAnimator = true;
            if (name === "fullPathHash" || name === "shortNameHash" || name === "tagHash") return { code: `${value.code}.${name}`, type: INT };
            if (name === "normalizedTime" || name === "length" || name === "speed" || name === "speedMultiplier") return { code: `${value.code}.${name}`, type: FLOAT };
            if (name === "loop") return { code: `${value.code}.loop`, type: BOOL };
            break;
        case "animTransitionInfo":
            this.classes.usesAnimator = true;
            if (name === "userNameHash") return { code: `${value.code}.nameHash`, type: INT };
            if (name === "normalizedTime" || name === "duration") return { code: `${value.code}.${name}`, type: FLOAT };
            if (name === "anyState") return { code: `${value.code}.anyState`, type: BOOL };
            break;
        case "chunk":
            if (name === "at") return { code: `${value.code}.at`, type: INT3 };
            if (name === "dimension") return { code: `${value.code}.dimension`, type: INT };
            if (name === "group") return { code: `${value.code}.group`, type: VISIBILITY_GROUP };
            if (name === "audience") return { code: `${value.code}.audience`, type: AUDIENCE };
            if (name === "seen") return { code: `${value.code}.seen`, type: INT };
            if (name === "unloading") return { code: `${value.code}.unloading`, type: BOOL };
            if (name === "center") {
                this.needs.chunksStreaming = Math.max(this.needs.chunksStreaming, 1) as Access;
                return { code: `((float3(${value.code}.at) + float3(0.5)) * purrChunksStreaming.size)`, type: VEC3 };
            }
            if (name === "key") return { code: `Chunks.Key(${value.code})`, type: TEXT };
            break;
        case "entity": {
            const cls = value.type.of ?? this.narrowedAny(object);
            if (!cls) {
                // An entity of any class (`owner: Simulated`): what every one has
                if (name !== "position" && name !== "rotation" && name !== "owner" && name !== "alive") break;
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                if (name === "alive") return { code: `purrWorld.Exists(${value.code})`, type: BOOL };
                if (name === "owner") return { code: `purrWorld.Get<Owner>(${value.code}).player`, type: PLAYER };
                return this.classes.physics ? { code: `${this.anyPose(name, "Read")}(purrWorld, ${value.code})`, type: name === "position" ? VEC3 : QUAT }
                    : this.otherPose(value.code, name);
            }
            if (name === "position" || name === "rotation") {
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                if (this.classes.bodyOnSome(cls)) return this.eitherPoseRead(name, value.code);
                if (this.classes.bodyDimFor(cls) === 3) {
                    return { code: `purrWorld.Get<${PACKAGE}Body>(${value.code}).${name}`, type: name === "position" ? VEC3 : QUAT };
                }
                if (this.classes.bodyDimFor(cls) === 2) {
                    return { code: flatPose(`purrWorld.Get<${PACKAGE}Body>(${value.code})`, name), type: name === "position" ? VEC3 : QUAT };
                }
                return this.otherPose(value.code, name);
            }
            if (name === "owner") {
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                return { code: `purrWorld.Get<Owner>(${value.code}).player`, type: PLAYER };
            }
            if (name === "alive") {
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                return { code: `purrWorld.Has<${cls.name}>(${value.code})`, type: BOOL };
            }
            // Where TypeScript knows it's a class under the reference's (x instanceof Harvester), that class's
            const { field, owner } = this.readableField(this.narrowed(object, cls), name, node);
            if (value.row) {
                const rowClass = value.row.cls;
                if (owner === rowClass) {
                    return { code: `${this.readRow(value.row)}.${field.purr}`, type: field.type };
                }
                if (this.tree.isUnder(rowClass, owner)) {
                    throw this.refuse("PTS0002", node, `${name} belongs to ${owner.name}. Loop over ${owner.name}.findAll() and filter with instanceof ${rowClass.name}.`);
                }
            }
            this.needs.world = Math.max(this.needs.world, 1) as Access;
            const casted = value.type.of ? this.cast(value.code, value.type.of, owner) : `Entity<${owner.name}>(${value.code})`;
            // `other?.next`, a reference to nothing where `other` is: `?.` is the test, so purrc is told of it (Maybe)
            const asked = node.questionDotToken && (field.type.k === "entity" || field.type.k === "struct" && field.type.of.family || this.asksLate(node)) ? `Maybe(${casted})` : casted;
            return { code: `purrWorld.Get<${owner.name}>(${asked}).${field.purr}`, type: field.type };
        }
        default: break;
        }
        throw this.refuse("PTS0002", node.name, `${spoken(value.type)} has no ${name} in simulated code`);
    }

    /**
     * `if (other?.isDown())`: where `other` names nothing it is TypeScript's undefined, which no condition takes for true,
     * is equal to nothing but another, and has no place in a field. So it goes with what asks whether there is one.
     */
    private chained(node: ts.PropertyAccessExpression | ts.CallExpression | ts.ElementAccessExpression, value: Value): Value {
        if (!ts.isOptionalChain(node) || this.goesOn(node) || value.type.k === "void" || this.statementCall === node || this.isConstants(node)) return value;
        const { tests, once } = this.guards(node), hands = this.handsOn(node);
        if (once && hands === "runs") throw this.inConstFirst(once);
        // (`other?.alive` asks it already)
        if (!once && (!tests.length || tests.length === 1 && tests[0] === value.code)) return value;
        if (value.optional) { // `other?.aim`, which may be missing itself
            if (once) throw this.inConstFirst(once);
            const none = noneOf(value) === "undefined" ? "undefined" : "either", reached = noneOf(value) === "null" ? `(${allOf(tests).code})` : undefined;
            return { code: `(${allOf(tests).code} ? ${value.there ? `(${value.there} ? ${value.code} : null)` : value.code} : null)`, type: value.type, optional: none, reached };
        }
        const found: Value = { ...value };
        return { ...value, ...(value.type.k === "bool" && !once ? { code: `(${[...tests, held(value, STRENGTH["&&"])].join(" && ")})`, strength: undefined }
                 : hands && !once ? this.guarded(value, tests) : {}),
                 missing: { value: found, tests, once } };
    }

    /** What `node`, a chain, hands on after a `?.`, and whether that does something. */
    private handsOn(node: ts.Expression): "runs" | "reads" | null {
        return handedOn(this.checker, node, call => this.onlyAsks(call));
    }

    /** `value`, of a chain, as one that is only worked out where `tests` hold, and is none elsewhere. */
    private guarded(value: Value, tests: readonly string[]): Value {
        const { k } = value.type, none = value.optional ? "null" : k === "entity" || k === "defined" ? "default" : k === "struct" && value.type.of.family ? `${value.type.of.name} { }` : null;
        if (!tests.length || !none) return value;
        return { ...value, code: `(${allOf(tests).code} ? ${value.there ? `(${value.there} ? ${value.code} : null)` : value.code} : ${none})`, there: undefined, strength: undefined };
    }

    /** What the `?.`s of the chain `node` ends ask, the first of them first, and what is before one and can't be asked twice (`once`). */
    private guards(node: ts.Expression): { readonly tests: string[]; readonly once: ts.Expression | undefined } {
        const tests = this.askedOf(node);
        if (tests.length && this.done.has(node)) throw this.mayBeUndefined(node); // It changed what it's called on, so there's no asking it now
        let once: ts.Expression | undefined;
        for (let at: ts.Expression = node; ts.isPropertyAccessExpression(at) || ts.isCallExpression(at) || ts.isElementAccessExpression(at); at = skipOuter(at.expression)) {
            if (!at.questionDotToken || ts.isCallExpression(at)) continue;
            if (!this.steadily(at.expression)) {
                once ??= at.expression;
                continue;
            }
            const of = this.expression(at.expression);
            if (!of.optional && (of.type.k === "wheel" || isNav(of.type))) tests.unshift(this.truth(at.expression, of, true).code);
            if (of.optional || of.type.k !== "entity" && of.type.k !== "defined" || of.row) continue;
            if (of.type.of && of.type.k === "entity") tests.unshift(this.there(of.type.of, of.code));
            else tests.unshift(this.namesOne(at.expression, of, true).code);
        }
        return { tests, once };
    }

    /** Whether more of the chain `node` is in follows it: `other?.next` of `other?.next.hp`. */
    private goesOn(node: ts.Expression): boolean {
        return ts.isOptionalChain(node.parent) && (node.parent as ts.PropertyAccessExpression).expression === node;
    }

    /** What is said beside the chain `node` is in, `other?.hp === best` or `other?.hp ?? best`: `best`. Null for one that isn't beside anything. */
    private besideChain(node: ts.Expression): { readonly by: ts.BinaryExpression; readonly other: ts.Expression } | null {
        while (this.goesOn(node)) node = node.parent as ts.Expression;
        while (ts.isParenthesizedExpression(node.parent) || ts.isNonNullExpression(node.parent)) node = node.parent;
        const by = node.parent;
        return ts.isBinaryExpression(by) && (isEquality(by.operatorToken.kind) || by.operatorToken.kind === ts.SyntaxKind.QuestionQuestionToken && by.left === node)
            ? { by, other: by.left === node ? by.right : by.left } : null;
    }

    /** Whether what `node`, of a chain, is read of is looked at before anything asks whether there is one: it's no mistake then, and purrc is told so (Maybe). */
    private asksLate(node: ts.PropertyAccessExpression | ts.CallExpression): boolean {
        const on = ts.isCallExpression(node) ? (node.expression as ts.PropertyAccessExpression).expression : node.expression;
        if (!this.placed(on)) return true;
        const beside = this.besideChain(node);
        return !!beside && isEquality(beside.by.operatorToken.kind) && !this.placed(beside.other);
    }

    /**
     * `this.nearest()?.hp ?? 0`, `this.nearest()?.hp === 3`: whether there is one is asked beside what it has, so what has
     * a call in it is worked out once, on a line before. A condition alone needs none (truth), but where what it hands on
     * is to run only where there is one. `const hp = this.nearest()?.hp`, which hands on that there's none, does.
     */
    private askOnce(node: ts.PropertyAccessExpression | ts.CallExpression): void {
        if (!ts.isOptionalChain(node) || this.goesOn(node) || this.statementCall === node || !this.besideChain(node) && !this.handsOn(node) && this.isCondition(node) || this.isConstants(node) || !this.first(node)) return;
        this.onceEach(node);
    }

    /** Whether all that is asked of `node` is whether it's true. */
    private isCondition(node: ts.Node): boolean {
        const up = node.parent, isLogic = ts.isBinaryExpression(up) && (up.operatorToken.kind === ts.SyntaxKind.AmpersandAmpersandToken || up.operatorToken.kind === ts.SyntaxKind.BarBarToken);
        return ts.isIfStatement(up) || ts.isWhileStatement(up) || ts.isDoStatement(up) || ts.isForStatement(up) || ts.isPrefixUnaryExpression(up) && up.operator === ts.SyntaxKind.ExclamationToken
            || ts.isConditionalExpression(up) && up.condition === node || (isLogic || ts.isParenthesizedExpression(up) || ts.isNonNullExpression(up)) && this.isCondition(up);
    }

    /** Whether the chain `node` is read of a constant as one, with what its `?.`s ask: `PAIRS[this.kind]?.orc`. */
    private isConstants(node: ts.Expression): boolean {
        const { outside } = this.classes, { tables } = this.ctx.helpers.wholes;
        return !!outside.source(node) && (outside.value(node) !== undefined || typeof (tables.of(node, true) ?? "") !== "string");
    }

    /** Works out on a line before each part of the chain `node` ends that a `?.` asks of, and that has a call in it. */
    private onceEach(node: ts.Expression): void {
        const asked: ts.Expression[] = [];
        for (let at: ts.Expression = node; ts.isPropertyAccessExpression(at) || ts.isCallExpression(at) || ts.isElementAccessExpression(at); at = skipOuter(at.expression)) {
            if (at.questionDotToken && !ts.isCallExpression(at) && !this.steadily(at.expression)) asked.unshift(skipOuter(at.expression));
        }
        for (const e of asked) {
            // `this.slots.splice(i, 1)[0]?.hp`, `this.slots.filter(...)[0]?.hp`: a list that only this line has
            if (ts.isElementAccessExpression(e) && !this.keeps(e.expression) && !this.mayNotRun(e)) this.keptOnce(skipOuter(e.expression), this.expression(e.expression));
            if (ts.isElementAccessExpression(e)) { // `this.items[this.next()]?.hp`: found by its place, which says whether there is one
                if (this.mayNotRun(e)) this.keptOnce(e, this.asItIs(e));
                else this.holdStill(e);
                continue;
            }
            if (this.isGotten(e) && !this.mayNotRun(e)) { // `this.byId.get(this.next())?.hp`: by its key
                this.holdStill(e);
                continue;
            }
            const value = this.expression(e);
            if (!value.optional && value.type.k !== "entity" && value.type.k !== "defined" && value.type.k !== "struct" || value.there || value.missing) continue;
            this.keptOnce(e, value);
        }
    }

    /** `value`, what `e` is, worked out on a line before. */
    private keptOnce(e: ts.Expression, value: Value): Value {
        if (ts.isOptionalChain(e)) value = this.guarded(value, this.guards(e).tests);
        const kept = { ...value, code: `purrOnce${++this.temps}`, strength: undefined };
        this.ahead(`var ${kept.code} = ${value.code};`);
        this.done.set(e, kept);
        return kept;
    }

    /** Whether the reference `entity`, of `cls`, names one. */
    private there(cls: SimClass, entity: string): string {
        this.needs.world = Math.max(this.needs.world, 1) as Access;
        return `purrWorld.Has<${cls.name}>(${entity})`;
    }

    /**
     * `target !== null` (`names`) or `=== null`: whether the reference names an object that is in the match. One that was
     * destroyed is null, as in every engine, so the World is asked. What the tick itself gave is there or is none, as
     * nothing is destroyed before the tick ends, and is asked with no lookup.
     */
    private namesOne(node: ts.Expression, value: Value, names: boolean): Value {
        if (value.code === "default" || value.row || this.givenNow(node)) return beside(value, names ? "!=" : "==", "default");
        this.needs.world = Math.max(this.needs.world, 1) as Access;
        const exists: Value = { code: `purrWorld.Exists(${value.code})`, type: BOOL }; // (True of one just spawned too, and waits for no other system)
        return names ? exists : not(exists);
    }

    /** Whether the simulation gave `node` this tick: a parent, what a ray, a query or an event met, or a const of one, which no wait came after. */
    private givenNow(node: ts.Expression): boolean {
        const at = skipOuter(node);
        if (ts.isPropertyAccessExpression(at)) {
            if (at.name.text === "parent") return true;
            if (at.name.text !== "entity" && at.name.text !== "other") return false;
            const from = this.expression(at.expression).type; // An event of the game's own names what its sender put in it
            return (from.k === "rayHit" || from.k === "event" && !!from.physics) && !this.method.isAsync && ts.isIdentifier(skipOuter(at.expression));
        }
        if (!ts.isIdentifier(at) || this.method.isAsync) return false;
        const made = this.checker.getSymbolAtLocation(at)?.valueDeclaration;
        return !!made && ts.isVariableDeclaration(made) && !!made.initializer && !!(ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const)
            && this.givenNow(made.initializer);
    }

    /** What is wrong with `name` in simulated code where it's this machine's by its type. */
    private pagesOwn(cls: SimClass, name: string): string | null {
        const holds = this.tree.pageTyped(name, cls);
        return holds ? notInMatch(this.method.name, name, holds) : null;
    }

    private readableField(cls: SimClass, name: string, node: ts.Node) {
        const found = this.tree.field(name, cls);
        if (found) return found;
        if (this.tree.isLocal(name, cls)) {
            throw this.refuse("PTS0002", node, this.pagesOwn(cls, name) ?? `${cls.name}.${name} is @local. Read it in a @view method.`);
        }
        if (name === "isOwner") {
            throw this.refuse("PTS0002", node, `isOwner only works on the page. Compare owners here: this.owner === ${this.filter ? this.filter.sender?.name ?? "player" : "sender"}`);
        }
        if (this.classes.refusedField(cls, name)) throw new Refused();
        throw this.refuse("PTS0002", node, this.tree.method(name, cls)
            ? `${cls.name}.${name} is a method. Call it.`
            : `${cls.name} has no simulated field ${name}`);
    }

    /** The class whose statics `node` reaches: `Runner`, or `this` in a static method. */
    private staticsAt(node: ts.Expression): SimClass | undefined {
        if (node.kind === ts.SyntaxKind.ThisKeyword) return this.method.isStatic ? this.method.owner : undefined;
        if (!ts.isIdentifier(node) || this.find(node.text)) return undefined;
        return this.classAt(node);
    }

    /** The class `node` names. `calls`: the static method called on it, by which a plain class is known for one of the match's. */
    private classAt(node: ts.Expression, calls?: string): SimClass | undefined {
        if (node.kind === ts.SyntaxKind.ThisKeyword) return this.method.isStatic ? this.method.owner : undefined;
        if (!ts.isIdentifier(node) || this.find(node.text)) return undefined;
        const plain = calls === undefined ? undefined : this.classes.plainAt(this.checker.getSymbolAtLocation(node), calls);
        if (plain) return plain;
        const cls = this.classes.classOf(this.checker.getSymbolAtLocation(node));
        return cls?.kind === "simulated" ? cls : undefined;
    }

    /**
     * A call, or a `new`, with what the engine's own members are given worked out as TypeScript does: once, and in the order it's written.
     * The Purr one becomes may have it twice (`animator.play(name, layer)`), or in another order (`Physics3D.sweep(body, by,
     * { from })`), so where a call in it changes something, all up to that is worked out on lines before.
     */
    private inTurn(node: ts.CallExpression | ts.NewExpression, want?: PType, work = (): Value => ts.isNewExpression(node) ? this.construct(node, want) : this.call(node, want)): Value {
        const { temps, edits, out } = this, wrote = out.at, had = edits.length;
        const value = work();
        if (!this.givenCall(node)) return value;
        const parts = this.partsOf(node).filter(p => this.made.has(p) && (this.acts(p) || readsState(p)));
        const last = parts.map(p => this.changesMatch(p)).lastIndexOf(true);
        if (last < 0) return value;
        // The same call again, with a name in the place of each
        const again = (keep: (part: ts.Expression, i: number) => string): Value => {
            parts.forEach((part, i) => {
                const code = keep(part, i);
                if (code) this.done.set(part, { ...this.made.get(part)!, code, strength: undefined });
            });
            edits.length = had;
            return work();
        };
        // What it wrote before itself: lines of its parts, which are made once, and with those made, lines of its own
        const used = this.temps, given = edits.slice(had), before = out.cut(wrote);
        const its = again((_, i) => `purrPart${i}_`).code, own = out.cut(wrote).lines, shape = [...own, its].join("\n"), places = parts.map((_, i) => shape.split(`purrPart${i}_`).length - 1);
        for (const part of parts) this.done.delete(part);
        edits.splice(had, edits.length, ...given);
        this.temps = before.lines.length ? used : temps;
        out.put(before);
        const twice = parts.findIndex((p, i) => places[i]! > 1 && this.changesMatch(p));
        const late = parts.findIndex((p, i) => parts.slice(i + 1).some((next, j) => places[i] && places[i + 1 + j] && (this.changesMatch(p) || this.changesMatch(next))
            && shape.indexOf(`purrPart${i + 1 + j}_`) < shape.lastIndexOf(`purrPart${i}_`)));
        if (twice < 0 && late < 0) return value;
        const wrong = parts[twice < 0 ? late : twice]!;
        if (own.length || this.statementCall !== node && !this.first(node)) {
            throw this.refuse("PTS0002", wrong, `The match can't work out ${wrong.getText()} first in this line. ` +
                `Store it on a line before: const kept = ${wrong.getText()};`);
        }
        const { node: line, indent } = this.line!;
        return again((part, i) => {
            if (i > last) return "";
            const name = `purrOnce${++this.temps}`;
            this.out.line(indent, `var ${name} = ${this.made.get(part)!.code};`, line);
            return name;
        });
    }

    /** What a call of the engine's is given, in the order it's written: what it's called on, where that is a value, each argument, and each of an object's and a list's own. */
    private partsOf(node: ts.CallExpression | ts.NewExpression): ts.Expression[] {
        const parts: ts.Expression[] = [];
        const add = (e: ts.Expression): void => {
            const at = skipOuter(e);
            if (ts.isObjectLiteralExpression(at)) at.properties.forEach(p => { if (ts.isPropertyAssignment(p)) add(p.initializer); });
            else if (ts.isArrayLiteralExpression(at)) at.elements.forEach(add);
            else if (this.isNewSettings(at)) at.arguments?.forEach(add);
            else if (!ts.isFunctionLike(at) && !ts.isSpreadElement(at)) parts.push(at);
        };
        const callee = skipOuter(node.expression);
        if (ts.isCallExpression(node) && ts.isPropertyAccessExpression(callee)) {
            const on = this.made.get(skipOuter(callee.expression))?.type.k;
            if (on && ["int", "float", "bool", "text", "vec2", "vec3", "quat", "player", "entity"].includes(on)) add(callee.expression);
        }
        node.arguments?.forEach(add);
        return parts;
    }

    /** Whether something in `node` that is still to be worked out changes anything but its own variables: a method of the game's that only reads doesn't. */
    private changesMatch(node: ts.Node, seen = new Set<ts.Node>()): boolean {
        if (this.done.has(node)) return false;
        if (isEffect(node) && !this.onlyAsks(node)) {
            if (ts.isAwaitExpression(node)) return true;
            if (ts.isCallExpression(node) || ts.isNewExpression(node) || ts.isPropertyAccessExpression(node)) {
                const runs = this.ctx.helpers.callees(node);
                if (!runs.length) return true;
                for (const run of runs.filter(r => !seen.has(r))) {
                    seen.add(run);
                    if (this.changesMatch(run, seen)) return true;
                }
            } else {
                const place = skipOuter(ts.isBinaryExpression(node) ? node.left : (node as ts.PrefixUnaryExpression).operand);
                if (!ts.isIdentifier(place) || !seen.size) return true;
            }
        }
        return !!ts.forEachChild(node, n => this.changesMatch(n, seen) || undefined);
    }

    private entityAt(node: ts.Expression): SimEntity | undefined {
        if (!ts.isIdentifier(node) || this.find(node.text)) return undefined;
        return this.classes.entityOf(this.checker.getSymbolAtLocation(node));
    }

    private call(node: ts.CallExpression, want?: PType): Value {
        const callee = node.expression;
        const shared = this.classes.shared;
        if (shared.helpers.size || shared.commands.size) {
            const name = shared.name(this.checker, this.checker.getSymbolAtLocation(callee)), command = shared.commands.get(name);
            if (command && this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
            if (command && this.worker) throw this.workerCant(node, `send ${name}, a command of the match's`, "Send it where the page awaits the worker.");
            const helper = command ?? shared.helpers.get(name);
            if (helper) {
                const args = this.args(node, [helper.required, helper.params.length]);
                const values = args.map((a, i) => this.typed(a, helper.params[i]!));
                return { code: helper.name + "(" + values.join(", ") + ")", type: helper.result };
            }
        }
        const three = THREE_MATHS.get(threeMath(this.checker, callee) ?? "");
        if (three) return this.threeMath(three, node, want);
        const outer = this.outerCall(callee, node);
        if (outer) return outer;
        if (ts.isPropertyAccessExpression(callee)) {
            const name = callee.name.text;
            const object = skipOuter(callee.expression);
            if (SIMULATEDS.has(name)) {
                const own = this.checker.getSymbolAtLocation(callee.name)?.valueDeclaration; // `@simulate send()`, called by its name too
                if (isMarked(own) && ts.isClassLike(own.parent)) throw this.refuse("PTS0006", callee.name, takenSaid(name, own.parent.name?.text));
            }
            if (filterOf(this.method) && isConsole(object, this.checker)) return this.logged(node);
            if (ts.isIdentifier(object) && object.text === "Math" && !this.find("Math")) return this.math(name, node, want?.k === "int" ? INT : undefined);
            if (ts.isIdentifier(object) && object.text === "Object" && !this.find("Object") && ["keys", "values", "entries"].includes(name)) return this.namesOf(node, name);
            const own = ts.isIdentifier(object) ? ownName(this.checker, this.checker.getSymbolAtLocation(object)) : undefined;
            if (this.worker && own && MATCH_OWN.has(own)) throw this.workerCant(node, `use ${own}.${name}(...), which is the match's`, "Pass the values it needs as parameters.");
            if (own === "Workers") throw this.workersCall(node);
            if (own === "Quat") return this.quatStatic(name, node);
            if (own === "PlayerCamera") return this.playerCameraOf(callee, node);
            if (own === "Match") {
                if (name === "send") return this.sendEvent(node, null);
                if (name === "finish") {
                    if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
                    this.args(node, 0);
                    return { code: "Scene.Finish()", type: VOID };
                }
                if (name === "wait" || name === "nextTick") {
                    throw this.refuse("PTS0002", node, `Await Match.${name} in an async method: await Match.${name}(${name === "wait" ? "seconds" : ""})`);
                }
                throw this.refuse("PTS0002", callee.name, `Match has no method ${name}. Use Match.send, Match.wait, Match.nextTick or Match.finish.`);
            }
            if (own === "Session") {
                throw this.refuse("PTS0003", node, `Session.${name}(...) can't be used in simulated code. ` +
                    "Use it in page code, View(() => ...), @on(T) @local or @view.");
            }
            if (own === "Physics3D" || own === "Physics2D") {
                const dim: PhysicsDim = own === "Physics3D" ? 3 : 2;
                if (jointSpec(dim, name)) return this.physicsJoint(dim, name, node);
                return this.physicsQuery(dim, name, node);
            }
            if (own === "PurrMeshCollider") return this.meshColliderCall(name, node);
            if (own === "Chunks") return this.chunksCall(name, node);
            if (own === "Audience") return this.audienceStaticCall(name, node);
            if (own === "Visibility") return this.visibilityCall(name, node);
            if (own === "Navigation") return this.groundCall(name, node, callee);
            if (ts.isPropertyAccessExpression(object) && name === "fromMesh"
                && ownName(this.checker, this.checker.getSymbolAtLocation(object)) === "Navigation.NavMesh") {
                if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
                const [meshArg] = this.args(node, 1);
                return { code: `Navigation.FromMesh(${this.typed(meshArg!, GEO_MESH)})`, type: NAV_MESH };
            }
            if (own === "PurrAnimator") {
                if (name === "stringToHash") {
                    const [arg] = this.args(node, 1);
                    const literal = textOf(arg!);
                    if (literal === null) {
                        throw this.refuse("PTS0002", arg!, "PurrAnimator.stringToHash needs a string literal, like PurrAnimator.stringToHash(\"Punch\")");
                    }
                    this.classes.usesAnimator = true;
                    return { code: intText(animatorHash(literal)), type: INT };
                }
                throw this.refuse("PTS0002", callee.name, `PurrAnimator has no static method ${name}. Use stringToHash.`);
            }
            if (ts.isPropertyAccessExpression(object) && (name === "run" || name === "reset")) {
                const btCls = this.staticsAt(object.expression);
                const bt = btCls?.behaviorTrees.find(b => b.name === object.name.text);
                if (bt) return this.behaviorTreeCall(bt, name, node);
            }
            const event = this.eventAt(object);
            if (event) {
                throw this.refuse("PTS0002", node, `Send an event with Match.send: Match.send(${event.name}, { ... })`);
            }
            const definedEnt = this.entityAt(object);
            if (definedEnt) {
                if (name === "spawn") return this.spawnEntity(definedEnt, node);
                if (name === "findAll") {
                    throw this.refuse("PTS0002", node, loopedOver(definedEnt.name, node));
                }
                throw this.refuse("PTS0002", callee.name, `${definedEnt.name} has no ${name}. Use ${definedEnt.name}.spawn(...) or ${definedEnt.name}.findAll().`);
            }
            const cls = this.classAt(object, name);
            const plain = cls?.kind === "plain" ? this.tree.method(name, cls, true) : this.classes.plainMethod(callee.name);
            if (plain && !plain.isStatic) return this.plainCall(plain, callee, node);
            if (plain) {
                this.plainReady(plain, node);
                return this.helperCall(this.tree.variant(plain, plain.owner, "function"), node, "static");
            }
            if (cls) {
                if (name === "spawn") return this.spawn(cls, node);
                if (name === "findAll") {
                    throw this.refuse("PTS0002", node, loopedOver(cls.name, node, true));
                }
                // A static is its declaring class's: Harvester.make(), where Unit declares it, is Unit's
                const method = this.tree.method(name, cls, true);
                if (method) return this.helperCall(this.tree.variant(method, method.owner, "function"), node, "static");
                throw this.refuse("PTS0002", callee.name, `${cls.name} has no simulated static method ${name}`);
            }
            // Component parameter methods: crate.destroy(), controller.move(...), controller.simpleMove(...), anim.setTrigger(...)
            if (ts.isIdentifier(object)) {
                const local = this.find(object.text);
                if (local?.componentParam && isNav(local.type)) return this.navMethod(local.type.k, local, name, node, callee);
                if (local?.componentParam?.kind === "animator") {
                    return this.animatorMethod(local.purr, local.componentParam.tsName, name, node);
                }
                if (local?.componentParam?.kind === "physics" && local.type.k === "physicsComp" && local.type.name === "CharacterController") {
                    if (name === "move" || name === "simpleMove") {
                        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
                        const [vecExpr] = this.args(node, 1);
                        const vec = this.typed(vecExpr!, VEC3);
                        this.needs.physics = Math.max(this.needs.physics, 1) as Access;
                        this.needs.time = true;
                        this.needs.param(local.componentParam.tsName, 2);
                        let bodyCode: string;
                        if (this.bodyParamName) {
                            this.needs.param(this.bodyParamName, 2);
                            bodyCode = this.purrName(this.bodyParamName);
                        } else {
                            this.needs.body = 2;
                            bodyCode = "purrBody";
                        }
                        let capCode: string;
                        if (this.capsuleParamName) {
                            this.needs.param(this.capsuleParamName, 1);
                            capCode = this.purrName(this.capsuleParamName);
                        } else {
                            this.needs.capsule = Math.max(this.needs.capsule, 1) as Access;
                            capCode = "purrCapsule";
                        }
                        const fn = name === "move" ? "purrMoveCharacter" : "purrSimpleMoveCharacter";
                        this.support.add(fn);
                        return {
                            code: `${fn}(purrPhysics, ${bodyCode}, ${local.purr}, ${capCode}, ${vec}, purrTime.delta)`,
                            type: name === "move" ? INT : BOOL,
                        };
                    }
                    throw this.refuse("PTS0002", callee.name,
                        `Physics3D.CharacterController has no method ${name}. Use move(motion) or simpleMove(speed).`);
                }
                if (local?.componentParam?.kind === "simulated") {
                    if (name === "destroy") {
                        this.args(node, 0);
                        return { code: `${this.self()}.Destroy()`, type: VOID };
                    }
                    if (name === "snap") {
                        this.snapHere(node);
                        this.args(node, 0);
                        return { code: `${this.self()}.Snap()`, type: VOID };
                    }
                    if (name === "send") return this.sendEvent(node, this.self());
                    if (name === "giveOwnership") return this.ownershipCall(this.self(), node, true);
                    if (name === "removeOwnership") return this.ownershipCall(this.self(), node, false);
                }
            }
            if (name === "setParent" && !this.isInput) {
                const child = this.ownReceiver(object)
                    ? { code: this.self(), type: { k: "entity" as const, of: this.owner } }
                    : this.receiver(object);
                this.requireTransform(child.type, object);
                const [parent, stays] = this.args(node, [1, 2]);
                const up = this.parentArgument(parent!);
                const keep = stays ? this.typed(stays, BOOL) : "true";
                if (keep === "true") this.checkLocalWrites(node, object, parent!);
                const asked = callee.questionDotToken ? `Maybe(${child.code})` : child.code;
                return { code: `${asked}.SetParent(${up}${keep === "true" ? "" : ", " + keep})`, type: VOID };
            }
            if (object.kind === ts.SyntaxKind.SuperKeyword && !this.isInput) return this.superCall(name, node);
            if (object.kind === ts.SyntaxKind.ThisKeyword && !this.method.isStatic && !this.isInput && !this.plain) {
                if (name === "destroy") {
                    this.args(node, 0);
                    return { code: `${this.self()}.Destroy()`, type: VOID };
                }
                if (name === "snap") {
                    this.snapHere(node);
                    this.args(node, 0);
                    return { code: `${this.self()}.Snap()`, type: VOID };
                }
                if (name === "send") return this.sendEvent(node, this.self());
                if (name === "giveOwnership") return this.ownershipCall(this.self(), node, true);
                if (name === "removeOwnership") return this.ownershipCall(this.self(), node, false);
                // The body the class it's compiled for runs: its own override, or the nearest above it
                const method = this.tree.method(name, this.runsFor);
                if (method) return this.helperCall(this.tree.variant(method, this.runsFor, "function"), node, "this");
            }
            const value = this.beforeDot(callee.expression);
            if (value.optional && !(value.type.k === "map" || value.type.k === "list" || value.type.k === "set")) throw this.mayBeMissing(value, object);
            if (value.type.k === "wheel") return this.wheelMethod(value, name, node, callee);
            if (isNav(value.type)) return this.navMethod(value.type.k, value, name, node, callee);
            if (value.type.k === "camera" || value.type.k === "ray") return this.cameraMethod(value, name, node);
            if (isVector(value.type) || value.type.k === "quat") return this.vectorMethod(value, name, node);
            if (value.type.k === "text") return this.textMethod(value, name, node);
            if (value.type.k === "geoMesh") return this.geoMeshMethod(value, name, node);
            if (value.type.k === "geoBounds") return this.geoBoundsMethod(value, name, node);
            if (value.type.k === "navMesh") return this.navMeshMethod(value, name, node);
            if (value.type.k === "audience") return this.audienceMethod(value, name, node);
            if (value.type.k === "animStateInfo") return this.animStateMethod(value, name, node);
            if (value.type.k === "animTransitionInfo") return this.animTransitionMethod(value, name, node);
            if (value.type.k === "list") return this.listMethod(value, name, node, object, want);
            if (value.type.k === "map") return this.mapMethod(value, name, node, object);
            if (value.type.k === "set") return this.setMethod(value, name, node, object);
            if (isNumber(value.type) && name === "toFixed") {
                this.args(node, 1);
                const digits = node.arguments[0]!;
                const n = ts.isNumericLiteral(digits) ? Number(digits.text) : NaN;
                if (!Number.isInteger(n) || n < 0 || n > 9) {
                    throw this.refuse("PTS0002", digits, "toFixed needs a literal number of decimals from 0 to 9");
                }
                return { code: `$"{(${this.operand(value, FLOAT, object)}):F${n}}"`, type: TEXT };
            }
            if ((isNumber(value.type) || value.type.k === "bool") && name === "toString") {
                this.args(node, 0);
                return { code: `("" + (${this.operand(value, value.type, object)}))`, type: TEXT };
            }
            // `target?.destroy();`: `?.` is the test, so purrc is told of it (Maybe)
            const asked = callee.questionDotToken ? `Maybe(${value.code})` : value.code;
            if (value.type.k === "defined") {
                if (name === "destroy") {
                    this.args(node, 0);
                    return { code: `${asked}.Destroy()`, type: VOID };
                }
                if (name === "snap") {
                    this.snapHere(node);
                    this.args(node, 0);
                    return { code: `${value.code}.Snap()`, type: VOID };
                }
                if (name === "send") return this.sendEvent(node, value.code);
                if (name === "giveOwnership") return this.ownershipCall(asked, node, true);
                if (name === "removeOwnership") return this.ownershipCall(asked, node, false);
                throw this.refuse("PTS0002", callee.name, `${value.type.of.name} has no method ${name}. Call a component's method, like item.crate.method(), ` +
                    "or destroy, snap, send, giveOwnership or removeOwnership.");
            }
            if (value.type.k === "entity") {
                if (name === "destroy") {
                    this.args(node, 0);
                    return { code: `${asked}.Destroy()`, type: VOID };
                }
                if (name === "snap") {
                    this.snapHere(node);
                    this.args(node, 0);
                    return { code: `${value.code}.Snap()`, type: VOID };
                }
                if (name === "send") return this.sendEvent(node, value.code);
                if (name === "giveOwnership") return this.ownershipCall(asked, node, true);
                if (name === "removeOwnership") return this.ownershipCall(asked, node, false);
                const of = value.type.of ?? this.narrowedAny(object);
                const cls = of ? this.narrowed(object, of) : null;
                if (cls && this.tree.method(name, cls)) {
                    const typedEntity: Value = value.type.of ? value : { ...value, code: `Entity<${cls.name}>(${value.code})`, type: { k: "entity", of: cls } };
                    return this.otherCall(cls, name, node, typedEntity);
                }
                throw this.refuse("PTS0002", callee.name, cls
                    ? `${cls.name} has no simulated method ${name}`
                    : `${object.getText()} can be any class. Give it a type, like Ball | null, to call ${name}.`);
            }
            if (value.type.k === "physicsComp" && value.type.name === "TilemapCollider" && (name === "isSolid" || name === "setSolid")) return this.tilesCall(node, object, value, name);
            if (value.type.k === "physicsComp") {
                throw this.refuse("PTS0002", callee.name, `Physics${value.type.dim}D.${value.type.name} has no method ${name}. ` +
                    fieldsInstead(value.type.dim, value.type.name, object.getText(), name));
            }
            if (!this.worker && !this.checker.getSymbolAtLocation(callee.name))
                throw this.refuse("PTS0002", callee.name, `${object.getText()} is ${spoken(value.type)}, which has no method ${name}`);
        }
        if (ts.isIdentifier(callee) && callee.text === "String" && !this.find("String")) {
            this.args(node, 1);
            const [shown] = this.args(node, 1);
            return { code: `("" + (${this.textShown(shown!).code}))`, type: TEXT };
        }
        const where = this.declaredWhere(this.checker.getSymbolAtLocation(callee));
        if (this.worker) {
            throw this.workerCant(node, `call ${callee.getText()}, which is ${where}`,
                "Call it in the @view or the page code that awaits the worker, with what the worker made.", "is written as simulated code");
        }
        if (where === "page code" && this.isPageFunction(callee)) {
            throw this.refuse("PTS0003", node, `${callee.getText()} is a plain function, which simulated code can't call. Make it a method or a ` +
                "static method of a Simulated class. If it only shows something, call it in View(() => ...) or @view.");
        }
        if (callee.getText() === "Array" && where === "part of JavaScript or the browser") throw this.refuse("PTS0002", node, noArray("Array(...)"));
        throw this.refuse("PTS0003", node, `${callee.getText()} is ${where}. Simulated code can't call it. Move it to View(() => ...) or @view.`);
    }

    /** A call of a function outside the classes, `clamp(3)` or `Utils.clamp(3)`. Null for any other, and for a static method of a plain class that the match has. */
    private outerCall(callee: ts.Expression, node: ts.CallExpression, awaited = false): Value | null {
        const { helpers } = this.ctx;
        if (ts.isPropertyAccessExpression(callee) && (this.classes.plainMethod(callee.name)
            || this.classes.plainAt(this.checker.getSymbolAtLocation(skipOuter(callee.expression)), callee.name.text))) return null;
        const outer = helpers.outerAt(callee), method = outer && this.classes.outsideMethod(outer);
        if (!method) {
            const cannot = this.worker ? null : helpers.outerCannot(callee);
            if (cannot) throw this.refuse("PTS0003", node, cannot);
            return null;
        }
        if (method.signature) {
            this.problems.push(...method.signature);
            throw new Refused();
        }
        return this.helperCall(this.tree.variant(method, method.owner, "function"), node, "static", awaited);
    }

    /** `tiles.isSolid(col, row)`, `level.tiles.setSolid(col, row, false)`: a cell of a TilemapCollider's, on its own entity (DUG_TILES). */
    private tilesCall(node: ts.CallExpression, object: ts.Expression, tiles: Value, name: "isSolid" | "setSolid"): Value {
        if (!tiles.part) {
            throw this.refuse("PTS0002", node, `${object.getText()} is a copy here, which has none of its tiles. Call ${name} on the entity's own, like level.tiles.${name}(...), ` +
                "or in the @simulate or @on method that asks for the TilemapCollider as a parameter.");
        }
        const given = this.args(node, name === "isSolid" ? 2 : 3), cell = given.slice(0, 2).map(n => this.cellOf(n)).join(", ");
        if (name === "isSolid") {
            this.needs.world = Math.max(this.needs.world, 1) as Access;
            return { code: `PurrIsSolid(purrWorld.Get<Tiles.Tilemap>(${tiles.part}), ${cell})`, type: BOOL };
        }
        this.needs.world = 2;
        return { code: `PurrSetSolid(purrWorld, ${tiles.part}, ${cell}, ${this.coerce(this.expression(given[2]!, BOOL), BOOL, given[2]!)})`, type: VOID };
    }

    /** A cell's column or row: the one a fraction is in, as the page has it. */
    private cellOf(node: ts.Expression): string {
        const at = this.expression(node, INT);
        return at.type.k === "float" ? `int(Math.Floor(${at.code}))` : this.coerce(at, INT, node);
    }

    /** A function of the project's own: `function clamp(...) {}` or `const clamp = (...) => ...`, here or imported. */
    private isPageFunction(callee: ts.Expression): boolean {
        const symbol = this.checker.getSymbolAtLocation(callee);
        const declared = (symbol && symbol.flags & ts.SymbolFlags.Alias ? this.checker.getAliasedSymbol(symbol) : symbol)?.declarations?.[0];
        if (!declared || declared.getSourceFile().isDeclarationFile || /[\\/]node_modules[\\/]/.test(declared.getSourceFile().fileName)) return false;
        const body = ts.isVariableDeclaration(declared) && declared.initializer ? skipOuter(declared.initializer) : declared;
        return ts.isFunctionDeclaration(body) || ts.isArrowFunction(body) || ts.isFunctionExpression(body);
    }

    /** Whether the match may run a plain class's `method`: said where it is declared, or called. */
    private plainReady(method: SimMethod, node: ts.Node): void {
        const { name, owner } = method;
        if (method.signature) {
            this.problems.push(...method.signature);
            throw new Refused();
        }
        if (method.isAsync) {
            throw this.refuse("PTS0002", node, `${owner.name}.${name} is async, and what it's called on may be gone after a wait. Wait in the simulated class's ` +
                `method that calls it, or keep a time in ${owner.name} and look at Match.time.`);
        }
    }

    /** Whether a value of a family is one of a class (`names`), or null. */
    private isThere(value: Value, struct: SimStruct, names: boolean): Value {
        if (value.optional) { // `list.find(...)`, whose own may be null too
            const none = this.isNone(value, !names), has = this.isThere(found(value), struct, names);
            return { code: `(${none.code} ${names ? "&&" : "||"} ${has.code})`, type: BOOL };
        }
        return beside({ code: `${held(value, STRENGTH["."])}.${struct.family!.tag}`, type: INT }, names ? "!=" : "==", "0");
    }

    /** Whether a value of a family is of one of `kinds`. */
    private isKind(value: Value, struct: SimStruct, kinds: readonly number[]): Value {
        if (value.optional && kinds.length) return { code: `(${this.isNone(value, false).code} && ${this.isKind(found(value), struct, kinds).code})`, type: BOOL };
        const on = `${held(value, STRENGTH["."])}.${struct.family!.tag}`;
        const tests = kinds.map(k => `${on} == ${k}`);
        return !tests.length ? { code: "false", type: BOOL } : tests.length === 1 ? { code: tests[0]!, type: BOOL, strength: STRENGTH["=="] }
            : { code: `(${tests.join(" || ")})`, type: BOOL };
    }

    /** Whether `node` may be worked out twice: a variable, a field or an element, with no call in it but one done on a line before. */
    private placed(node: ts.Expression): boolean {
        const calls = (n: ts.Node): boolean => !this.done.has(n) && (ts.isCallExpression(n) && !isCalmRead(n) || ts.isNewExpression(n) || ts.isPropertyAccessExpression(n) && runsAsRead(n)
            || !!writes(n) || !!ts.forEachChild(n, calls));
        return !calls(node);
    }

    /**
     * What the `?.`s of the chain `node` ends ask of a family's values (`this.state?.exit(this)`): that each is one, the
     * first of them first. A line's (`alone`) whose last is of a function that asks itself (Picked) needs no other for it.
     */
    private askedOf(node: ts.Expression, alone = false): string[] {
        const tests: string[] = [];
        if (!ts.isOptionalChain(node)) return tests;
        for (let at: ts.Expression = node; ts.isPropertyAccessExpression(at) || ts.isCallExpression(at) || ts.isElementAccessExpression(at); at = skipOuter(at.expression)) {
            if (!at.questionDotToken) continue;
            if (ts.isCallExpression(at)) {
                // exit?.(...): an interface's method that some of its classes have
                const callee = skipOuter(at.expression), runs = ts.isPropertyAccessExpression(callee) ? this.classes.plainRuns(callee.name) : undefined;
                if (!runs?.missing || alone && at === node && runs.cases.length > 1) continue;
                const on = this.expression((callee as ts.PropertyAccessExpression).expression);
                if (on.type.k === "struct") tests.unshift(this.isKind(on, on.type.of, runs.cases.flatMap(c => c.kinds)).code);
                continue;
            }
            const struct = this.classes.structAt(at.expression);
            if (!struct?.family) {
                if (!this.steadily(at.expression)) continue;
                const of = this.asItIs(at.expression);
                if (of.optional) tests.unshift(this.isNone(of, false).code); // this.path?.length
                else if (this.unsaid(at.expression, of.type)) throw this.neverOther(at.expression, of.type, "?.");
                continue;
            }
            const picks = alone && ts.isCallExpression(node) && skipOuter(node.expression) === at && ts.isPropertyAccessExpression(at) && (this.classes.plainRuns(at.name)?.cases.length ?? 0) > 1;
            if (picks && (!this.steadily(at.expression) || !this.asItIs(at.expression).optional)) continue;
            if (!this.steadily(at.expression)) throw this.refuse("PTS0002", at.expression, `Keep this in a variable first, and ask that: const it = ${at.expression.getText()};`);
            tests.unshift(this.isThere(this.asItIs(at.expression), struct, true).code);
        }
        return tests;
    }

    /** What the chain `node` ends may not find: "WolfState", `this.target`. */
    private familyIn(node: ts.Expression): string {
        for (let at = node; ts.isPropertyAccessExpression(at) || ts.isCallExpression(at); at = skipOuter(at.expression)) {
            if (!at.questionDotToken || !ts.isPropertyAccessExpression(at)) continue;
            return this.classes.structAt(at.expression)?.family ? this.classes.structAt(at.expression)!.name
                : at.expression.getText();
        }
        return "method";
    }

    private leftOutAbove(above: SimMethod, method: SimMethod, p: SimParam): string {
        return `${above.owner.name}.${above.name} can be called without ${p.name}, so ${method.owner.name}.${method.name} must allow it. Write ${p.name}? here too.`;
    }

    /** `s.area`, a getter in some of the classes under `struct` and the field `field` in others: read as either where both have one type. */
    private eitherOf(node: ts.PropertyAccessExpression, struct: SimStruct, runs: Runs, field: SimStructField | undefined): Refused {
        const name = node.name.text, of = (made: ts.Node) => (made.parent as ts.ClassLikeDeclaration | ts.InterfaceDeclaration).name?.text;
        for (const { body } of runs.cases) {
            if (!ts.isGetAccessor(body) || !field || valueOf(field.type).k === "struct" || isKept(valueOf(field.type))) continue;
            const type = field.type.k === "int" ? "i32" : this.checker.typeToString(this.checker.getTypeAtLocation(node), node), gives = this.classes.plainMethodOf(body)?.returns;
            if (!body.type) return this.refuse("PTS0002", body.name, `${name} has no type in ${of(body)}. Write get ${name}(): ${type}.`);
            if (gives && !sameType(gives, field.type)) {
                return this.refuse("PTS0002", body.type, `${name} is ${spoken(gives)} in ${of(body)} and ${spoken(field.type)} in ${of(field.node) ?? struct.said}. Give both the same type.`);
            }
        }
        return this.refuse("PTS0002", node.name, `${name} is a getter in some classes of ${struct.said} and a field in others. Make it a getter in each, or a field in each.`);
    }

    /** Refuses a method of a family's whose own differs from what it stands in for, `declared`, in what it takes or gives. */
    private sameShape(declared: SimMethod, method: SimMethod): void {
        if (method === declared) return;
        const theirs = `${declared.owner.name}.${declared.name}`, ours = `${method.owner.name}.${method.name}`;
        method.params.forEach((p, i) => {
            const other = declared.params[i];
            if (other?.loose && !p.loose) {
                throw this.refuse("PTS0002", p.node, this.leftOutAbove(declared, method, p));
            }
            const [theirType, ourType] = [other && handedType(other), handedType(p)];
            if (theirType && !sameType(theirType, ourType) && !(ourType.k === "maybe" && sameType(theirType, ourType.of))) {
                throw this.refuse("PTS0002", p.node, `${ours} takes ${spoken(ourType)} as ${p.name}, and ${theirs} ${spoken(theirType)}. The match calls either, so give both the same type.`);
            }
        });
        if (declared.returns.k !== "void" && !sameType(declared.returns, method.returns) && !(declared.returns.k === "maybe" && sameType(declared.returns.of, method.returns))) {
            throw this.refuse("PTS0002", method.node.type ?? method.node.name, `${ours} gives ${spoken(method.returns)}, and ${theirs} ${spoken(declared.returns)}. ` +
                "The match calls either, so give both the same type.");
        }
    }

    /**
     * `this.brain.go(next)`: a method of a plain class's object, as a function handed the object, which it changes where
     * it is. A list's or a Map's own is taken out for the call and put back, as purr changes no whole element in place.
     * Where the classes under a base class have each their own, it is the function that picks one by the value's (Picked).
     */
    private plainCall(method: SimMethod, callee: ts.PropertyAccessExpression, node: ts.CallExpression | ts.PropertyAccessExpression): Value {
        const known = this.done.get(node);
        if (known) return known;
        const { name, owner } = method, type = method.returns, struct = this.classes.structs.get(owner.node)!;
        const runs = this.classes.plainRuns(callee.name)!;
        if (struct.broken) throw new Refused(); // Said where the class is declared
        const cases = runs.cases.map(c => ({ kinds: c.kinds, method: this.classes.plainMethodOf(c.body)! }));
        for (const m of new Set([method, ...cases.map(c => c.method)])) this.plainReady(m, node);
        if (!cases.length) throw this.refuse("PTS0002", node, `No class of ${struct.name} has ${name}, so there is nothing for the match to run.`);
        for (const c of cases) this.sameShape(method, c.method);
        const bodies = cases.map(c => c.method), changes = bodies.some(b => this.ctx.helpers.changesOwn(b.node));
        const args = ts.isCallExpression(node) ? this.handedTo(method, handsOf(this.tree, method), node, bodies.map(b => b.node)) : [];
        const one = bodies.length === 1 && !runs.fields.length && bodies[0]!.params.length === method.params.length && bodies[0]!.returns.k === type.k ? bodies[0]! : null;
        const variantOf = (m: SimMethod) => this.tree.variant(m, m.owner, "function"), gives = isSaidWhole(method.node.type) ? { rounded: true } : {};
        let purr = "";
        const use = () => {
            if (one) this.ctx.use(variantOf(one));
            purr = one ? variantOf(one).purr : this.ctx.usePicked({ struct, method, changes, cases: cases.map(c => ({ kinds: c.kinds, variant: variantOf(c.method) })), fields: runs.fields });
        };
        const run = (on: string) => `${purr}(${[on, ...args].join(", ")})`;
        const alone = this.statementCall === node;
        if (callee.expression.kind === ts.SyntaxKind.SuperKeyword) {
            use();
            return { code: `${alone && type.k !== "void" ? "_ = " : ""}${run("purrMe")}`, type };
        }
        if (!changes) {
            const value = this.receiver(callee.expression);
            if (value.optional) throw this.mayBeMissing(value, callee.expression);
            if (value.missing) throw this.mayBeUndefined(callee.expression);
            this.unchangedByLater(callee.expression, node);
            use();
            return { code: run(value.code), type, ...gives };
        }
        if (bodies.some(b => ts.isGetAccessor(b.node))) {
            throw this.refuse("PTS0002", node, `${owner.name}.${name} is a getter that changes the ${owner.name}. Make it a method.`);
        }
        use();
        const object = skipOuter(callee.expression), given = ts.isCallExpression(node) ? node.arguments : [];
        this.staysDuring(object, given);
        // The Map's own value, or the list's own element, that the object is or is in
        let whole: ts.Expression = object;
        const inMap = (e: ts.Expression) => ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression)
            && e.expression.name.text === "get" && this.isMap(e.expression.expression);
        while (ts.isPropertyAccessExpression(whole) && !this.classes.isReference(whole.expression)) whole = skipOuter(whole.expression);
        const mapped = inMap(whole) ? whole as ts.CallExpression : null;
        const found = !mapped && ts.isCallExpression(whole) && this.classes.heldAt(whole) === whole ? whole : null; // this.brains.find(...)!.go()
        const element = mapped || found || ts.isElementAccessExpression(whole) || ts.isIdentifier(whole) && !!this.find(whole.text)?.element;
        if (!mapped) this.ownObject(callee, object, this.classes.structAt(object)!);
        if (!element) {
            const place = this.target(object);
            if (place.kind === "plain") return { code: `${alone && type.k !== "void" ? "_ = " : ""}${run(place.code)}`, type, ...gives };
        }
        const list = skipOuter(mapped || found ? ((mapped ?? found)!.expression as ts.PropertyAccessExpression).expression
            : ts.isElementAccessExpression(whole) ? whole.expression : ts.isIdentifier(whole) && this.find(whole.text)?.element || whole);
        const kept = element && this.checker.getSymbolAtLocation(ts.isPropertyAccessExpression(list) ? list.name : list);
        const within = kept && bodies.map(b => this.ctx.helpers.changesKept(b.node, kept)).find(n => n);
        if (within) {
            const file = within.getSourceFile();
            const one = articled(struct.name);
            throw this.refuse("PTS0002", node, `${name} runs on ${one} of ${list.getText()}, and what it runs changes ${list.getText()} too ` +
                `(${file.fileName.replace(/^.*[\\/]/, "")}:${file.getLineAndCharacterOfPosition(within.getStart(file)).line + 1}), which the match would lose. Have ${name} ` +
                `return what to change, and change it here after the call. ${one[0]!.toUpperCase()}${one.slice(1)} in a field of its own can do both.`);
        }
        const line = this.line!;
        if (!alone && !this.first(node)) {
            throw this.refuse("PTS0002", node, `${name} changes ${object.getText()}, so call it on its own line first, and use what it gave: ` +
                `const result = ${node.getText()};`);
        }
        const n = ++this.temps;
        const before = (code: string, more = 0) => this.out.line(line.indent + more, code, line.node);
        // Worked out once: the method may change what it's found by (this.brains[this.current]!.tick(this))
        const keep = (code: string, of: PType) => {
            if (/^(purrKey)?\d+$/.test(code)) return code;
            const kept = `purrKey${++this.temps}`;
            before(`${purrType(of)} ${kept} = ${code};`);
            return kept;
        };
        const gave = alone || type.k === "void" ? "" : `purrGave${n}`;
        const lines: string[] = [];
        let edit: Extract<Target, { kind: "edit" }> | null = null;
        const at = (target: Target) => {
            if (target.kind === "plain") return target.code;
            edit = target;
            return `purrEdit${n}.${target.field}`;
        };
        const ran = (on: string) => `${gave ? `${gave} = ` : type.k !== "void" ? "_ = " : ""}${run(on)};`;
        if (element) {
            let place: string, has = "", of: PType;
            if (mapped) {
                const map = (mapped.expression as ts.PropertyAccessExpression).expression;
                const target = this.target(map);
                const local = ts.isIdentifier(skipOuter(map)) ? this.find((skipOuter(map) as ts.Identifier).text) : undefined;
                if (local?.given && !this.givesBack(map)) throw this.refuse("PTS0002", map, `Map parameters are copies, so ${name} would change nothing where it came from. Call it where the Map is kept.`);
                if (target.type.k !== "map") throw new Refused();
                const [key] = this.args(mapped, 1);
                const kept = keep(this.typed(key!, target.type.key), target.type.key);
                of = target.type.value;
                place = `${at(target)}[${kept}]`;
                has = `if (${at(target)}.Has(${kept}))`;
            } else {
                const target = this.target(whole, keep);
                of = target.type;
                place = at(target);
                const there = target.guard ?? (found ? this.foundPlace(found).there : undefined);
                if (there) has = `if (${there})`;
            }
            let inside = "";
            for (let e: ts.Expression = object; e !== whole; e = skipOuter((e as ts.PropertyAccessExpression).expression)) {
                inside = `.${(e as ts.PropertyAccessExpression).name.text}${inside}`;
            }
            const item = `purrItem${n}`;
            // What changes it while the call's values are worked out does so before it is taken out
            const last = this.placesOf(object).length ? given.reduce((at, a, i) => this.placesOf(object).some(p => this.ctx.helpers.changesIn(a, p.kept, 2).length) ? i : at, -1) : -1;
            const first = args.slice(0, last + 1).map((code, i) => `${purrType(method.params[i]!.type)} purrGiven${n}_${i} = ${code};`);
            first.forEach((_, i) => args[i] = `purrGiven${n}_${i}`);
            const taken = [...first, `mut ${purrType(of)} ${item} = ${place};`, ran(item + inside), `${place} = ${item};`];
            lines.push(...has ? [has, "{", ...taken.map(l => `    ${l}`), "}"] : taken);
        } else {
            const place = this.target(object), last = place.kind === "edit" ? args.reduce((at, a, i) => a.includes("purrWorld.Get<") ? i : at, -1) : -1;
            // `cell.grow(cell.size())` of another entity's cell: the lines of its Edit can't read it through the World too, so what they're given is worked out before
            if (place.kind === "edit" && last >= 0) {
                if (!/^\w+$/.test(place.entity)) {
                    before(`var purrOn${n} = ${place.entity};`);
                    place.entity = `purrOn${n}`;
                }
                for (let i = 0; i <= last; i++) {
                    if (/^-?[\d.]+$/.test(args[i]!)) continue;
                    before(`${purrType(method.params[i]!.type)} purrGiven${n}_${i} = ${args[i]!};`);
                    args[i] = `purrGiven${n}_${i}`;
                }
            }
            lines.push(ran(at(place)));
        }
        if (gave) before(`mut ${purrType(type)} ${gave} = ${zeroOf(type)};`);
        const edited = edit as Extract<Target, { kind: "edit" }> | null;
        if (edited) {
            before(this.edit(edited.component, edited.entity, `purrEdit${n}`));
            before("{");
            for (const l of lines) before(l, 1);
            before("}");
        } else for (const l of lines) before(l);
        const value: Value = { code: gave, type, ...gives };
        this.done.set(node, value);
        return value;
    }

    /** Whether `node` is worked out first in its statement and always: what it does can be done on lines before that. */
    private first(node: ts.Expression): boolean {
        for (let at: ts.Node = node; ; at = at.parent) {
            const up = at.parent;
            if (this.block || !up) return false;
            if (this.ownLines.has(at)) return true;
            if (ts.isConditionalExpression(up) && up.condition === at) continue;
            if (ts.isSpreadAssignment(up) || ts.isPropertyAssignment(up) || ts.isObjectLiteralExpression(up) && up.properties[0] === at) continue;
            if (ts.isParenthesizedExpression(up) || ts.isNonNullExpression(up) || ts.isAsExpression(up) || ts.isSpreadElement(up) || ts.isPrefixUnaryExpression(up) || ts.isPostfixUnaryExpression(up)
                || (ts.isPropertyAccessExpression(up) || ts.isElementAccessExpression(up) || ts.isCallExpression(up)) && up.expression === at) continue;
            if (ts.isCallExpression(up) && up.arguments[0] === at && !ts.isOptionalChain(up) && ts.isPropertyAccessExpression(up.expression)) {
                // this.show({ ...this.slot, n: this.next() }), this.bag.push({ ...this.slot, n: this.next() }) where next() puts no other list there
                const on = up.expression.expression, { naming } = this.ctx.helpers;
                if (this.stays(on) || !callsIn(on) && this.isList(on) && !naming.movesIn(at, on) && !naming.shifts(at, on)) continue;
            }
            if (ts.isCallExpression(up) && !ts.isOptionalChain(up) && up.arguments.indexOf(at as ts.Expression) > 0 && ts.isPropertyAccessExpression(up.expression)
                && this.stays(up.expression.expression) && up.arguments.slice(0, up.arguments.indexOf(at as ts.Expression)).every(e => this.keepsValue(e))) continue;
            // `${name} has ${this.nearest()?.hp}`
            if (ts.isTemplateSpan(up) ? up.parent.templateSpans.slice(0, up.parent.templateSpans.indexOf(up)).every(s => this.keepsValue(s.expression)) : ts.isTemplateExpression(up)) continue;
            if (ts.isBinaryExpression(up)) {
                const op = up.operatorToken.kind, isEither = op === ts.SyntaxKind.AmpersandAmpersandToken || op === ts.SyntaxKind.BarBarToken || op === ts.SyntaxKind.QuestionQuestionToken;
                // (What is after ||=, &&= and ??= may not be worked out)
                if (isAssignment(op) ? up.right === at && !isShort(up) && !callsIn(up.left) : up.left === at || !isEither && this.keepsValue(up.left)) continue;
                return false;
            }
            if (ts.isConditionalExpression(up) && up.condition === at) continue;
            if (ts.isVariableDeclaration(up)) return ts.isVariableDeclarationList(up.parent) && ts.isVariableStatement(up.parent.parent); // (Each on a line of its own, the one before it first)
            return (ts.isExpressionStatement(up) || ts.isReturnStatement(up) || ts.isIfStatement(up) || ts.isForOfStatement(up)) && up.expression === at;
        }
    }

    /**
     * `camera.pointerRay()`, `camera.screenToWorld(point, depth)` and `ray.pointAtHeight(y)`: worked out in Sample from
     * the camera the page wrote this frame (PurrPageCamera) and the player's pointer.
     */
    private cameraMethod(value: Value, name: string, node: ts.CallExpression): Value {
        if (name === "getWorldDirection" && value.type.k === "camera") {
            // Three.js's camera looks down its -z: the sent turn's +z, by the convention every engine sends
            this.args(node, 0);
            this.usesCameraNow = true;
            return { code: "(PurrCameraTurn(purrCameraNow.camera) * float3(0.0, 0.0, 1.0))", type: VEC3 };
        }
        if (value.type.k === "camera") this.usesCamera = true;
        this.support.add("purrRay");
        if (value.type.k === "ray") {
            if (name === "pointAtHeight") {
                const [height] = this.args(node, 1);
                // null where the ray never reaches that height: a float3? in Purr, checked as TypeScript checks it
                return { code: `purrRayAtHeight(${value.code}, ${this.typed(height!, FLOAT)})`, type: VEC3, optional: "ray" };
            }
            throw this.refuse("PTS0002", node.expression, `A Ray has origin, direction and pointAtHeight(y), not ${name}`);
        }
        if (name === "pointerRay") {
            this.args(node, 0);
            const devices = this.method.params.find(p => p.type.k === "devices")!;
            return { code: `purrPointerRay(purrPage, ${this.purrName(devices.name)}.pointer.position)`, type: { k: "ray" } };
        }
        if (name === "screenToWorld") {
            const [point, depth] = this.args(node, 2);
            return { code: `purrScreenToWorld(purrPage, ${this.typed(point!, VEC2)}, ${this.typed(depth!, FLOAT)})`, type: VEC3 };
        }
        throw this.refuse("PTS0002", node.expression, `The camera has getWorldDirection(), pointerRay() and screenToWorld(point, depth), not ${name}`);
    }

    /**
     * `PlayerCamera.of(player)`: the camera every input carries, read from the player's input in
     * the world, so only where the match has it: a system's or a handler's own body, as purrc asks.
     */
    private playerCameraOf(callee: ts.PropertyAccessExpression, node: ts.CallExpression): Value {
        if (callee.name.text !== "of") throw this.refuse("PTS0002", callee.name, `PlayerCamera has one method, of: PlayerCamera.of(player)`);
        if (this.isInput) {
            throw this.refuse("PTS0002", node, "An input's sample can only read devices. Its player's camera is devices.camera, which every input carries already.");
        }
        if (this.inHelper && this.method.kind === "command") {
            throw this.refuse("PTS0002", node, `PlayerCamera.of can't be used in ${this.method.name}, which runs apart for each class that overrides ` +
                "what it calls. Read it in an @on(...) handler: send an event with the player from here.");
        }
        // (A @shouldPredict method may also be called, and is the same code then)
        if (!filterOf(this.method) && (this.inHelper || this.method.isAsync || !["simulate", "on", "command"].includes(this.method.kind))) {
            throw this.refuse("PTS0002", node, "PlayerCamera.of reads the players' inputs in the match: call it in a @simulate, @on, @command or @shouldPredict " +
                `method's own body (not a method it calls${this.method.isAsync ? ", nor an async one" : ""}), and pass the camera on.`);
        }
        const [player] = this.args(node, 1);
        return { code: `PurrPlayerCamera.Of(${this.typed(player!, PLAYER)})`, type: PLAYER_CAMERA };
    }

    /** `console.log("hp", this.hp)` in a @shouldPredict method, a line of the match's log: each value as a template shows it, with a space between. */
    private logged(node: ts.CallExpression): Value {
        const before = logOf(node, this.checker);
        if (before === null) throw this.refuse("PTS0002", node, `A @shouldPredict method can't call ${node.expression.getText()}. Use console.log.`);
        const given = this.args(node, [0, Infinity]), parts: string[] = [];
        if (given.length > 1 && /%[sdifjoOc%]/.test(textOf(given[0]!) ?? "")) {
            throw this.refuse("PTS0002", given[0]!, "Simulated code can't fill in a % in a text. Use a template, like `hp ${this.hp}`.");
        }
        let text = before;
        for (const [i, value] of given.entries()) {
            const literal = textOf(value);
            if (i) text += " ";
            if (literal !== null) text += literal;
            else {
                parts.push(this.textLiteral(text, node).code, `(${this.textShown(value).code})`);
                text = "";
            }
        }
        if (text || !parts.length) parts.push(this.textLiteral(text, node).code);
        return { code: `Debug.Log(${parts.join(" + ")})`, type: VOID };
    }

    /** Whose a name that simulated code can't use is, as a refusal says it. */
    private declaredWhere(symbol: ts.Symbol | undefined): "part of JavaScript or the browser" | "part of Three.js" | "page code" {
        const declared = symbol?.declarations?.[0]?.getSourceFile().fileName ?? "";
        return /[\\/]node_modules[\\/]typescript|[\\/]lib\.[\w.]*d\.ts$/.test(declared) ? "part of JavaScript or the browser"
            : /[\\/]three[\\/]/.test(declared) ? "part of Three.js" : "page code";
    }

    /** `target.giveOwnership(player)` -> `target.Add(Owner { player = p })`; `target.removeOwnership()` -> `target.Remove(Owner)`. */
    private ownershipCall(target: string, node: ts.CallExpression, give: boolean): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        if (give) {
            const [player] = this.args(node, 1);
            return { code: `${target}.Add(Owner { player = ${this.typed(player!, PLAYER)} })`, type: VOID };
        }
        this.args(node, 0);
        return { code: `${target}.Remove(Owner)`, type: VOID };
    }

    /** The event class `node` names, or undefined. */
    private eventAt(node: ts.Expression): SimClass | undefined {
        if (!(ts.isIdentifier(node) ? !this.find(node.text) : ts.isPropertyAccessExpression(node))) return undefined;
        const cls = this.classes.classOf(this.checker.getSymbolAtLocation(node));
        return cls?.kind === "event" ? cls : undefined;
    }

    /** `Match.send(Hit, { ... })` to the whole match (target null), `target.send(Hit, { ... })` to an entity. */
    private sendEvent(node: ts.CallExpression, target: string | null): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        const args = this.args(node, [1, 2]);
        const named = this.eventAt(args[0]!);
        if (!named) {
            throw this.refuse("PTS0002", args[0] ?? node, target === null
                ? "Match.send needs the event class first: Match.send(Round, { number: 2 })"
                : "send needs the event class first: target.send(Hit, { damage: 2 })");
        }
        const hears = target !== null ? undefined : this.classes.all.flatMap(c => c.methods).find(m => m.eventOf === named && (!m.isStatic || m.params.some(p => p.component !== undefined)));
        if (hears) {
            const { name: cls } = hears.owner, one = cls.charAt(0).toLowerCase() + cls.slice(1);
            throw this.refuse("PTS0002", node, `${cls}.${hears.name} hears a ${named.name} sent to its own ${cls}, and this one is sent to the whole match. ` +
                `Send it to one, ${one}.send(${named.name}, { ... }), or ${hears.isStatic ? `take only the event in ${hears.name}` : `make ${hears.name} static`}.`);
        }
        const given = args[1];
        const fields: string[] = [];
        if (given) {
            if (!ts.isObjectLiteralExpression(given)) {
                throw this.refuse("PTS0002", given, `Pass the event's fields as an object literal: { ${named.fields[0]?.name ?? "damage"}: 2 }`);
            }
            for (const p of given.properties) {
                if ((!ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) || !ts.isIdentifier(p.name)) {
                    throw this.refuse("PTS0002", p, "Name each event field, like damage: 2");
                }
                const field = named.fields.find(f => f.name === (p.name as ts.Identifier).text);
                if (!field) throw this.refuse("PTS0002", p.name, `${named.name} has no field ${p.name.text}`);
                fields.push(`${field.purr} = ${this.typed(ts.isPropertyAssignment(p) ? p.initializer : p.name, field.type)}`);
            }
        }
        const value = fields.length ? `${named.name} { ${fields.join(", ")} }` : `${named.name} { }`;
        return { code: target === null ? `Send(${value})` : `${target}.Send(${value})`, type: VOID };
    }

    private args(node: ts.CallExpression | ts.NewExpression, count: number | [number, number]): readonly ts.Expression[] {
        const given = node.arguments ?? ts.factory.createNodeArray<ts.Expression>();
        const [least, most] = typeof count === "number" ? [count, count] : count;
        if (given.length < least || given.length > most) {
            throw this.refuse("PTS0002", node, `${node.expression.getText()} takes ${least === most ? least : `${least} to ${most}`} ` +
                `value${most === 1 ? "" : "s"}`);
        }
        for (const a of given) {
            if (ts.isSpreadElement(a)) throw this.refuse("PTS0002", a, "Spreads aren't supported in simulated code");
        }
        return given;
    }

    private math(name: string, node: ts.CallExpression, want?: PType): Value {
        if (name === "round") {
            // JavaScript's round goes up at a half, where Purr's goes to even
            const [a] = this.args(node, 1);
            const x = this.numeric(a!, want);
            if (x.type.k === "int" && x.whole === undefined) return { ...x, number: true };
            this.support.add("purrRound");
            return { code: `purrRound(${this.operand(x, FLOAT, a!)})`, type: FLOAT, rounded: true };
        }
        if (name === "random") {
            // The match's own: the same on every machine, from the match's seed, the tick, the entity and the method
            if (this.worker) {
                throw this.workerCant(node, "use Math.random(), the match's random",
                    "Pass a seed as a parameter, and make its numbers from that.");
            }
            this.args(node, 0);
            return { code: "Random.NextFloat()", type: FLOAT };
        }
        if (name === "hypot" && node.arguments.length) {
            const { arguments: sides } = node, letters = sides.map((_, i) => `s${i}`), spread = sides.find(ts.isSpreadElement);
            if (spread) throw this.refuse("PTS0002", node, `Math.hypot can't take ${spread.getText()}. Name each side: Math.hypot(x, y).`);
            this.customSupport.set(`purrHypot${sides.length}`, [`float purrHypot${sides.length}(${letters.map(s => `float ${s}`).join(", ")}) { return Math.Sqrt(${letters.map(s => `${s} * ${s}`).join(" + ")}); }`]);
            return { code: `purrHypot${sides.length}(${sides.map(a => this.operand(this.numeric(a, want), FLOAT, a)).join(", ")})`, type: FLOAT };
        }
        const fn = MATH[name];
        if (!fn) throw this.refuse("PTS0002", node, `Math.${name} isn't supported in simulated code`);
        if (fn.args === 2 && fn.any && node.arguments.length !== 2 || node.arguments.some(ts.isSpreadElement) && fn.any) return this.most(name, fn.purr, node, want);
        const args = this.args(node, fn.args).map(a => this.numeric(a, want));
        const [first] = args;
        if (fn.whole && first!.type.k === "int" && first!.whole === undefined) return { ...first!, number: true }; // Whole as it is
        if (fn.whole && first!.ratio) {
            // Math.trunc(hp / 3) of whole numbers: their own division, which loses nothing where an f32 holds 24 bits of 32
            const { over, under } = first!.ratio, { divide } = fn;
            if (!divide) return { code: `${over} / ${under}`, type: INT, strength: STRENGTH["/"], number: true };
            this.support.add(divide);
            return { code: `${divide}(${over}, ${under})`, type: INT, number: true };
        }
        const allInt = args.every(a => a.type.k === "int");
        const intable = ["abs", "min", "max", "sign"].includes(name);
        const type = allInt && intable ? INT : FLOAT;
        const code = `${fn.purr}(${args.map((a, i) => this.operand(a, type, node.arguments[i]!)).join(", ")})`;
        // Of whole numbers, min, max, abs and sign are whole: an i32 takes them as int(...)
        const whole = intable && args.every(isWhole);
        if (fn.whole || whole || name === "sign") return { code, type, rounded: type.k === "float" };
        return { code, type };
    }

    /** `THREE.MathUtils.clamp(x, 0, 1)`, by Three.js's own formula. */
    private threeMath(of: ThreeMath, node: ts.CallExpression, want?: PType): Value {
        const args = this.args(node, [of.least ?? of.takes.length, of.takes.length]).map(a => this.numeric(a, of.keeps && want?.k === "int" ? INT : undefined));
        const whole = !!of.keeps && args.every(a => a.type.k === "int"), type = whole ? INT : FLOAT, name = threePurr(of.name, whole);
        const given = args.map((a, i) => this.operand(a, type, node.arguments[i]!));
        if (given.length < of.takes.length) given.push("1.0"); // pingpong's length
        this.support.add(name);
        return { code: `${name}(${given.join(", ")})`, type, ...(of.keeps && !whole && args.every(isWhole) ? { rounded: true } : {}) };
    }

    /** `Math.max(a, b, c)` and `Math.max(0, ...this.scores)`. */
    private most(name: string, purr: string, node: ts.CallExpression, want?: PType): Value {
        const args = node.arguments, alone = args.length ? args.find(a => !ts.isSpreadElement(a)) : node, known = alone ? undefined : this.classes.outside.value(node);
        if (typeof known === "number") {
            this.classes.outside.use(node);
            return this.number(`${known}`, node, want); // Math.max(...STEPS)
        }
        if (!alone || alone === node) { // (Of nothing at all it's -Infinity, which the match hasn't)
            throw this.refuse("PTS0002", node, alone ? `Math.${name} needs a value. Write Math.${name}(a, b).` : `${(args[0] as ts.SpreadElement).expression.getText()} may be empty. Write Math.${name}(0, ${args.map(a => a.getText()).join(", ")}).`);
        }
        const values = args.map(a => ts.isSpreadElement(a) ? this.spreadList(a) : this.numeric(a, want));
        const type = values.every(v => v.type.k === "int" || v.type.k === "list" && v.type.of.k === "int" || isWhole(v)) && values.some(v => v.type.k !== "float") ? INT : FLOAT;
        const codes = values.map((v, i) => {
            const a = args[i]!;
            if (v.type.k !== "list") return this.operand(v, type, a);
            if (!isNumber(v.type.of)) throw this.refuse("PTS0002", a, `Expected numbers, got ${spoken(v.type)}`);
            return this.coerce(v, { k: "list", of: type }, a);
        });
        // In the order they're written: a call among them may change a list after it
        const parts = codes.map((code, i) => values[i]!.type.k !== "list" ? `[${code}]` : !i && args[1] && callsIn(args[1]) ? code + saidCopy : code), rounded = type.k === "float" && values.every(isWhole);
        if (!args.some(ts.isSpreadElement)) return { code: codes.reduce((a, b) => `${purr}(${a}, ${b})`), type, ...(rounded ? { rounded } : {}) };
        this.support.add("purrJoined");
        const of = name === "max" ? "purrMostOf" : "purrLeastOf";
        this.support.add(of);
        return { code: `${of}<${purrType(type)}>(${parts.reduce((all, more) => `purrJoined<${purrType(type)}>(${all}, ${more})`)})`, type };
    }

    /** The list that `...items` spreads. */
    private spreadList(e: ts.SpreadElement, want?: PType): Value & { type: { k: "list" } } {
        const value = this.listedFrom(e.expression) ?? this.eachOf(this.expression(e.expression, want));
        if (value.optional) throw this.mayBeMissing(value, e.expression);
        if (value.type.k === "list") return value as Value & { type: { k: "list" } };
        throw this.refuse("PTS0002", e, `[...] can only copy a list, and this is ${spoken(value.type)}. Loop over it, and push what it has.`);
    }

    private numeric(node: ts.Expression, want?: PType): Value {
        const value = counted(this.expression(node, want));
        if (!isNumber(value.type)) throw this.refuse("PTS0002", node, `Expected a number, got ${spoken(value.type)}`);
        return value;
    }

    private quatStatic(name: string, node: ts.CallExpression): Value {
        switch (name) {
        case "axisAngle": {
            const [axis, angle] = this.args(node, 2);
            // Purr's takes an axis of length 1 as it is, where the page's gives any that length
            const about = this.typed(axis!, VEC3);
            return { code: `quaternion.AxisAngle(${UNIT_AXES.has(about) ? about : `Math.Normalize(${about})`}, ${this.typed(angle!, FLOAT)})`, type: QUAT };
        }
        case "euler": {
            const [x, y, z] = this.args(node, 3);
            return { code: `quaternion.Euler(${this.typed(x!, FLOAT)}, ${this.typed(y!, FLOAT)}, ${this.typed(z!, FLOAT)})`,
                     type: QUAT };
        }
        case "lookRotation": {
            const [forward, up] = this.args(node, [1, 2]);
            return { code: `quaternion.LookRotation(${this.typed(forward!, VEC3)}, ${up ? this.typed(up, VEC3) : "float3(0, 1, 0)"})`,
                     type: QUAT };
        }
        }
        throw this.refuse("PTS0002", node, `Quat.${name} isn't supported in simulated code`);
    }

    private typed(node: ts.Expression, type: PType): string {
        return this.coerce(this.expression(node, type), type, node);
    }

    private vectorMethod(value: Value, name: string, node: ts.CallExpression): Value {
        const type = value.type;
        const v = value.code;
        const one = (t: PType) => this.typed(this.args(node, 1)[0]!, t);
        const oneOp = (t: PType, op: Operator) => {
            const arg = this.args(node, 1)[0]!;
            return this.coerce(this.expression(arg, t), t, arg, STRENGTH[op] + 1);
        };
        if (type.k === "quat") {
            switch (name) {
            case "mul": return { code: `(${v} * ${oneOp(QUAT, "*")})`, type: QUAT };
            case "rotate": return { code: `(${v} * ${oneOp(VEC3, "*")})`, type: VEC3 };
            case "inverse": this.args(node, 0); return { code: `Math.Inverse(${v})`, type: QUAT };
            case "hash": this.args(node, 0); return { code: `Math.Hash(${v}.value + float4(0, 0, 0, 0))`, type: INT }; // (-0 + 0 is 0)
            case "forward": this.args(node, 0); return { code: `Math.Forward(${v})`, type: VEC3 };
            case "equals": return { code: `(${v}.value == ${oneOp(QUAT, ".")}.value)`, type: BOOL };
            }
            throw this.refuse("PTS0002", node.expression, `A Quat's ${name} isn't supported in simulated code`);
        }
        switch (name) {
        case "add": return { code: `(${v} + ${oneOp(type, "+")})`, type };
        case "sub": return { code: `(${v} - ${oneOp(type, "-")})`, type };
        case "mul": return { code: `(${v} * ${oneOp(type, "*")})`, type };
        case "scale": return { code: `(${v} * ${oneOp(FLOAT, "*")})`, type };
        case "div": return { code: `(${v} / ${oneOp(FLOAT, "/")})`, type };
        case "neg": this.args(node, 0); return { code: `(-${v})`, type };
        case "dot": return { code: `Math.Dot(${v}, ${one(type)})`, type: FLOAT };
        case "length": this.args(node, 0); return { code: `Math.Length(${v})`, type: FLOAT };
        case "lengthSq": this.args(node, 0); return { code: `Math.LengthSq(${v})`, type: FLOAT };
        case "hash": this.args(node, 0); return { code: `Math.Hash(${v} + ${type.k === "vec2" ? "float2(0, 0)" : "float3(0, 0, 0)"})`, type: INT };
        case "distance": return { code: `Math.Distance(${v}, ${one(type)})`, type: FLOAT };
        case "normalized": this.args(node, 0); return { code: `Math.Normalize(${v})`, type };
        case "equals": return { code: `(${v} == ${oneOp(type, "==")})`, type: BOOL };
        case "lerp": {
            const [to, t] = this.args(node, 2);
            return { code: `Math.Lerp(${v}, ${this.typed(to!, type)}, ${this.typed(t!, FLOAT)})`, type };
        }
        }
        if (type.k === "vec3") {
            if (name === "cross") return { code: `Math.Cross(${v}, ${one(VEC3)})`, type: VEC3 };
            if (name === "moveTowards") {
                const [to, step] = this.args(node, 2);
                return { code: `Math.MoveTowards(${v}, ${this.typed(to!, VEC3)}, ${this.typed(step!, FLOAT)})`, type: VEC3 };
            }
        }
        throw this.refuse("PTS0002", node.expression, `${spoken(type)} has no ${name} in simulated code`);
    }

    /** `new Machine(3)`: its fields as they start, handed to its constructor where it has one. */
    private constructPlain(plain: SimPlain, node: ts.NewExpression): Value {
        const { struct } = plain;
        if (struct.broken) throw new Refused(); // Said where the class is declared
        if (struct.family && !struct.family.kinds.includes(plain)) {
            throw this.refuse("PTS0002", node, `${plain.cls.name} is abstract. Make one of a class that extends it.`);
        }
        const type: PType = { k: "struct", of: struct };
        const by = maker(plain);
        if (!by) {
            this.args(node, 0);
            return { code: this.ctx.started(plain), type };
        }
        const args = this.makerArgs(by, node).join(", ");
        if (struct.family) return { code: `${this.ctx.make(plain)}(${args})`, type };
        const variant = this.tree.variant(by.maker!, by.cls, "function");
        this.ctx.use(variant);
        return { code: `${variant.purr}(${args})`, type };
    }

    /** What `new Machine(3)` or `super(3)` hands the constructor of `by`, its defaults too. */
    private makerArgs(by: SimPlain, node: ts.NewExpression | ts.CallExpression): string[] {
        const { params, node: made } = by.maker!;
        const given = this.args(node, [leastGiven(params), params.length]);
        return params.map((p, i) => {
            const type = handedType(p), start = p.given ? undefined : p.start; // (One that isn't a constant is worked out in the constructor)
            const from = start && nothing(given[i] ?? start) === "undefined" ? start : given[i] ?? start;
            if (!from) return zeroOf(type);
            if (type.k === "struct" && type.of.plain) return this.handed(from, type, [made], i);
            const value = this.expression(from, type);
            if (by.kept.has(p.name)) this.notShared(from, value);
            if (given[i]) this.notHalvedGiven(from, type, [made], i);
            if (start && value.optional && !value.there) return `${held(value, STRENGTH["??"] + 1)} ?? ${this.coerce(this.expression(start, type), type, start, STRENGTH["??"])}`;
            return this.coerce(value, type, from);
        });
    }

    /** `super(speed);` in a constructor of a family's class: the one above it, then this class's own starts and the fields its parameters are. */
    private superConstruct(node: ts.CallExpression, indent: number): void {
        const plain = this.method.inits, { begins } = this.method;
        if (!plain && !begins) throw this.refuse("PTS0002", node, "super(...) only works in the constructor of a class the match keeps");
        if (!ts.isExpressionStatement(node.parent) || node.parent.parent !== this.method.node.body) {
            throw this.refuse("PTS0002", node, "Put super(...) on a line of its own in the constructor, outside any if or loop");
        }
        if (!plain) {
            this.begin(node, indent);
            return;
        }
        const by = maker(plain.above);
        if (by) {
            const args = this.makerArgs(by, node), variant = this.tree.variant(by.maker!, by.cls, "function");
            this.ctx.use(variant);
            this.out.line(indent, `${variant.purr}(${["purrMe", ...args].join(", ")});`, node);
            // What its constructor ran before is set again where a class under it says so, as JavaScript starts its fields after
            const under: SimPlain[] = [];
            for (let at = plain; at !== by; at = at.above!) under.unshift(at);
            for (const at of under) for (const start of this.ctx.starts(at)) this.out.line(indent, start.code, start.at);
        } else {
            this.args(node, 0);
            this.because(node, "the class above has no constructor");
        }
        this.keepGiven(indent);
    }

    /**
     * What a simulated class's constructor runs at `super(...)`, or alone where none is written: the constructor above it, the
     * class's own starts and the fields its parameters are, in the order JavaScript does it.
     */
    private begin(node: ts.CallExpression | null, indent: number): void {
        const { starts, kept, keptFirst } = this.method.begins!, above = makerOf(this.owner.base);
        const before = this.out.lines.length;
        let refused: Refused | null = null;
        const each = (run: () => void): void => {
            try {
                run();
            } catch (e) {
                if (!(e instanceof Refused)) throw e;
                refused ??= e;
            }
        };
        const keep = () => {
            for (const { param, field, owner } of kept) {
                this.need(owner, 2);
                this.out.line(indent, `${this.componentName(owner)}.${field.purr} = ${this.find(param.name)!.purr};`, param.node);
            }
        };
        if (above) each(() => {
            const args = node ? this.makerGiven(above, node) : this.method.params.map(p => this.find(p.name)!.purr);
            const variant = this.tree.variant(above, this.runsFor, "function");
            this.ctx.use(variant);
            this.out.line(indent, `${variant.purr}(${args.join(", ")});`, node ?? this.owner.node.name ?? this.owner.node);
        });
        else if (node) each(() => this.args(node, 0));
        if (keptFirst) keep();
        for (const start of starts) each(() => this.startField(start, indent));
        if (!keptFirst) keep();
        if (refused) throw refused;
        if (node && this.out.lines.length === before) this.because(node, "the class above has no constructor");
    }

    /** What `new Enemy(3)` or `super(3)` hands the constructor `maker`. */
    private makerGiven(maker: SimMethod, node: ts.NewExpression | ts.CallExpression): string[] {
        const written = writtenOf(maker);
        if (writerOf(maker)?.begins!.refused) throw new Refused("a parameter of its constructor is refused, which is said there");
        return this.handedTo(maker, handsOf(this.tree, maker), node, written ? [written] : []);
    }

    /** `shots = this.barrels * 2;`: the line of the constructor that gives the field its start, which sees none of its parameters. */
    private startField({ field, owner, value }: Begins["starts"][number], indent: number): void {
        const { node, type, purr } = field, start = field.worked ? node.initializer : undefined;
        this.need(owner, 2);
        const place = `${this.componentName(owner)}.${purr}`;
        if (!start) {
            this.out.line(indent, `${place} = ${value ?? zeroOf(type)};`, node);
            return;
        }
        const { line, root } = this, scopes = this.scopes.splice(0);
        this.scopes.push(new Map());
        this.line = { node, indent };
        this.root = start;
        this.workedOut.push(start);
        try {
            const given = this.expression(start, type);
            this.notShared(start, given);
            this.notHalved(given.type, () => this.ctx.sharing.halvedBy(node, start));
            this.out.line(indent, `${place} = ${this.coerce(given, type, start)};`, node);
        } finally {
            this.line = line;
            this.root = root;
            this.scopes.splice(0, this.scopes.length, ...scopes);
        }
    }

    /** `constructor(private speed: f32)`: the fields its parameters are. */
    private keepGiven(indent: number): void {
        const { kept } = this.method.inits ?? this.method.makes!.plain!;
        for (const p of this.method.params) {
            if (kept.has(p.name)) this.out.line(indent, `purrMe.${purrWord(p.name)} = ${this.find(p.name)!.purr};`, p.node);
        }
    }

    /** `new Set(items)`: each of them once. */
    private setOf(items: Value, want: PType | null, from: ts.Expression): Value {
        const { of } = items.type as { k: "list"; of: PType }, type = want ?? this.classes.setOf(of, from);
        if (type?.k !== "set") throw new Refused();
        if (!sameType(type.of, of)) throw this.refuse("PTS0001", from, `Expected ${spoken({ k: "list", of: type.of })}, got ${spoken(items.type)}`);
        const name = `purrOnce_${purrType(type).replace(/\W+/g, "_")}`;
        this.customSupport.set(name, [`${purrType(type)} ${name}(${purrType(items.type)} all)`, "{", `    mut ${purrType(type)} items = default;`, "    foreach (var one in all) items.Add(one);", "    return items;", "}"]);
        return { code: `${name}(${items.code})`, type };
    }

    private construct(node: ts.NewExpression, want?: PType): Value {
        const made = this.classes.classOf(this.checker.getSymbolAtLocation(node.expression));
        if (made?.kind === "simulated") return this.make(made, node);
        const shared = this.classes.shared;
        if (shared.types.size) {
            const name = shared.name(this.checker, this.checker.getSymbolAtLocation(node.expression));
            const type = shared.types.get(name);
            if (type && !shared.enums.has(name)) {
                this.args(node, 0);
                return { code: name + " { }", type };
            }
        }
        const plain = this.classes.plainMade(node);
        if (plain) return this.constructPlain(plain, node);
        if (ts.isIdentifier(node.expression) && !this.find(node.expression.text)) {
            if (node.expression.text === "Map") {
                const args = this.args(node, [0, 1]);
                const fromAst = want?.k === "map" && !node.typeArguments ? undefined : this.classes.containerFromInit(node, node, false);
                if (fromAst === null) throw new Refused();
                const pairs = pairsOf(node), filled = fromAst ?? want;
                if (pairs && filled?.k === "map") {
                    return { code: pairs.length ? `[${pairs.map(([key, value]) => `${keyText(this.stored(key, filled.key))}: ${this.stored(value, filled.value)}`).join(", ")}]` : "default", type: filled };
                }
                if (args.length === 1) {
                    const copied = !this.isMap(args[0]!) ? null : this.expression(args[0]!, fromAst ?? want);
                    if (copied?.type.k !== "map") {
                        throw this.refuse("PTS0002", args[0]!, "new Map(...) takes pairs like [[\"a\", 1]], or another Map. Add the rest with set.");
                    }
                    if (fromAst && !sameType(fromAst, copied.type)) {
                        throw this.refuse("PTS0001", args[0]!, `Expected ${spoken(fromAst)}, got ${spoken(copied.type)}`);
                    }
                    return { code: copied.code, type: fromAst ?? copied.type };
                }
                const type = fromAst ?? (want?.k === "map" ? want : null);
                if (!type || type.k !== "map") {
                    throw this.refuse("PTS0001", node, "Add this Map's types, like new Map<PlayerID, i32>()");
                }
                return { code: "default", type };
            }
            if (node.expression.text === "Set") {
                const args = this.args(node, [0, 1]);
                const fromAst = want?.k === "set" && !node.typeArguments ? undefined : this.classes.containerFromInit(node, node, false);
                if (fromAst === null) throw new Refused();
                const type = fromAst?.k === "set" ? fromAst : want?.k === "set" ? want : null;
                if (args.length === 1) {
                    const arg = skipOuter(args[0]!);
                    if (ts.isArrayLiteralExpression(arg) && arg.elements.some(ts.isSpreadElement)) return this.setOf(this.listJoined(arg.elements, type?.k === "set" ? { k: "list", of: type.of } : undefined), type, arg);
                    if (ts.isArrayLiteralExpression(arg)) {
                        if (!type) {
                            throw this.refuse("PTS0001", node, "Add this Set's type, like new Set<i32>([1, 2])");
                        }
                        const items = arg.elements.map(e => {
                            if (ts.isOmittedExpression(e)) {
                                throw this.refuse("PTS0002", e, "A Set can't have empty places. Give each one a value.");
                            }
                            return this.coerce(this.expression(e, type.of), type.of, e);
                        });
                        return { code: items.length ? `[${items.join(", ")}]` : "default", type };
                    }
                    const copied = (this.isSet(arg) ? null : this.listedFrom(arg)) ?? this.eachOf(this.expression(args[0]!, type ?? undefined));
                    if (copied.type.k === "list") return this.setOf(copied, type, args[0]!);
                    if (copied.type.k !== "set") {
                        throw this.refuse("PTS0002", args[0]!, "new Set(...) takes a list literal like [1, 2], another Set to copy, or nothing");
                    }
                    if (type && !sameType(type, copied.type)) {
                        throw this.refuse("PTS0001", args[0]!, `Expected ${spoken(type)}, got ${spoken(copied.type)}`);
                    }
                    return { code: copied.code, type: type ?? copied.type };
                }
                if (!type) {
                    throw this.refuse("PTS0001", node, "Add this Set's type, like new Set<i32>()");
                }
                return { code: "default", type };
            }
        }
        const ownProp = ts.isPropertyAccessExpression(node.expression)
            ? ownName(this.checker, this.checker.getSymbolAtLocation(node.expression)) : undefined;
        if (ownProp === "Geometry.Mesh") {
            this.args(node, 0);
            return { code: "Geometry.Mesh { }", type: GEO_MESH };
        }
        if (ownProp === "Geometry.Bounds") {
            this.args(node, 0);
            return { code: "Geometry.Bounds { }", type: GEO_BOUNDS };
        }
        if (ownProp === "Navigation.NavMesh") {
            this.args(node, 0);
            return { code: "Navigation.NavMesh { }", type: NAV_MESH };
        }
        const physSpec = physicsComponentFromOwn(ownProp);
        if (physSpec && physSpec.isCollider && physSpec.tsName !== "TilemapCollider") {
            const opts = new Map<string, ts.Expression>();
            const args = node.arguments ?? [];
            if (args.length > 1) throw this.refuse("PTS0002", node, `new Physics${physSpec.dim}D.${physSpec.tsName} takes at most one options object`);
            if (args.length === 1) {
                const obj = skipOuter(args[0]!);
                if (!ts.isObjectLiteralExpression(obj)) throw this.refuse("PTS0002", obj, "collider options must be an object literal");
                for (const p of obj.properties) {
                    if ((!ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) || !ts.isIdentifier(p.name)) {
                        throw this.refuse("PTS0002", p, "collider options must be named properties");
                    }
                    opts.set(p.name.text, ts.isPropertyAssignment(p) ? p.initializer : p.name);
                }
            }
            const code = componentValue(this.renderPhysicsComponent(physSpec.dim, physSpec.tsName, physSpec.purr, opts));
            return { code, type: { k: "physicsComp", dim: physSpec.dim, name: physSpec.tsName, purr: physSpec.purr } };
        }
        const own = ts.isIdentifier(node.expression)
            ? ownName(this.checker, this.checker.getSymbolAtLocation(node.expression)) : undefined;
        if (own === "Int3") {
            const args = this.args(node, [0, 3]);
            const values = args.map(a => this.typed(a, INT));
            while (values.length < 3) values.push("0");
            return { code: `int3(${values.join(", ")})`, type: INT3 };
        }
        const parts = own === "Vec2" ? 2 : own === "Vec3" ? 3 : own === "Quat" ? 4 : 0;
        if (!parts) {
            throw this.refuse("PTS0002", node, made?.kind === "event" ? `An event can't be made with new. Use Match.send(${made.name}, { ... }).`
                : made ? `An input can't be made with new. Take it as a parameter: move(input: ${made.name}).`
                : node.expression.getText() === "Array" ? noArray("new Array")
                : `new ${node.expression.getText()} isn't supported in simulated code. Create it in View(() => ...) or @view.`);
        }
        const args = this.args(node, [0, parts]);
        if (own === "Quat" && args.length !== 4 && args.length !== 0) {
            throw this.refuse("PTS0002", node, "new Quat takes x, y, z and w, or nothing");
        }
        const values = args.map(a => this.typed(a, FLOAT));
        while (values.length < parts) values.push(own === "Quat" && values.length === 3 ? "1" : "0");
        return own === "Quat"
            ? { code: `quaternion(${values.join(", ")})`, type: QUAT }
            : { code: `float${parts}(${values.join(", ")})`, type: parts === 2 ? VEC2 : VEC3 };
    }

    /** `new Enemy(3)`: an entity of the class, which its constructor runs on where it has one. Of a class that one defineEntity has, the whole of that. */
    private make(cls: SimClass, node: ts.NewExpression): Value {
        this.canSpawn(cls, node);
        const whole = this.wholeOf(cls, node);
        if (whole) return this.makeWhole(cls, whole, node);
        const maker = makerOf(cls), type: PType = { k: "entity", of: cls };
        const spawned = `Spawn(${[...this.componentsMade(cls), "Transform"].join(", ")})`;
        if (!maker) {
            this.args(node, 0);
            return { code: spawned, type };
        }
        const args = this.makerGiven(maker, node), name = this.classes.functions.of(`${cls.name}_new`, `new ${cls.name}`);
        const params = maker.params.map(p => ({ type: purrType(handedType(p)), name: purrLocal(p.name, this.classes.all) }));
        this.makingFunction(name, `new ${cls.name}`, purrType(type), [{ cls, maker, args: params.map(p => p.name) }], params, [], []);
        return { code: `${name}(${[...args, spawned].join(", ")})`, type };
    }

    /** The entity that `new` and `spawn` of `cls` make, where one defineEntity has the class: refused where more have. */
    private wholeOf(cls: SimClass, node: ts.Node): SimEntity | undefined {
        const all = this.classes.entitiesOf(cls);
        if (all.length < 2) return all[0];
        throw this.refuse("PTS0002", node, `${cls.name} is in ${all.slice(0, -1).map(e => e.name).join(", ")} and ${all.at(-1)!.name}. Spawn the one you mean, like ${all[0]!.name}.spawn({ ... }).`);
    }

    /**
     * `new Bullet(at, 300)` of the class that `ent` has: a spawn of it, whose other classes' constructors have their defaults
     * and run first. Bullet's own is handed the values, and nothing that the spawn gives is set again after it.
     */
    private makeWhole(cls: SimClass, ent: SimEntity, node: ts.NewExpression): Value {
        const maker = makerOf(cls), type: PType = { k: "entity", of: cls }, made: PType = { k: "defined", of: ent };
        if (!maker) this.args(node, 0);
        const args = maker ? this.makerGiven(maker, node) : [], spawned = this.spawnEntity(ent, node, cls);
        const params = maker?.params.map(p => ({ type: purrType(handedType(p)), name: purrLocal(p.name, this.classes.all) })) ?? [];
        const parts = makersOf(ent, cls).map(p => ({ ...p, args: p.cls === cls ? params.map(q => q.name) : this.madeAlone(p, node, `new ${cls.name}(...)`, null) }));
        if (!parts.length) return { code: `${purrType(type)}(${spawned.code})`, type, spawned: spawned.code };
        const name = this.classes.functions.of(`${cls.name}_new`, `new ${cls.name}`);
        this.makingFunction(name, `new ${cls.name}`, purrType(made), parts, params, [], [], cls);
        return { code: `${name}(${[...args, spawned.code].join(", ")})`, type };
    }

    /** What a constructor that is handed nothing runs with, each its own default: refused where one has none, by what `made` it. `with`: whose `new` would do. */
    private madeAlone({ cls, maker }: { readonly cls: SimClass; readonly maker: SimMethod }, node: ts.Node, made: string, instead: SimClass | null): string[] {
        const names = maker.params.filter(p => !p.loose).map(p => p.name), defaults = names.length === 1 ? "it a default" : "them defaults";
        if (names.length) {
            throw this.refuse("PTS0002", node, `${made} can't give ${names.join(" and ")} to ${cls.name}'s constructor. ` +
                (instead ? `Use new ${instead.name}(${names.join(", ")}), or give ${defaults}.` : `Give ${defaults}.`));
        }
        return handsOf(this.tree, maker).map(h => zeroOf(h.type));
    }

    /** Refuses making one of `cls` where this code can't, or where the class can't be made. */
    private canSpawn(cls: SimClass, node: ts.Node): void {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        if (this.worker) throw this.workerSpawn(cls.name, node);
        if (!cls.isAbstract) return;
        const how = (name: string) => ts.isNewExpression(node) ? `new ${name}(...)` : `${name}.spawn({ ... })`;
        const under = this.tree.subtree(cls).filter(c => !c.isAbstract).map(c => how(c.name));
        throw this.refuse("PTS0002", node, `${cls.name} is abstract and can't be spawned. Spawn a subclass` + (under.length ? `: ${under.join(", ")}` : `, like class Harvester extends ${cls.name}`));
    }

    /** The components an entity of `cls` spawns with, its own first: each with its fields as `set` has them, and none yet in those that its constructor starts. */
    private componentsMade(cls: SimClass, set: ReadonlyMap<SimClass, readonly string[]> = new Map(), but: ReadonlySet<SimClass> = new Set()): string[] {
        const parts: string[] = [];
        for (let at: SimClass | null = cls; at; at = at.base) {
            if (but.has(at)) continue;
            const fields = [...emptyUntilMade(at).map(f => `${f.purr} = ${zeroOf(f.type)}`), ...set.get(at) ?? []];
            parts.push(fields.length ? `${at.name} { ${fields.join(", ")} }` : at.name);
        }
        return parts;
    }

    /**
     * The function that runs the constructors of `parts` on an entity just spawned, and then sets the fields a spawn gives,
     * which TypeScript has only once there is an object. Its place, which the spawn gives it from the start, is set again
     * where they may have moved it. Handed what `params` are, the values, and the entity last, which it gives back: as an
     * object of `gives`, where it's the `new` or the `spawn` of that class.
     */
    private makingFunction(name: string, named: string, type: string, parts: readonly { cls: SimClass; maker: SimMethod; args: readonly string[] }[],
                           params: readonly { type: string; name: string }[], values: readonly SpawnValue[], places: readonly string[], gives?: SimClass): void {
        const lines: string[] = [];
        const [placed, ...placeFields] = places;
        if (placed) lines.push(`${placed} purrPlace = purrWorld.Get<${placed}>(purrMade);`);
        for (const { cls, maker, args } of parts) {
            const variant = this.tree.variant(maker, cls, "function");
            this.ctx.use(variant);
            lines.push(`${variant.purr}(${args.join(", ")}) at ${type === `Entity<${cls.name}>` ? "purrMade" : `Entity<${cls.name}>(purrMade)`};`);
        }
        if (placed) lines.push(`purrWorld.Edit<${placed}>(purrMade, purrAt) { ${placeFields.map(f => `purrAt.${f} = purrPlace.${f};`).join(" ")} }`);
        for (const owner of new Set(values.map(v => v.owner))) {
            lines.push(`purrWorld.Edit<${owner.name}>(purrMade, purrSet) { ${values.filter(v => v.owner === owner).map(v => `purrSet.${v.field.purr} = ${v.name};`).join(" ")} }`);
        }
        const takes = [...params.map(p => `${p.type} ${p.name}`), ...values.map(v => `${purrType(v.field.type)} ${v.name}`), `${type} purrMade`];
        const own = parts.find(p => p.cls === gives) ?? parts[0]!;
        this.customSupport.set(name, Object.assign([
            `${gives ? `Entity<${gives.name}>` : type} ${name}(${takes.join(", ")})${placed || values.length ? " given (mut World purrWorld)" : ""}`,
            "{",
            ...lines.map(line => `    ${line}`),
            `    return ${gives ? `Entity<${gives.name}>(purrMade)` : "purrMade"};`,
            "}",
        ], { is: { named, at: own.maker.begins!.written ?? own.cls.node.name! } }));
    }

    /**
     * A spawn that runs the constructors of `parts`, whose parameters it can't give: `Enemy.spawn({ hp: 5, position: at })`.
     * `spawned`: the entity with its place, `component` and its fields that `pose` gives, and what goes on it after: `whole`,
     * where it's the spawn of a class that one has.
     */
    private spawnMade(node: ts.CallExpression, of: string, type: PType, parts: readonly { cls: SimClass; maker: SimMethod }[], values: readonly SpawnValue[],
                      place: { readonly component: string; readonly fields: readonly string[]; readonly owner: boolean }, spawned: string, whole?: SimEntity): string {
        for (const { cls, maker } of parts) {
            const { helpers } = this.ctx, news = this.classes.entitiesOf(cls), isMade = news.length > 1 ? false : type.k === "entity" || parts.every(p => p.cls === cls || p.maker.params.every(q => q.loose));
            this.madeAlone({ cls, maker }, node, "spawn", isMade ? cls : null);
            const calls = (name: string) => (n: ts.Node) => ts.isCallExpression(n) && ts.isPropertyAccessExpression(n.expression) && n.expression.name.text === name;
            const owned = place.owner ? helpers.asMade(maker, calls("giveOwnership")) : null;
            if (owned) throw this.refuse("PTS0002", node, `${cls.name}'s constructor sets the owner too. Set it in one place.`);
            const under = place.fields.length ? helpers.asMade(maker, calls("setParent")) : null;
            if (under) throw this.refuse("PTS0002", node, `${cls.name}'s constructor sets a parent, so this ${/position/i.test(place.fields[0]!) ? "position" : /scale/i.test(place.fields[0]!) ? "scale" : "rotation"} is unclear. Set it on the next line.`);
        }
        const moves = place.fields.length > 0 && parts.some(p => this.ctx.helpers.asMade(p.maker, setsPose));
        const places = moves ? [place.component, ...place.fields] : [];
        const wanted = [of, "spawn", ...values.map(v => v.name)].join("_");
        const name = this.classes.functions.of(wanted, `${of}.spawn ${values.map(v => `${v.owner.name}.${v.field.name}`).join()} ${places.join()}`);
        // (Each constructor works out the values that it isn't given)
        this.makingFunction(name, `${of}.spawn`, purrType(whole ? { k: "defined", of: whole } : type), parts.map(p => ({ ...p, args: handsOf(this.tree, p.maker).map(h => zeroOf(h.type)) })), [], values, places,
            whole && type.k === "entity" ? type.of! : undefined);
        return `${name}(${[...values.map(v => v.code), spawned].join(", ")})`;
    }

    private spawnPose(given: ts.Expression | undefined, physics: boolean) {
        const pose = new Map<string, ts.Expression>();
        if (given && ts.isObjectLiteralExpression(given)) for (const p of given.properties) {
            if ((!ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) || !ts.isIdentifier(p.name)) continue;
            const key = p.name.text;
            if (key !== "parent" && !localPose(key) && key !== "position" && key !== "rotation") continue;
            if (physics && (key === "parent" || localPose(key))) {
                throw this.refuse("PTS0012", p, "An entity with a physics Body can't spawn with a parent or local coordinates. Use one without a Body.");
            }
            pose.set(key, ts.isPropertyAssignment(p) ? p.initializer : p.name);
        }
        const target = pose.get("parent");
        const parent = target && skipOuter(target).kind !== ts.SyntaxKind.NullKeyword ? target : undefined;
        const world = pose.has("position") || pose.has("rotation");
        if (given && (parent && world && [...pose.keys()].some(localPose)
            || pose.has("position") && pose.has("localPosition") || pose.has("rotation") && pose.has("localRotation"))) {
            throw this.refuse("PTS0002", given, "Pick one space for spawn: position and rotation, or localPosition, localRotation and localScale");
        }
        return { parent, world, position: pose.get("position") ?? pose.get("localPosition"),
            rotation: pose.get("rotation") ?? pose.get("localRotation"), scale: pose.get("localScale") };
    }

    private parentSpawn(spawn: Value, parent: ts.Expression | undefined, world: boolean): Value {
        if (!parent) return spawn;
        const up = this.parentArgument(parent);
        const type = purrType(spawn.type);
        if ((spawn.type.k !== "entity" && spawn.type.k !== "defined") || !spawn.type.of) throw new Error("untyped spawn");
        const fn = "purrParentSpawn_" + spawn.type.of.name;
        this.customSupport.set(fn, [
            `${type} ${fn}(${type} made, Entity parent, bool stays)`,
            "{",
            "    made.SetParent(parent, stays);",
            "    return made;",
            "}",
        ]);
        return { code: `${fn}(${spawn.code}, ${up}, ${world})`, type: spawn.type };
    }

    private spawn(cls: SimClass, node: ts.CallExpression): Value {
        this.canSpawn(cls, node);
        const whole = this.wholeOf(cls, node);
        if (whole) return this.spawnEntity(whole, node, cls);
        const [given] = this.args(node, [0, 1]), maker = makerOf(cls);
        // Each field to the class that declares it: Elite { rank = 2 }, Harvester, Unit { hp = 40 }
        const fields = new Map<SimClass, string[]>(), values: SpawnValue[] = [];
        const { parent, world, position, rotation, scale } = this.spawnPose(given, false);
        let owner: string | null = null;
        let inChunk: string | null = null;
        if (given) {
            if (!ts.isObjectLiteralExpression(given)) {
                throw this.refuse("PTS0002", given, `Pass ${cls.name}.spawn an object literal: ${cls.name}.spawn({ speed: 2, position: at })`);
            }
            for (const p of given.properties) {
                if (!ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) {
                    throw this.refuse("PTS0002", p, "Name each spawn field, like speed: 2");
                }
                if (!ts.isIdentifier(p.name)) throw this.refuse("PTS0002", p.name, "Name each spawn field, like speed: 2");
                const name = p.name.text;
                const value = ts.isPropertyAssignment(p) ? p.initializer : p.name;
                if (name === "position" || name === "rotation" || name === "parent" || localPose(name)) continue;
                if (name === "owner") owner = this.typed(value, PLAYER);
                else if (name === "inChunk") {
                    inChunk = this.typed(value, CHUNK);
                } else {
                    const found = this.spawnField(cls, p.name);
                    if (maker) {
                        values.push(this.spawnValue(found, value));
                        continue;
                    }
                    const list = fields.get(found.owner) ?? [];
                    list.push(`${found.field.purr} = ${this.typed(value, found.field.type)}`);
                    fields.set(found.owner, list);
                }
            }
        }
        const parts = this.componentsMade(cls, fields);
        const place = [position && `localPosition = ${this.typed(position, VEC3)}`, rotation && `localRotation = ${this.typed(rotation, QUAT)}`,
            scale && `localScale = ${this.typed(scale, VEC3)}`].filter(Boolean);
        parts.push(place.length ? `Transform { ${place.join(", ")} }` : "Transform");
        if (owner && owner !== "default") parts.push(`Owner { player = ${owner} }`);
        if (inChunk) parts.push(`Visibility { group = ${inChunk}.group }`);
        const type: PType = { k: "entity", of: cls }, spawned = `Spawn(${parts.join(", ")})`;
        const code = maker ? this.spawnMade(node, cls.name, type, [{ cls, maker }], values, {
            component: "Transform", fields: [...position ? ["localPosition"] : [], ...rotation ? ["localRotation"] : [], ...scale ? ["localScale"] : []], owner: !!owner,
        }, spawned) : spawned;
        return this.parentSpawn({ code, type }, parent, world);
    }

    /** The field `name` that a spawn of `cls` gives. */
    private spawnField(cls: SimClass, name: ts.Identifier): { readonly field: SimField; readonly owner: SimClass } {
        const found = this.tree.field(name.text, cls), holds = found ? undefined : this.tree.pageTyped(name.text, cls);
        if (found) return found;
        throw this.refuse("PTS0002", name, holds ? `spawn can't set ${name.text}, it's this machine's. ${instead(holds, `Set it in ${madeIn(holds, cls.name)}.`)}` : this.tree.isLocal(name.text, cls)
            ? `${name.text} is @local, so spawn can't set it`
            : `${cls.name} has no field ${name.text}. spawn takes its fields, position, rotation and owner.`);
    }

    /** A field that a spawn sets once the constructor has run, by the name its function has it. */
    private spawnValue({ field, owner }: { readonly field: SimField; readonly owner: SimClass }, value: ts.Expression): SpawnValue {
        return { field, owner, name: purrLocal(field.name, this.classes.all), code: this.typed(value, field.type) };
    }

    // ----------------------------------------------------------------------------------------- defineEntity & physics

    /** A worker, or what one calls, spawning an entity: the match's alone to do. */
    private workerSpawn(name: string, node: ts.Node): Refused {
        return this.workerCant(node, `spawn a ${name}`,
            "Return what it made, and send a @command with it from the @view that awaits the worker: the match spawns there.", "is no part of the match");
    }

    /**
     * `Crate.spawn({ position: ..., crate: { hp: 50 } })` -> `Spawn(...)` (wrapped in `purrAttachParts_Crate` if compound).
     * `of`: it's `CrateState.spawn({ position: ..., hp: 50 })`, or the `new` of that class, which one defineEntity has.
     */
    private spawnEntity(ent: SimEntity, node: ts.CallExpression | ts.NewExpression, of?: SimClass): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        if (this.worker) throw this.workerSpawn(ent.name, node);
        // (`new` of a class it has gives nothing but that one's constructor its values: makeWhole runs those)
        const [given] = ts.isCallExpression(node) ? this.args(node, [0, 1]) : [];
        const { parent, world, position: positionExpr, rotation: rotationExpr, scale } = this.spawnPose(given, ent.hasBody);
        let angleExpr: ts.Expression | null = null;
        let ownerExpr: ts.Expression | null = null;
        let inChunkExpr: ts.Expression | null = null;
        const slotOverrides = new Map<string, Map<string, ts.Expression>>();
        // `link: new PurrNavMeshLink({ ... })` is a new one, and `link: { ... }` defineEntity's with these of its settings
        const anew = new Set<string>();
        let wholeLink: NavSettings["whole"], linkGiven: ts.Node | undefined;
        const optionsOf = (slot: SimEntitySlot & { readonly options: ReadonlyMap<string, ts.Expression> }) => anew.has(slot.key) ? new Map<string, ts.Expression>() : slot.options;
        if (given) {
            if (!ts.isObjectLiteralExpression(given)) {
                throw this.refuse("PTS0002", given, of ? `Pass ${of.name}.spawn an object literal: ${of.name}.spawn({ speed: 2, position: at })` : `${ent.name}.spawn takes an object literal`);
            }
            const own = of && ent.slots.find(s => s.kind === "simulated" && s.cls === of)!.key;
            for (const p of given.properties) {
                if ((!ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) || !ts.isIdentifier(p.name)) {
                    throw this.refuse("PTS0002", p, of ? "Name each spawn field, like speed: 2" : `${ent.name}.spawn needs a name for each option`);
                }
                const key = p.name.text;
                const val = ts.isPropertyAssignment(p) ? p.initializer : p.name;
                if (key === "position" || key === "rotation" || key === "parent" || localPose(key)) continue;
                if (key === "angle" && !own) angleExpr = val;
                else if (key === "owner") ownerExpr = val;
                else if (key === "inChunk") inChunkExpr = val;
                else if (own) {
                    this.spawnField(of!, p.name);
                    slotOverrides.set(own, (slotOverrides.get(own) ?? new Map<string, ts.Expression>()).set(key, val));
                } else {
                    const slot = ent.slots.find(s => s.key === key);
                    if (!slot) {
                        throw this.refuse("PTS0002", p.name, `${ent.name} has no component ${key}. Use ` +
                    `${ent.slots.map(s => s.key).join(", ") || "(none)"}, position, rotation, angle, owner or inChunk.`);
                    }
                    const obj = skipOuter(val);
                    if (isNavSlot(slot)) {
                        const said: NavSettings = { options: new Map() };
                        if (!this.settingsRead(slot.kind, obj, said)) this.settingsWhole(slot.kind, obj, said);
                        if (said.whole || this.newNav(obj)) anew.add(key);
                        if (slot.kind === "link") [wholeLink, linkGiven] = [said.whole, anew.has(key) ? obj : undefined];
                        slotOverrides.set(key, said.options);
                        continue;
                    }
                    if (!ts.isObjectLiteralExpression(obj)) {
                        throw this.refuse("PTS0002", val, `Give ${key} an object literal: ${ent.name}.spawn({ ${key}: { ... } })`);
                    }
                    const map = new Map<string, ts.Expression>();
                    for (const sp of obj.properties) {
                        if ((!ts.isPropertyAssignment(sp) && !ts.isShorthandPropertyAssignment(sp)) || !ts.isIdentifier(sp.name)) {
                            throw this.refuse("PTS0002", sp, `${key} needs a name for each field`);
                        }
                        map.set(sp.name.text, ts.isPropertyAssignment(sp) ? sp.initializer : sp.name);
                    }
                    slotOverrides.set(key, map);
                }
            }
        }
        const parts: string[] = [ent.name];
        // 1. Simulated component slots (including their inheritance chains)
        const emittedSim = new Set<SimClass>(), makers = makersOf(ent, of), values: SpawnValue[] = [];
        for (const slot of ent.slots) {
            if (slot.kind !== "simulated") continue;
            const overrides = slotOverrides.get(slot.key), maker = makerOf(slot.cls);
            // An entity has one component of a class, which two classes under it share
            let shares: SimClass | null = slot.cls;
            while (shares && !emittedSim.has(shares)) shares = shares.base;
            if (maker && makerOf(shares)) {
                throw this.refuse("PTS0002", node, `${shares!.name}'s constructor would run twice for ${ent.name}. Remove ${slot.key}, or that constructor.`);
            }
            const fields = new Map<SimClass, string[]>();
            if (overrides) {
                for (const [fName, fVal] of overrides) {
                    const found = this.tree.field(fName, slot.cls);
                    if (!found) {
                        throw this.refuse("PTS0002", fVal, `${slot.cls.name} has no field ${fName}`);
                    }
                    if (maker) {
                        const value = this.spawnValue(found, fVal);
                        // (Two slots may each have a field of the name)
                        while (values.some(v => v.name === value.name)) value.name += "_";
                        values.push(value);
                        continue;
                    }
                    const list = fields.get(found.owner) ?? [];
                    list.push(`${found.field.purr} = ${this.typed(fVal, found.field.type)}`);
                    fields.set(found.owner, list);
                }
            }
            parts.push(...this.componentsMade(slot.cls, fields, emittedSim));
            for (let at: SimClass | null = slot.cls; at; at = at.base) emittedSim.add(at);
        }
        // 2. Pose & Body (Body + CollisionFilter + BodySettings, CharacterController + kinematic Body + Capsule, OR Transform)
        const bodySlot = ent.slots.find((s): s is Extract<SimEntitySlot, { kind: "physics" }> => s.kind === "physics" && s.tsName === "Body");
        const controllerSlot = ent.slots.find((s): s is Extract<SimEntitySlot, { kind: "physics" }> => s.kind === "physics" && s.tsName === "CharacterController");
        const bodyOptions = new Map<string, ts.Expression>(bodySlot?.options);
        if (bodySlot) {
            const merged = new Map<string, ts.Expression>(bodySlot.options);
            const ov = slotOverrides.get(bodySlot.key);
            if (ov) for (const [k, v] of ov) merged.set(k, v);
            for (const [k, v] of merged) bodyOptions.set(k, v);
            const type = ov?.get("type");
            if (type && ent.slots.some(isWheel) && this.classes.constantText(type) === "static") {
                throw this.refuse("PTS0004", type, `A static body never moves, so ${ent.name}'s wheels would do nothing. Use type: "dynamic".`);
            }
            const spec = physicsComponentSpec(bodySlot.dim, "Body")!;
            const bodyFields: string[] = [];
            const filterFields: string[] = [];
            const settingsFields: string[] = [];
            // Top-level position / rotation / angle overrides take precedence over Body options
            if (positionExpr) {
                if (bodySlot.dim === 3) {
                    bodyFields.push(`position = ${this.typed(positionExpr, VEC3)}`);
                } else {
                    const pv = this.receiver(positionExpr);
                    if (pv.type.k === "vec2") bodyFields.push(`position = ${pv.code}`);
                    else if (pv.type.k === "vec3") bodyFields.push(`position = ${/^\w+$/.test(pv.code) ? pv.code : `(${pv.code})`}.xy`);
                    else throw this.refuse("PTS0001", positionExpr, `A 2D position needs a Vec2 or Vec3, and this is ${spoken(pv.type)}`);
                }
                merged.delete("position");
            }
            if (rotationExpr && bodySlot.dim === 3) {
                bodyFields.push(`rotation = ${this.typed(rotationExpr, QUAT)}`);
                merged.delete("rotation");
            }
            if ((angleExpr || rotationExpr) && bodySlot.dim === 2) {
                bodyFields.push(`angle = ${angleExpr ? this.typed(angleExpr, FLOAT) : `${this.bodyAngle()}(${this.typed(rotationExpr!, QUAT)})`}`);
                merged.delete("angle");
            }
            for (const [k, expr] of merged) {
                const f = spec.fields[k];
                if (!f) throw this.refuse("PTS0002", expr, noPhysicsMember(bodySlot.dim, "Body", "option", k));
                const rendered = this.renderPhysicsField(expr, f);
                if (f.target === "self") bodyFields.push(`${f.purr} = ${rendered}`);
                else if (f.target === "filter") filterFields.push(`${f.purr} = ${rendered}`);
                else settingsFields.push(`${f.purr} = ${rendered}`);
            }
            if (this.ctx.pixels && bodySlot.dim === 2) pixelsDefaults("Body", bodyFields);
            parts.push(bodyFields.length ? `${PACKAGE}Body { ${bodyFields.join(", ")} }` : `${PACKAGE}Body`);
            if (filterFields.length) parts.push(`${PACKAGE}CollisionFilter { ${filterFields.join(", ")} }`);
            else if (this.classes.usesLayers) parts.push(`${PACKAGE}CollisionFilter`);
            if (settingsFields.length) parts.push(`${PACKAGE}BodySettings { ${settingsFields.join(", ")} }`);
            else if (this.classes.usesBodySettings && bodySlot.dim === 3) parts.push(`${PACKAGE}BodySettings`);
        } else if (controllerSlot) {
            const bodyFields: string[] = [`type = ${PACKAGE}BodyType.Kinematic`];
            if (positionExpr) bodyFields.push(`position = ${this.typed(positionExpr, VEC3)}`);
            if (rotationExpr) bodyFields.push(`rotation = ${this.typed(rotationExpr, QUAT)}`);
            parts.push(`${PACKAGE}Body { ${bodyFields.join(", ")} }`);
            const merged = new Map<string, ts.Expression>(controllerSlot.options);
            const ov = slotOverrides.get(controllerSlot.key);
            if (ov) for (const [k, v] of ov) merged.set(k, v);
            const spec = physicsComponentSpec(3, "CharacterController")!;
            const capsuleFields: string[] = [];
            const ctrlFields: string[] = [];
            for (const [k, expr] of merged) {
                const f = spec.fields[k];
                if (!f) throw this.refuse("PTS0002", expr, `Physics3D.CharacterController has no option ${k}`);
                const rendered = this.renderPhysicsField(expr, f);
                if (f.target === "capsule") capsuleFields.push(`${f.purr} = ${rendered}`);
                else ctrlFields.push(`${f.purr} = ${rendered}`);
            }
            parts.push(capsuleFields.length ? `${PACKAGE}Capsule { ${capsuleFields.join(", ")} }` : `${PACKAGE}Capsule`);
            parts.push(ctrlFields.length ? `${PACKAGE}CharacterController { ${ctrlFields.join(", ")} }` : `${PACKAGE}CharacterController`);
        } else {
            const place = [
                positionExpr && `localPosition = ${this.typed(positionExpr, VEC3)}`,
                rotationExpr && `localRotation = ${this.typed(rotationExpr, QUAT)}`,
                scale && `localScale = ${this.typed(scale, VEC3)}`,
            ].filter(Boolean);
            parts.push(place.length ? `Transform { ${place.join(", ")} }` : "Transform");
        }
        // 3. Colliders: first of each Purr shape kind goes on Spawn(...); any extras go into purrAttachParts_<Name>
        let hasExtraParts = false;
        const kept: string[] = [];
        for (const slot of ent.slots) {
            if (slot.kind !== "physics" || slot.tsName === "Body" || slot.tsName === "CharacterController") continue;
            if (slot.tsName === "TilemapCollider") {
                const given = slotOverrides.get(slot.key);
                for (const [k, expr] of given ?? []) {
                    if (k !== "enabled") {
                        throw this.refuse("PTS0002", expr, `A spawn can't set ${slot.key}'s ${k}: its tiles are laid out when the game is built, the same for every ` +
                            `${ent.name}. Set it in defineEntity, or give ${slot.key} only enabled here.`);
                    }
                }
                if (slot.part?.kept) {
                    const off = given?.get("enabled") ?? slot.options.get("enabled");
                    parts.push(this.keptPart(slot, slot.part.kept, this.renderPhysicsComponent(slot.dim, slot.tsName, slot.purr, new Map(off ? [["enabled", off]] : [])), kept,
                        this.classes.digs ? this.dugMaker(ent, slot) : undefined));
                    hasExtraParts = true;
                    continue;
                }
                const { boxes, chains } = this.tilemapShapes(ent, slot);
                if (!slot.part && boxes.length) parts.push(boxes[0]!);
                if (boxes.length + chains.length > (slot.part || !boxes.length ? 0 : 1)) hasExtraParts = true;
                continue;
            }
            const merged = new Map<string, ts.Expression>(slot.options);
            const ov = slotOverrides.get(slot.key);
            if (ov && !isWheel(slot)) for (const [k, v] of ov) merged.set(k, v);
            if (!slot.part) {
                parts.push(this.renderPhysicsComponent(slot.dim, slot.tsName, slot.purr, merged));
                continue;
            }
            hasExtraParts = true;
            if (!slot.part.kept) continue;
            // Spawned with the entity, which keeps which it is from its first event on; purrAttachParts_ says whose it is
            const made = isWheel(slot) ? this.wheelComponent(ent, slot, ov, bodyOptions) : this.renderPhysicsComponent(slot.dim, slot.tsName, slot.purr, merged);
            parts.push(this.keptPart(slot, slot.part.kept, made, kept));
        }
        // 3b. PurrNavMeshAgent, PurrNavMeshObstacle, PurrNavMeshLink and PurrAnimator slots
        const agentSlot = navSlot(ent.slots, "agent"), obstacleSlot = navSlot(ent.slots, "obstacle"), linkSlot = navSlot(ent.slots, "link");
        for (const slot of agentSlot ? [agentSlot] : []) {
            const { component, members, options, refused } = NAV_PARTS.agent;
            const merged = new Map<string, ts.Expression>(optionsOf(slot));
            const ov = slotOverrides.get(slot.key);
            for (const [k, v] of ov ?? []) merged.set(k, v);
            if (bodySlot && (ov?.has("updatePosition") || slotOverrides.get(bodySlot.key)?.has("type"))) {
                const problem = this.classes.agentsBody(ent.name, merged, bodySlot, bodyOptions);
                if (problem) throw this.refuse("PTS0004", ov?.get("updatePosition") ?? slotOverrides.get(bodySlot.key)!.get("type")!, problem);
            }
            const own: string[] = [], way: string[] = [];
            for (const [k, expr] of merged) {
                const member = options.includes(k) ? members[k]! : undefined;
                if (!member) {
                    throw this.refuse("PTS0002", expr, Object.hasOwn(refused, k) ? `PurrNavMeshAgent.${k} ${refused[k]}`
                        : Object.hasOwn(members, k) ? `A new PurrNavMeshAgent takes no ${k}. Set it in a method that asks for the agent, like @on(Events.Spawned) start(agent: PurrNavMeshAgent).`
                        : `PurrNavMeshAgent has no option ${k}. It has ${options.join(", ")}.`);
                }
                const given = this.typed(expr, member.type);
                (member.way ? way : own).push(`${member.way ?? member.made ?? member.field!} = ${this.navKnown("agent", k, member, expr) ? given : navHeld(member, given)}`);
            }
            if (way.length) own.push(`way = Navigation.Walker { ${way.join(", ")} }`);
            parts.push(own.length ? `${component} { ${own.join(", ")} }` : component);
        }
        if (obstacleSlot) {
            const over = slotOverrides.get(obstacleSlot.key) ?? new Map<string, ts.Expression>(), walks = agentSlot && slotOverrides.get(agentSlot.key);
            const enabled = over.get("enabled") ?? over.get("carving") ?? walks?.get("enabled"), options = optionsOf(obstacleSlot);
            if (agentSlot && enabled) {
                const itself = this.classes.inItsOwnWay(ent.name, agentSlot, new Map([...optionsOf(agentSlot), ...walks ?? []]), obstacleSlot, new Map([...options, ...over]));
                if (itself) throw this.refuse("PTS0004", enabled, itself);
            }
            if (over.has("carving")) this.classes.setsCarving = true;
            else if (!options.has("carving")) this.carvingAsked(over);
            parts.push(this.obstacleMade(options, over));
        }
        if (linkSlot) {
            const options = new Map([...optionsOf(linkSlot), ...slotOverrides.get(linkSlot.key) ?? []]);
            parts.push(`${LINK_PART.component} { info = ${this.linkMade({ options, whole: wholeLink }, linkGiven ?? linkSlot.node, true)} }`);
        }
        for (const slot of ent.slots) {
            if (slot.kind !== "animator") continue;
            this.classes.usesAnimator = true;
            const merged = new Map<string, ts.Expression>(slot.options);
            const ov = slotOverrides.get(slot.key);
            if (ov) for (const [k, v] of ov) merged.set(k, v);
            const animFields: string[] = [];
            for (const [k, expr] of merged) {
                if (k === "applyRootMotion") animFields.push(`applyRootMotion = ${this.typed(expr, BOOL)}`);
                else if (k === "speed") animFields.push(`speed = ${this.typed(expr, FLOAT)}`);
                else if (k === "controller") {
                    let target = expr;
                    while (ts.isParenthesizedExpression(target)) target = target.expression;
                    const ctrl = this.classes.animatorControllerOf(this.checker.getSymbolAtLocation(target));
                    if (!ctrl) {
                        throw this.refuse("PTS0002", expr, "PurrAnimator `controller` must be a top-level const Rig = AnimatorController.define({ ... })");
                    }
                    this.classes.animatorPlays(ctrl, ent);
                    animFields.push(`controller = Animator.Controller.${ctrl.purrName}`);
                }
                else throw this.refuse("PTS0002", expr, `PurrAnimator has no option ${k}`);
            }
            parts.push(animFields.length ? `Animator.Animated { ${animFields.join(", ")} }` : "Animator.Animated");
        }
        if (ownerExpr) {
            const ownerVal = this.typed(ownerExpr, PLAYER);
            if (ownerVal !== "default") parts.push(`Owner { player = ${ownerVal} }`);
        }
        if (inChunkExpr) {
            parts.push(`Visibility { group = ${this.typed(inChunkExpr, CHUNK)}.group }`);
        }
        let spawned = `Spawn(${parts.join(", ")})`;
        if (hasExtraParts) {
            this.needs.attachParts.add(ent);
            spawned = `purrAttachParts_${ent.name}(${[spawned, ...kept].join(", ")})`;
        }
        if (ts.isNewExpression(node)) return { code: spawned, type: { k: "defined", of: ent } };
        const type: PType = of ? { k: "entity", of } : { k: "defined", of: ent };
        if (makers.length) {
            const body = !!bodySlot || !!controllerSlot, turned = angleExpr || rotationExpr && bodySlot?.dim === 2;
            spawned = this.spawnMade(node, of?.name ?? ent.name, type, makers, values, {
                component: body ? `${PACKAGE}Body` : "Transform",
                fields: body ? [...positionExpr ? ["position"] : [], ...rotationExpr && !turned ? ["rotation"] : [], ...turned ? ["angle"] : []]
                    : [...positionExpr ? ["localPosition"] : [], ...rotationExpr ? ["localRotation"] : [], ...scale ? ["localScale"] : []],
                owner: !!ownerExpr,
            }, spawned, of && ent);
        } else if (of) return this.parentSpawn({ code: `${purrType(type)}(${spawned})`, type, spawned }, parent, world);
        return this.parentSpawn({ code: spawned, type }, parent, world);
    }

    /** The component that keeps a part, spawned with it as `made` says: the part's name is put in `names`, for purrAttachParts_. */
    private keptPart(slot: PhysicsSlot, component: string, made: string, names: string[], maker = this.partMaker(slot)): string {
        const part = `purrPart${++this.temps}`;
        names.push(part);
        return `${component} { of = ${maker}(${componentValue(made)}, out var ${part}) }`;
    }

    /** The function that spawns a kind of collider as a part, and hands it back twice: to the component that keeps it, and by `out`. */
    private partMaker(slot: PhysicsSlot): string {
        const name = `purrPart_${slot.purr}`, type = isWheel(slot) ? WHEEL_COMPONENT : PACKAGE + slot.purr;
        this.customSupport.set(name, [
            `Entity<${type}> ${name}(${type} shape, out Entity<${type}> part)`,
            "{",
            `    part = Spawn(${PACKAGE}Part, shape);`,
            "    return part;",
            "}",
        ]);
        return name;
    }

    /** ...and the one that spawns a TilemapCollider whose tiles code changes, with its cells as defineEntity has them (DUG_TILES). */
    private dugMaker(ent: SimEntity, slot: PhysicsSlot): string {
        const { columns, rows, tileSize, offset, solid, extraFields } = this.tilemapGrid(slot);
        const its = `Purr_${ent.name}_${slot.key}`, name = `purrPart_PurrTiles_${ent.name}_${slot.key}`;
        const fields = [...extraFields.filter(f => !f.startsWith("off =")), "off = shape.off"];
        if (this.ctx.pixels) pixelsDefaults("Pieces", fields);
        this.customSupport.set(name, [
            ...tilemapRows(its, columns, rows, tileSize, solid, floatText),
            "",
            `Entity<PurrTiles> ${name}(PurrTiles shape, out Entity<PurrTiles> part)`,
            "{",
            `    part = Spawn(${PACKAGE}Part, PurrTiles { off = shape.off, columns = ${columns}, rows = ${rows} },`,
            `        Tiles.Tilemap { layout = Tiles.Layout.${its}, baked = Tiles.Cells.${its}, most = int3(${columns}, ${rows}, 1) }, ${PACKAGE}Pieces { ${fields.join(", ")} },`,
            `        Tiles.TileColliders { all = [Tiles.TileSource { move = float2(${floatText(offset[0])}, ${floatText(offset[1])}) }], join = Tiles.TileJoin.Solid });`,
            "    return part;",
            "}",
        ]);
        return name;
    }

    /** Renders a physics option value (used in `defineEntity`, `spawn`, and query shape literals). */
    private renderPhysicsOption(expr: ts.Expression, type: PType, asLong?: boolean): string {
        const code = this.coerce(this.expression(expr, type), type, expr);
        return asLong && !/^-?\d+$/.test(code) ? `long(${code})` : code;
    }

    /** ...as the field of a physics component keeps it. */
    private renderPhysicsField(expr: ts.Expression, field: PhysicsFieldSpec): string {
        const code = this.renderPhysicsOption(expr, field.type, field.asLong);
        return field.not ? opposite(code) : code;
    }

    private renderPhysicsComponent(dim: PhysicsDim, tsName: string, purrName: string, options: ReadonlyMap<string, ts.Expression>): string {
        const spec = physicsComponentSpec(dim, tsName)!;
        const fields: string[] = [];
        for (const [k, expr] of options) {
            const f = spec.fields[k];
            if (!f || f.read) throw this.refuse("PTS0002", expr, `Physics${dim}D.${tsName} has no option ${k}`);
            if (f.target === "self") fields.push(`${f.purr} = ${this.renderPhysicsField(expr, f)}`);
        }
        if (this.ctx.pixels && dim === 2) pixelsDefaults(purrName, fields);
        return PACKAGE + (fields.length ? `${purrName} { ${fields.join(", ")} }` : purrName);
    }

    /** What a TilemapCollider's options say, each a constant: its grid, and its `extraFields`, a collider's in Purr. */
    private tilemapGrid(slot: PhysicsSlot): {
        columns: number; rows: number; tileSize: readonly [number, number]; offset: readonly [number, number]; solid: readonly boolean[]; extraFields: string[];
    } {
        const colsExpr = slot.options.get("columns");
        const rowsExpr = slot.options.get("rows");
        const tileSizeExpr = slot.options.get("tileSize");
        const solidExpr = slot.options.get("solid");
        if (!colsExpr || !rowsExpr || !tileSizeExpr || !solidExpr && !(this.classes.digs && slot.part)) {
            throw this.refuse("PTS0002", slot.node, "Physics2D.TilemapCollider requires columns, rows, tileSize and solid" +
                (solidExpr ? "" : `, unless code builds its tiles: ${slot.key}.setSolid(col, row, true)`));
        }
        const columns = this.constNumber(colsExpr);
        const rows = this.constNumber(rowsExpr);
        const tileSize = this.constVec2(tileSizeExpr);
        const offsetExpr = slot.options.get("offset");
        const offset = offsetExpr ? this.constVec2(offsetExpr) : [0, 0] as const;
        if (columns === null || !Number.isInteger(columns) || columns <= 0
            || rows === null || !Number.isInteger(rows) || rows <= 0 || !tileSize || !offset) {
            throw this.refuse("PTS0002", slot.node,
                "Physics2D.TilemapCollider's columns, rows, tileSize and offset must be constants");
        }
        const solid = solidExpr ? this.constBoolArray(solidExpr) : Array<boolean>(columns * rows).fill(false);
        if (!solid || solid.length < columns * rows) {
            throw this.refuse("PTS0002", solidExpr!,
                `Physics2D.TilemapCollider's solid must be a constant array of at least ${columns * rows} booleans or 0/1 numbers`);
        }
        const extraFields: string[] = [];
        for (const key of ["friction", "bounce", "trigger"] as const) {
            const e = slot.options.get(key);
            if (!e) continue;
            const purrKey = key === "trigger" ? "sensor" : key;
            extraFields.push(`${purrKey} = ${this.typed(e, key === "trigger" ? BOOL : FLOAT)}`);
        }
        const enabled = slot.options.get("enabled");
        if (enabled) extraFields.push(`off = ${this.renderPhysicsField(enabled, physicsComponentSpec(2, "TilemapCollider")!.fields.enabled!)}`);
        return { columns, rows, tileSize, offset, solid, extraFields };
    }

    /**
     * Evaluates a compile-time constant TilemapCollider into `Box { ... }` and `Chain { ... }` Purr strings. Boxes side by
     * side have seams that what slides over them catches on, so a level's surface is its outline, in chains, which have
     * none; its boxes are inside of that, where the tiles are solid still. A chain is no trigger and doesn't meet another,
     * so the tiles of a trigger, and of a body that isn't static or kinematic, are boxes alone, whole.
     */
    private tilemapShapes(ent: SimEntity, slot: PhysicsSlot): { boxes: string[]; chains: string[] } {
        const { columns, rows, tileSize, offset, solid, extraFields } = this.tilemapGrid(slot);
        const body = ent.slots.find(s => s.kind === "physics" && s.tsName === "Body") as typeof slot | undefined;
        const type = body?.options.get("type");
        const word = type && this.unwrapConst(type);
        const trigger = slot.options.get("trigger");
        const outlined = word && ts.isStringLiteralLike(word) && (word.text === "static" || word.text === "kinematic")
            && (!trigger || this.unwrapConst(trigger).kind === ts.SyntaxKind.FalseKeyword);
        const rects = outlined ? insideTilemapCells(columns, rows, solid)
            : mergeTilemapCells(columns, rows, solid).map(r => ({ x: r.col, y: r.row, w: r.w, h: r.h }));
        const chains = !outlined ? [] : outlineTilemapCells(columns, rows, solid).map(loop => {
            const points = loop.map(([x, y]) => `float2(${floatText(offset[0] + x * tileSize[0])}, ${floatText(offset[1] + y * tileSize[1])})`);
            return `${PACKAGE}Chain { ${[`points = [${points.join(", ")}]`, "loop = true", ...extraFields.filter(f => !f.startsWith("sensor"))].join(", ")} }`;
        });
        const boxes = rects.map(r => {
            const sx = r.w * tileSize[0];
            const sy = r.h * tileSize[1];
            const ox = offset[0] + (r.x + r.w * 0.5) * tileSize[0];
            const oy = offset[1] + (r.y + r.h * 0.5) * tileSize[1];
            const fields = [
                `size = float2(${floatText(sx)}, ${floatText(sy)})`,
                `offset = float2(${floatText(ox)}, ${floatText(oy)})`,
                ...extraFields,
            ];
            if (this.ctx.pixels) pixelsDefaults("Box", fields);
            return `${PACKAGE}Box { ${fields.join(", ")} }`;
        });
        return { boxes, chains };
    }

    private unwrapConst(expr: ts.Expression): ts.Expression {
        let e = skipOuter(expr);
        if (ts.isIdentifier(e)) {
            const decl = this.checker.getSymbolAtLocation(e)?.valueDeclaration;
            if (decl && ts.isVariableDeclaration(decl) && decl.initializer
                && (ts.getCombinedNodeFlags(decl) & ts.NodeFlags.Const) !== 0) {
                return this.unwrapConst(decl.initializer);
            }
        }
        return e;
    }

    private constNumber(expr: ts.Expression): number | null {
        const e = this.unwrapConst(expr);
        if (ts.isNumericLiteral(e)) return Number(e.text.replace(/_/g, ""));
        if (ts.isPrefixUnaryExpression(e) && e.operator === ts.SyntaxKind.MinusToken) {
            const n = this.constNumber(e.operand);
            return n === null ? null : -n;
        }
        if (ts.isBinaryExpression(e)) {
            const a = this.constNumber(e.left), b = this.constNumber(e.right), op = e.operatorToken.kind;
            if (a !== null && b !== null) {
                if (op === ts.SyntaxKind.PlusToken) return a + b;
                if (op === ts.SyntaxKind.MinusToken) return a - b;
                if (op === ts.SyntaxKind.AsteriskToken) return a * b;
            }
        }
        return null;
    }

    private constVec2(expr: ts.Expression): readonly [number, number] | null {
        const e = this.unwrapConst(expr);
        const text = e.getText().replace(/\s+/g, "");
        if (text === "Vec2.zero") return [0, 0];
        if (text === "Vec2.one") return [1, 1];
        if (ts.isNewExpression(e) && ts.isIdentifier(e.expression)
            && ownName(this.checker, this.checker.getSymbolAtLocation(e.expression)) === "Vec2") {
            const args = e.arguments ?? [];
            const x = args[0] ? this.constNumber(args[0]) : 0;
            const y = args[1] ? this.constNumber(args[1]) : 0;
            if (x !== null && y !== null) return [x, y];
        }
        return null;
    }

    private constVec3(expr: ts.Expression): readonly [number, number, number] | null {
        const e = this.unwrapConst(expr);
        const named = /^float3\((.+)\)$/.exec(VECTOR_CONSTANTS[e.getText().replace(/\s+/g, "")] ?? "");
        if (named) return named[1]!.split(", ").map(Number) as [number, number, number];
        if (!ts.isNewExpression(e) || ownName(this.checker, this.checker.getSymbolAtLocation(e.expression)) !== "Vec3") return null;
        const [x, y, z] = [0, 1, 2].map(i => { const side = e.arguments?.[i]; return side ? this.constNumber(side) : 0; });
        return x === null || y === null || z === null ? null : [x!, y!, z!];
    }

    private constBoolArray(expr: ts.Expression): boolean[] | null {
        const e = this.unwrapConst(expr);
        if (!ts.isArrayLiteralExpression(e)) return null;
        const out: boolean[] = [];
        for (const el of e.elements) {
            if (ts.isSpreadElement(el) || ts.isOmittedExpression(el)) return null;
            const u = this.unwrapConst(el);
            if (u.kind === ts.SyntaxKind.TrueKeyword) out.push(true);
            else if (u.kind === ts.SyntaxKind.FalseKeyword) out.push(false);
            else {
                const n = this.constNumber(u);
                if (n === null) return null;
                out.push(n !== 0);
            }
        }
        return out;
    }

    /** Resolves an `EntityTarget` expression (`this`, `crate`, `body`, `floor`, `e.other`) to a Purr `Entity` expression. */
    private entityTargetCode(expr: ts.Expression): string {
        const clean = skipOuter(expr);
        if (this.isWheel(clean)) {
            throw this.refuse("PTS0002", expr, "A wheel is a ray down to the ground, with no body and no shape of its own: use its car, like this or the entity.");
        }
        if (clean.kind === ts.SyntaxKind.ThisKeyword) return this.self();
        if (ts.isIdentifier(clean)) {
            const local = this.find(clean.text);
            if (local?.componentParam) return this.self();
        }
        const v = this.expression(expr);
        if (v.type.k === "entity" || v.type.k === "defined") return v.code;
        throw this.refuse("PTS0001", expr, `Expected an entity, like this or a component parameter, got ${spoken(v.type)}`);
    }

    /** Resolves `options.ignore` to a Purr `Body` value (`body`, `purrWorld.Get<${PACKAGE}Body>(...)`, or `default`). */
    private ignoreBodyCode(expr: ts.Expression | undefined): string {
        if (!expr) return "default";
        const clean = skipOuter(expr);
        if (clean.kind === ts.SyntaxKind.NullKeyword) return "default";
        if (ts.isIdentifier(clean)) {
            const local = this.find(clean.text);
            if (local?.componentParam) {
                if (local.componentParam.kind === "physics" && local.type.k === "physicsComp" && local.type.name === "Body") {
                    this.needs.param(local.componentParam.tsName, 1);
                    return local.purr;
                }
                if (this.bodyParamName) {
                    this.needs.param(this.bodyParamName, 1);
                    return this.purrName(this.bodyParamName);
                }
                this.needs.world = Math.max(this.needs.world, 1) as Access;
                return `purrWorld.Get<${PACKAGE}Body>(${this.self()})`;
            }
        }
        if (clean.kind === ts.SyntaxKind.ThisKeyword) return this.ownBody();
        const v = this.expression(expr);
        if (v.code === "default") return "default";
        if (v.type.k === "physicsComp" && v.type.name === "Body") return v.code;
        if (v.type.k === "wheel") return this.wheelBody(v);
        if (v.type.k === "entity" || v.type.k === "defined") {
            this.needs.world = Math.max(this.needs.world, 1) as Access;
            return `purrWorld.Get<${PACKAGE}Body>(${v.code})`;
        }
        throw this.refuse("PTS0001", expr, `ignore needs an entity or a physics Body, and this is ${spoken(v.type)}`);
    }

    /** Parses a shape expression (`new Physics3D.SphereCollider({ radius: 2 })` or a collider component parameter). */
    private physicsShapeArg(dim: PhysicsDim, expr: ts.Expression, allowed: readonly string[]): { readonly purrType: string; readonly code: string } {
        const clean = skipOuter(expr);
        if (ts.isNewExpression(clean)) {
            const own = ownName(this.checker, this.checker.getSymbolAtLocation(clean.expression));
            const spec = physicsComponentFromOwn(own);
            if (!spec || spec.dim !== dim || !allowed.includes(spec.purr)) {
                throw this.refuse("PTS0002", expr, `A Physics${dim}D query needs one of ${allowed.join(", ")}`);
            }
            const opts = new Map<string, ts.Expression>();
            const args = clean.arguments ?? [];
            if (args.length > 1) throw this.refuse("PTS0002", clean, `new Physics${dim}D.${spec.tsName} takes at most one options object`);
            if (args.length === 1) {
                const obj = skipOuter(args[0]!);
                if (!ts.isObjectLiteralExpression(obj)) throw this.refuse("PTS0002", obj, "collider options must be an object literal");
                for (const p of obj.properties) {
                    if ((!ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) || !ts.isIdentifier(p.name)) {
                        throw this.refuse("PTS0002", p, "collider options must be named properties");
                    }
                    opts.set(p.name.text, ts.isPropertyAssignment(p) ? p.initializer : p.name);
                }
            }
            return { purrType: spec.purr, code: componentValue(this.renderPhysicsComponent(dim, spec.tsName, spec.purr, opts)) };
        }
        const v = this.expression(expr);
        if (v.type.k === "physicsComp" && v.type.dim === dim && allowed.includes(v.type.purr)) {
            return { purrType: v.type.purr, code: v.code };
        }
        throw this.refuse("PTS0002", expr, `Expected a Physics${dim}D collider: ${allowed.join(", ")}`);
    }

    private parseOptionsMap(expr: ts.Expression | undefined, who: string): Map<string, ts.Expression> {
        const map = new Map<string, ts.Expression>();
        if (!expr) return map;
        const obj = skipOuter(expr);
        if (!ts.isObjectLiteralExpression(obj)) {
            throw this.refuse("PTS0002", expr, `${who}'s options must be an object literal`);
        }
        for (const p of obj.properties) {
            if ((!ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) || !ts.isIdentifier(p.name)) {
                throw this.refuse("PTS0002", p, `${who}'s options must be named properties`);
            }
            map.set(p.name.text, ts.isPropertyAssignment(p) ? p.initializer : p.name);
        }
        return map;
    }

    /** Of every category unless it says: QueryFilter's own default is layer 1's, which misses a body whose mask leaves that out. */
    private queryFilterCode(opts: Map<string, ts.Expression>): string {
        const cat = opts.get("category");
        const mask = opts.get("mask");
        const parts = [`category = ${cat ? this.renderPhysicsOption(cat, INT, true) : "-1"}`];
        if (mask) parts.push(`mask = ${this.renderPhysicsOption(mask, INT, true)}`);
        return `${PACKAGE}QueryFilter { ${parts.join(", ")} }`;
    }

    private queryRewind(opts: Map<string, ts.Expression>): boolean {
        const rw = opts.get("rewind");
        if (!rw) return false;
        const inner = skipOuter(rw);
        if (inner.kind === ts.SyntaxKind.TrueKeyword) {
            this.needs.viewTime = true;
            return true;
        }
        if (inner.kind === ts.SyntaxKind.FalseKeyword) return false;
        throw this.refuse("PTS0002", rw, "rewind must be `true` or `false`");
    }

    /** `Physics3D.raycast / raycastAll / cast / castAll / sweep / sweepAll / overlap / inside` & `Physics2D.*` equivalents. */
    private physicsQuery(dim: PhysicsDim, name: string, node: ts.CallExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        this.needs.physics = Math.max(this.needs.physics, 1) as Access;
        const vecType = dim === 3 ? VEC3 : VEC2;
        const suffix = `${dim}D`;
        switch (name) {
        case "raycast":
        case "raycastAll": {
            const [from, to, optExpr] = this.args(node, [2, 3]);
            const opts = this.parseOptionsMap(optExpr, `Physics${suffix}.${name}`);
            const rewind = this.queryRewind(opts);
            const ignore = this.ignoreBodyCode(opts.get("ignore"));
            const includeSensors = opts.has("includeSensors") ? this.typed(opts.get("includeSensors")!, BOOL) : "false";
            const filter = this.queryFilterCode(opts);
            const fn = `${rewind ? "purrRewind" : "purr"}${name === "raycast" ? "Raycast" : "RaycastAll"}${suffix}`;
            this.support.add(fn);
            const head = rewind ? "purrPhysics, purrViewTime" : "purrPhysics";
            return {
                code: `${fn}(${head}, ${this.typed(from!, vecType)}, ${this.typed(to!, vecType)}, ${ignore}, ${includeSensors}, ${filter})`,
                type: name === "raycast" ? { k: "rayHit", dim } : { k: "list", of: { k: "rayHit", dim } },
            };
        }
        case "cast":
        case "castAll": {
            const [shapeExpr, from, to, optExpr] = this.args(node, [3, 4]);
            const allowed = dim === 3 ? ["Box", "Sphere", "Capsule"] : ["Box", "Circle", "Capsule", "Polygon", "Segment"];
            const shape = this.physicsShapeArg(dim, shapeExpr!, allowed);
            const opts = this.parseOptionsMap(optExpr, `Physics${suffix}.${name}`);
            const rewind = this.queryRewind(opts);
            const ignore = this.ignoreBodyCode(opts.get("ignore"));
            const includeSensors = opts.has("includeSensors") ? this.typed(opts.get("includeSensors")!, BOOL) : "false";
            const filter = this.queryFilterCode(opts);
            const fn = `${rewind ? "purrRewind" : "purr"}${name === "cast" ? "Cast" : "CastAll"}${shape.purrType}${suffix}`;
            this.support.add(fn);
            const head = rewind ? "purrPhysics, purrViewTime" : "purrPhysics";
            if (dim === 3) {
                const rot = opts.has("rotation") ? this.typed(opts.get("rotation")!, QUAT) : "quaternion.identity";
                if (name === "cast") {
                    const includeStart = opts.has("includeStart") ? this.typed(opts.get("includeStart")!, BOOL) : "true";
                    return {
                        code: `${fn}(${head}, ${shape.code}, ${this.typed(from!, VEC3)}, ${rot}, ${this.typed(to!, VEC3)}, ${ignore}, ${includeSensors}, ${includeStart}, ${filter})`,
                        type: { k: "rayHit", dim: 3 },
                    };
                }
                return {
                    code: `${fn}(${head}, ${shape.code}, ${this.typed(from!, VEC3)}, ${rot}, ${this.typed(to!, VEC3)}, ${ignore}, ${includeSensors}, ${filter})`,
                    type: { k: "list", of: { k: "rayHit", dim: 3 } },
                };
            }
            const angle = opts.has("angle") ? this.typed(opts.get("angle")!, FLOAT) : "0.0";
            const skin = opts.has("skin") ? this.typed(opts.get("skin")!, FLOAT) : "0.0";
            return {
                code: `${fn}(${head}, ${shape.code}, ${this.typed(from!, VEC2)}, ${angle}, ${this.typed(to!, VEC2)}, ${ignore}, ${includeSensors}, ${filter}, ${skin})`,
                type: name === "cast" ? { k: "rayHit", dim: 2 } : { k: "list", of: { k: "rayHit", dim: 2 } },
            };
        }
        case "sweep":
        case "sweepAll": {
            const [target, way, optExpr] = this.args(node, [2, 3]);
            const opts = this.parseOptionsMap(optExpr, `Physics${suffix}.${name}`);
            let body = this.ignoreBodyCode(target);
            const from = opts.get("from");
            if (from) {
                this.support.add(`purrBodyAt${suffix}`);
                body = `purrBodyAt${suffix}(${body}, ${this.typed(from, vecType)})`;
            }
            const turn = opts.get(dim === 3 ? "rotation" : "angle");
            if (turn) {
                this.support.add(`purrBodyTurned${suffix}`);
                body = `purrBodyTurned${suffix}(${body}, ${this.typed(turn, dim === 3 ? QUAT : FLOAT)})`;
            }
            const by = opts.has("category") || opts.has("mask") ? `, ${this.queryFilterCode(opts)}` : ""; // Its shapes' own layers, where none is said
            const flag = (option: string): string => opts.has(option) ? this.typed(opts.get(option)!, BOOL) : "false";
            const fn = `purr${name === "sweep" ? "Sweep" : "SweepAll"}${by ? "By" : ""}${suffix}`;
            this.support.add(fn);
            return {
                code: `${fn}(purrPhysics, ${body}, ${this.typed(way!, vecType)}${by}, ${flag("includeSensors")}, ${flag("includeStart")})`,
                type: name === "sweep" ? { k: "rayHit", dim } : { k: "list", of: { k: "rayHit", dim } },
            };
        }
        case "overlap": {
            const [shapeExpr, at, optExpr] = this.args(node, [2, 3]);
            const allowed = dim === 3 ? ["Box", "Sphere", "Capsule"] : ["Box", "Circle", "Capsule", "Polygon"];
            const shape = this.physicsShapeArg(dim, shapeExpr!, allowed);
            const opts = this.parseOptionsMap(optExpr, `Physics${suffix}.overlap`);
            const rewind = this.queryRewind(opts);
            const includeSensors = opts.has("includeSensors") ? this.typed(opts.get("includeSensors")!, BOOL) : "false";
            const filter = this.queryFilterCode(opts);
            const fn = `${rewind ? "purrRewindOverlap" : "purrOverlap"}${shape.purrType}${suffix}`;
            this.support.add(fn);
            const head = rewind ? "purrPhysics, purrViewTime" : "purrPhysics";
            const orient = dim === 3
                ? (opts.has("rotation") ? this.typed(opts.get("rotation")!, QUAT) : "quaternion.identity")
                : (opts.has("angle") ? this.typed(opts.get("angle")!, FLOAT) : "0.0");
            return {
                code: `${fn}(${head}, ${shape.code}, ${this.typed(at!, vecType)}, ${orient}, ${includeSensors}, ${filter})`,
                type: { k: "list", of: { k: "entity", of: null } },
            };
        }
        case "overlapPoint": {
            if (dim !== 2) throw this.refuse("PTS0002", node, "overlapPoint only exists on Physics2D");
            const [at, optExpr] = this.args(node, [1, 2]);
            const opts = this.parseOptionsMap(optExpr, "Physics2D.overlapPoint");
            const rewind = this.queryRewind(opts);
            const includeSensors = opts.has("includeSensors") ? this.typed(opts.get("includeSensors")!, BOOL) : "false";
            const filter = this.queryFilterCode(opts);
            const fn = rewind ? "purrRewindOverlapPoint2D" : "purrOverlapPoint2D";
            this.support.add(fn);
            const head = rewind ? "purrPhysics, purrViewTime" : "purrPhysics";
            return {
                code: `${fn}(${head}, ${this.typed(at!, VEC2)}, ${includeSensors}, ${filter})`,
                type: { k: "list", of: { k: "entity", of: null } },
            };
        }
        case "inside": {
            const [sensor] = this.args(node, 1);
            this.support.add("purrInside");
            return {
                code: `purrInside(purrPhysics, ${this.entityTargetCode(sensor!)})`,
                type: { k: "list", of: { k: "entity", of: null } },
            };
        }
        default:
            throw this.refuse("PTS0002", node, `Physics${suffix}.${name} isn't supported in simulated code`);
        }
    }

    /** `Physics3D.distanceJoint(a, b, opts?)` -> `Spawn(${PACKAGE}Joint { a = ..., b = ..., ... }, DistanceJoint { ... })`. */
    private physicsJoint(dim: PhysicsDim, name: string, node: ts.CallExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        const spec = jointSpec(dim, name)!;
        const common = jointCommonFields(dim);
        const [aExpr, bExpr, optExpr] = this.args(node, [2, 3]);
        const jointFields = [`a = ${this.entityTargetCode(aExpr!)}`, `b = ${this.entityTargetCode(bExpr!)}`];
        const specificFields: string[] = [];
        const measuredFields: string[] = [];
        const opts = this.parseOptionsMap(optExpr, `Physics${dim}D.${name}`);
        for (const [k, expr] of opts) {
            if (k in common) {
                jointFields.push(`${k} = ${this.typed(expr, common[k]!)}`);
            } else if (k in spec.fields) {
                specificFields.push(`${k} = ${this.typed(expr, spec.fields[k]!)}`);
            } else if (dim === 3 && (k === "breakForce" || k === "breakTorque")) {
                // 0 is a joint that never breaks (JointOptions), where the package's own 0 breaks at once
                const always = this.constNumber(expr);
                const force = this.typed(expr, FLOAT);
                if (always !== null && always > 0) measuredFields.push(`${k} = ${force}`);
                else if (always === null) {
                    this.support.add("purrBreaksPast");
                    measuredFields.push(`${k} = purrBreaksPast(${force})`);
                }
            } else {
                throw this.refuse("PTS0002", expr, `Physics${dim}D.${name} has no option ${k}`);
            }
        }
        if (opts.has("hertz") && "enableSpring" in spec.fields && !opts.has("enableSpring")) {
            specificFields.push("enableSpring = true");
        }
        if (this.ctx.pixels && dim === 2) pixelsDefaults(spec.purr, specificFields);
        const specific = specificFields.length ? `${PACKAGE}${spec.purr} { ${specificFields.join(", ")} }` : PACKAGE + spec.purr;
        const measured = measuredFields.length ? `, Measured { ${measuredFields.join(", ")} }` : "";
        return { code: `Spawn(${PACKAGE}Joint { ${jointFields.join(", ")} }, ${specific}${measured})`, type: { k: "entity", of: null } };
    }

    /** Compiles the extra compound / tilemap `Part` spawns for a `defineEntity`, used by `Writer.attachPartsFunction`. */
    compileEntityParts(ent: SimEntity): { params: string[]; lines: string[] } {
        const bodySlot = ent.slots.find((s): s is Extract<SimEntitySlot, { kind: "physics" }> => s.kind === "physics" && s.tsName === "Body");
        let filterStr = "";
        if (bodySlot) {
            const spec = physicsComponentSpec(bodySlot.dim, "Body")!;
            const filterFields: string[] = [];
            for (const [k, expr] of bodySlot.options) {
                const f = spec.fields[k];
                if (f?.target === "filter") filterFields.push(`${f.purr} = ${this.renderPhysicsField(expr, f)}`);
            }
            if (filterFields.length) filterStr = `, ${PACKAGE}CollisionFilter { ${filterFields.join(", ")} }`;
            else if (this.classes.usesLayers) filterStr = `, ${PACKAGE}CollisionFilter`;
            if (this.classes.setsLayers) filterStr += `, ${PACKAGE}FiltersAsBody`;
        }
        const filters = filterStr ? filterStr.slice(2).split(/, (?=\w*(?:CollisionFilter|FiltersAsBody)\b)/) : [];
        const params: string[] = [];
        const lines: string[] = [];
        let tilemaps = 0;
        for (const slot of ent.slots) {
            if (slot.kind !== "physics" || slot.tsName === "Body" || slot.tsName === "CharacterController") continue;
            if (slot.tsName === "TilemapCollider") {
                // One collider to whatever meets it, by one entity: what the code's name for it is, the first of its shapes, or the
                // entity's own (PieceOf)
                let of = "owner";
                if (slot.part?.kept) {
                    of = purrLocal(slot.key, this.classes.all);
                    params.push(`Entity<${PACKAGE}${slot.purr}> ${of}`);
                    lines.push(`${of}.Add(${PACKAGE}Part { of = owner });`);
                    if (this.classes.digs) { // Its shapes are the match's to make, of its cells (dugMaker)
                        for (const comp of filters) lines.push(`${of}.Add(${comp});`);
                        continue;
                    }
                }
                const { boxes, chains } = this.tilemapShapes(ent, slot);
                const shapes = [...boxes, ...chains];
                if (slot.part && !slot.part.kept && shapes.length > 1) {
                    of = `purrTiles${++tilemaps}`;
                    lines.push(`var ${of} = Spawn(${PACKAGE}Part { of = owner }, ${shapes.shift()}${filterStr});`);
                } else if (!slot.part && boxes.length) shapes.shift();
                const tile = slot.part?.kept ? `, PurrTile { of = ${of} }` : "";
                const piece = slot.part && of === "owner" ? "" : `, ${PACKAGE}PieceOf { collider = ${of} }`;
                for (const shape of shapes) lines.push(`Spawn(${PACKAGE}Part { of = owner }, ${shape}${tile}${piece}${filterStr});`);
                continue;
            }
            if (!slot.part) continue;
            if (slot.part.kept) {
                const part = purrLocal(slot.key, this.classes.all);
                params.push(`Entity<${isWheel(slot) ? WHEEL_COMPONENT : PACKAGE + slot.purr}> ${part}`);
                lines.push(`${part}.Add(${PACKAGE}Part { of = owner });`);
                if (isWheel(slot)) {
                    if (this.classes.setsLayers) lines.push(`${part}.Add(${PACKAGE}FiltersAsBody);`);
                } else for (const comp of filters) lines.push(`${part}.Add(${comp});`);
            } else {
                const comp = this.renderPhysicsComponent(slot.dim, slot.tsName, slot.purr, slot.options);
                lines.push(`Spawn(${PACKAGE}Part { of = owner }, ${comp}${filterStr});`);
            }
        }
        return { params, lines };
    }

    /**
     * A call of a function: a method on this entity (the body the class the code is compiled for runs), through
     * `super`, or a static one. Handed what it reaches, as this code names it.
     */
    private helperCall(variant: Variant, node: ts.CallExpression, how: "this" | "super" | "static", awaited = false): Value {
        const method = variant.method;
        if (method.kind === "viewCall") {
            if (how === "super") {
                throw this.refuse("PTS0007", node, `super.${method.name}() can't be sent: a @viewCall plays the object's own ${method.name}. ` +
                    `Call this.${method.name}(...), and call super.${method.name}(...) inside the override.`);
            }
            return this.viewCallSend(method, node, how === "static" ? "default" : this.self());
        }
        if (how !== "super" || (method.kind !== "simulate" && method.kind !== "on")) this.unmarked(method, node);
        if (this.worker && method.isAsync) {
            throw this.workerCant(node, `call ${method.name}, which is async`, "Call a method that isn't async.", "runs to its end without waiting");
        }
        if (method.isAsync && !awaited && this.statementCall !== node) {
            throw this.refuse("PTS0002", node, `${method.name} is async. Use await ${node.getText()}, or call it on its own line to run it in the background.`);
        }
        if (method.isAbstract) {
            throw this.refuse("PTS0002", node, this.runsFor.isAbstract
                ? `${this.method.name} can't ${does(method).replace(" ", " abstract ")} here. ${doIt(method)} from @simulate or @on(...) in each subclass.`
                : `Implement ${method.owner.name}.${method.name} in ${this.runsFor.name}.`);
        }
        const given = this.args(node, [leastGiven(method.params), method.params.length]);
        const args = handsOf(this.tree, method).flatMap(({ type, of: p }, i) => {
            const a = given[i];
            if (!a) return [zeroOf(type)];
            if (!p?.component || p.type.k === "wheel") return [this.handed(a, type, this.ctx.helpers.bodiesOf(method), i)];
            // super.drive(body): a component of this entity's, which the method above is given as this one is
            const id = skipOuter(a);
            const local = ts.isIdentifier(id) ? this.find(id.text) : undefined;
            if (!local?.componentParam || !sameType(local.type, p.type) || !local.componentParam.part !== !p.part) {
                const type = p.node.type?.getText() ?? spoken(p.type);
                throw this.refuse("PTS0002", a, `super.${method.name}() runs on this entity, so its ${p.name} is this entity's too. ` +
                    `Ask for it in ${this.method.name}(${p.name}: ${type}) and pass that.`);
            }
            if (p.handed) this.needs.param(local.componentParam.tsName, 2);
            // A collider that is a part goes as its own entity
            return p.part ? [this.expression(a).part ?? local.purr] : [];
        });
        this.ctx.use(variant);
        // A line of this.wear(1) is right for the classes whose wear changes something: purr isn't asked about this one's
        const unused = how === "this" && this.statementCall === node && !method.isAsync && method.returns.k !== "void"
            && "any" in this.tree.dispatch(this.owner, method.name);
        return { code: `${unused ? "_ = " : ""}${variant.purr}(${args.join(", ")})`, type: method.returns, ...(isSaidWhole(method.node.type) ? { rounded: true } : {}) };
    }

    /** `super.tick()`: the body above, compiled for the class this code runs for (`Unit_tick_Harvester_base`). */
    private superCall(name: string, node: ts.CallExpression, awaited = false): Value {
        const above = this.owner.base;
        const target = above ? this.tree.method(name, above, this.method.isStatic) : undefined;
        if (!target) {
            throw this.refuse("PTS0002", node, above
                ? `${above.name} has no method ${name} for super.${name}() to call`
                : `${this.owner.name} extends Simulated directly, so super.${name}() has nothing to call`);
        }
        if (target.isStatic) return this.helperCall(this.tree.variant(target, target.owner, "function"), node, "static", awaited);
        const form = target.kind === "simulate" || target.kind === "on" ? "base" : "function";
        return this.helperCall(this.tree.variant(target, this.runsFor, form), node, "super", awaited);
    }

    private meshColliderCall(name: string, node: ts.CallExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        this.classes.usePhysics(3, node);
        if (name === "set") {
            const args = this.args(node, [2, 3]);
            const target = this.entityExpr(args[0]!);
            if (args.length === 2) {
                const mesh = this.typed(args[1]!, GEO_MESH);
                return { code: `${target}.Add(Box3D.MeshCollider { vertices = ${mesh}.vertices, indices = ${mesh}.indices })`, type: VOID };
            }
            const verts = this.typed(args[1]!, { k: "list", of: VEC3 });
            const indices = this.typed(args[2]!, { k: "list", of: INT });
            return { code: `${target}.Add(Box3D.MeshCollider { vertices = ${verts}, indices = ${indices} })`, type: VOID };
        }
        if (name === "clear") {
            const [arg] = this.args(node, 1);
            return { code: `${this.entityExpr(arg!)}.Remove(Box3D.MeshCollider)`, type: VOID };
        }
        throw this.refuse("PTS0002", node, `PurrMeshCollider has no ${name}. Use set(...) or clear(...).`);
    }

    private chunksCall(name: string, node: ts.CallExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        if (name === "chunkAt") {
            const [pos, size] = this.args(node, 2);
            return { code: `Chunks.ChunkAt(${this.typed(pos!, VEC3)}, ${this.typed(size!, FLOAT)})`, type: INT3 };
        }
        if (name === "setViewer") {
            const args = this.args(node, [2, 4]);
            const target = this.entityExpr(args[0]!);
            const parts = [`player = ${this.typed(args[1]!, PLAYER)}`];
            if (args.length >= 3) parts.push(`radius = ${this.typed(args[2]!, INT3)}`);
            if (args.length >= 4) parts.push(`dimension = ${this.typed(args[3]!, INT)}`);
            return { code: `${target}.Add(Chunks.Viewer { ${parts.join(", ")} })`, type: VOID };
        }
        if (name === "removeViewer") {
            const [arg] = this.args(node, 1);
            return { code: `${this.entityExpr(arg!)}.Remove(Chunks.Viewer)`, type: VOID };
        }
        if (name === "attach") {
            const [target, chunk] = this.args(node, 2);
            return { code: `${this.entityExpr(target!)}.Add(Visibility { group = ${this.typed(chunk!, CHUNK)}.group })`, type: VOID };
        }
        throw this.refuse("PTS0002", node, `Chunks has no ${name}. Use chunkAt, setViewer, removeViewer or attach.`);
    }

    private audienceStaticCall(name: string, node: ts.CallExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        if (name === "only") {
            const [player] = this.args(node, 1);
            return { code: `Audience.Only(${this.typed(player!, PLAYER)})`, type: AUDIENCE };
        }
        if (name === "from") {
            const [players] = this.args(node, 1);
            return { code: `Audience.From(${this.typed(players!, { k: "list", of: PLAYER })})`, type: AUDIENCE };
        }
        throw this.refuse("PTS0002", node, `Audience has no static ${name}. Use only(player) or from(players).`);
    }

    private audienceMethod(value: Value, name: string, node: ts.CallExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        const [player] = this.args(node, 1);
        const p = this.typed(player!, PLAYER);
        if (name === "add") return { code: `${value.code}.Add(${p})`, type: VOID };
        if (name === "remove") return { code: `${value.code}.Remove(${p})`, type: VOID };
        if (name === "contains") return { code: `${value.code}.Contains(${p})`, type: BOOL };
        throw this.refuse("PTS0002", node, `Audience has no ${name}. Use add, remove or contains.`);
    }

    private visibilityCall(name: string, node: ts.CallExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        if (name === "createGroup") {
            const [aud] = this.args(node, 1);
            return { code: `Visibility.CreateGroup(${this.typed(aud!, AUDIENCE)})`, type: VISIBILITY_GROUP };
        }
        if (name === "set") {
            const [group, aud] = this.args(node, 2);
            return { code: `Visibility.Set(${this.typed(group!, VISIBILITY_GROUP)}, ${this.typed(aud!, AUDIENCE)})`, type: VOID };
        }
        if (name === "destroyGroup") {
            const [group] = this.args(node, 1);
            return { code: `Visibility.DestroyGroup(${this.typed(group!, VISIBILITY_GROUP)})`, type: VOID };
        }
        if (name === "setGroup") {
            const [target, group] = this.args(node, 2);
            this.needs.world = 2;
            this.support.add("purrVisSetGroup");
            return { code: `purrVisSetGroup(purrWorld, ${this.entityExpr(target!)}, ${this.typed(group!, VISIBILITY_GROUP)})`, type: VOID };
        }
        if (name === "setComponent") {
            const [target, compArg, audOrGroup] = this.args(node, 3);
            const cls = this.classAt(skipOuter(compArg!));
            if (!cls) {
                throw this.refuse("PTS0002", compArg!, "Visibility.setComponent needs a Simulated class second: Visibility.setComponent(this, SecretState, Audience.only(this.ownerId))");
            }
            const val = this.expression(audOrGroup!);
            if (val.type.k !== "audience" && val.type.k !== "visibilityGroup") {
                throw this.refuse("PTS0001", audOrGroup!, `Visibility.setComponent needs an Audience or VisibilityGroup, and this is ${spoken(val.type)}`);
            }
            const purrArgType = val.type.k === "audience" ? "Audience" : "VisibilityGroup";
            const suffix = val.type.k === "audience" ? "Aud" : "Grp";
            const fn = `purrVisSetComp_${cls.name}_${suffix}`;
            this.needs.world = 2;
            if (!this.customSupport.has(fn)) {
                this.customSupport.set(fn, [
                    `void ${fn}(mut World world, Entity e, ${purrArgType} val)`,
                    "{",
                    "    Expected(e);",
                    "    if (world.Has<Visibility>(e))",
                    "    {",
                    `        world.Edit<Visibility>(e, v) { v.Set<${cls.name}>(val); }`,
                    "    }",
                    "    else",
                    "    {",
                    "        mut Visibility v = default;",
                    `        v.Set<${cls.name}>(val);`,
                    `        e.PatchVisibility<${cls.name}>(v);`,
                    "    }",
                    "}",
                ]);
            }
            return { code: `${fn}(purrWorld, ${this.entityExpr(target!)}, ${val.code})`, type: VOID };
        }
        if (name === "resetComponent") {
            const [target, compArg] = this.args(node, 2);
            const cls = this.classAt(skipOuter(compArg!));
            if (!cls) {
                throw this.refuse("PTS0002", compArg!, "Visibility.resetComponent needs a Simulated class second: Visibility.resetComponent(this, SecretState)");
            }
            const fn = `purrVisResetComp_${cls.name}`;
            this.needs.world = 2;
            if (!this.customSupport.has(fn)) {
                this.customSupport.set(fn, [
                    `void ${fn}(mut World world, Entity e)`,
                    "{",
                    "    Expected(e);",
                    "    if (world.Has<Visibility>(e))",
                    "    {",
                    `        world.Edit<Visibility>(e, v) { v.Reset<${cls.name}>(); }`,
                    "    }",
                    "    else",
                    "    {",
                    `        e.PatchVisibility<${cls.name}>(Visibility);`,
                    "    }",
                    "}",
                ]);
            }
            return { code: `${fn}(purrWorld, ${this.entityExpr(target!)})`, type: VOID };
        }
        throw this.refuse("PTS0002", node, `Visibility has no ${name}. Use createGroup, set, destroyGroup, setGroup, setComponent or resetComponent.`);
    }

    /** `Navigation.setGround(this, mesh)`, `Navigation.setObstacle(this, { radius: 1 })`, `Navigation.setLinks(this, links)`, and what's asked of the ground every object was given: findPath, nearest and raycast. */
    private groundCall(name: string, node: ts.CallExpression, callee: ts.PropertyAccessExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        if (!["setGround", "setObstacle", "removeObstacle", "setLinks", "findPath", "nearest", "raycast"].includes(name)) {
            throw this.refuse("PTS0002", callee.name, `Navigation has no ${name}. Use setGround, setObstacle, removeObstacle, setLinks, findPath, nearest or raycast.`);
        }
        if (this.worker) {
            throw this.workerCant(node, `use Navigation.${name}, which is the match's`, /^(?:set|remove)/.test(name) ? "Call it in a @simulate or @command method."
                : "Pass it a Navigation.NavMesh, and ask that.");
        }
        if (name === "setObstacle") {
            const [on, given] = this.args(node, 2);
            const flat = this.flatEntity(on!);
            if (flat) throw this.refuse("PTS0004", on!, `${flat} has a Physics2D.Body, and an obstacle is in the way on ground in 3D. Give it to an entity with no body, or a Physics3D.Body.`);
            this.classes.givesObstacles = true;
            this.classes.groundAsks.set(node, "Navigation.setObstacle puts it in nobody's way");
            return { code: `Navigation.SetObstacle(${this.entityExpr(on!)}, ${this.typed(given!, OBSTACLE_SETTINGS)})`, type: VOID };
        }
        if (name === "removeObstacle") {
            this.classes.removesObstacles.push(node);
            return { code: `${this.entityExpr(this.args(node, 1)[0]!)}.Remove(${NAV_PARTS.obstacle.component})`, type: VOID };
        }
        if (name === "setLinks") {
            const [on, given] = this.args(node, 2), list = skipOuter(given!);
            const flat = this.flatEntity(on!);
            if (flat) throw this.refuse("PTS0004", on!, `${flat} has a Physics2D.Body, and a link leads over ground in 3D. Give it to an entity with no body, or a Physics3D.Body.`);
            if (ts.isObjectLiteralExpression(list) || this.newNav(list)) {
                throw this.refuse("PTS0002", given!, `Navigation.setLinks takes a list of them, however many there are: Navigation.setLinks(${on!.getText()}, [${given!.getText()}])`);
            }
            if (ts.isArrayLiteralExpression(list) && !list.elements.length) this.classes.removesLinks.push(node);
            else {
                this.classes.givesLinks = true;
                this.classes.groundAsks.set(node, "Navigation.setLinks leads nowhere");
            }
            return { code: `Navigation.SetLinks(${this.entityExpr(on!)}, ${this.typed(given!, { k: "list", of: LINK_SETTINGS })})`, type: VOID };
        }
        if (name === "setGround") {
            const [on, mesh, radius, step] = this.args(node, [2, 4]);
            this.classes.laysGround = true;
            const flat = this.flatEntity(on!);
            if (flat) throw this.refuse("PTS0004", on!, `${flat} has a Physics2D.Body, and ground is in 3D. Give it to an entity with no body, or a Physics3D.Body.`);
            const wide = radius && this.constNumber(radius);
            if (radius && typeof wide === "number" && wide < 0) throw this.refuse("PTS0002", radius, `The radius of those who walk the ground can't be below 0, and this is ${wide}. Use 0.5 for most, or leave it out.`);
            const high = step && this.constNumber(step);
            if (step && typeof high === "number" && high < 0) throw this.refuse("PTS0002", step, `How high those who walk the ground step up can't be below 0, and this is ${high}. Use 0.4 for most, or leave it out.`);
            return { code: `Navigation.SetGround(${this.entityExpr(on!)}, ${this.typed(mesh!, NAV_MESH)}${radius ? `, false, ${this.typed(radius, FLOAT)}` : ""}${step ? `, 2.0, ${this.typed(step, FLOAT)}` : ""})`, type: VOID };
        }
        this.classes.groundAsks.set(node, `Navigation.${name} finds nothing`);
        const args = this.args(node, name === "nearest" ? [1, 2] : [2, 3]), points = name === "nearest" ? 1 : 2;
        const mask = args.length > points ? this.typed(args[points]!, INT) : "-1";
        const given = [...args.slice(0, points).map(a => this.typed(a, VEC3)), mask].join(", ");
        if (name === "nearest") {
            this.support.add("purrGroundNearest");
            return { code: `purrGroundNearest(${given})`, type: NAV_GROUND };
        }
        if (name === "findPath") {
            this.support.add("PurrNavPath").add("purrGroundPath");
            return { code: `purrGroundPath(${given})`, type: NAV_PATH };
        }
        this.support.add("PurrNavHit").add("purrGroundRaycast");
        return { code: `purrGroundRaycast(${given})`, type: NAV_HIT };
    }

    /** The class or the defined entity `node` is, where a 2D body has its place; null for any other. */
    private flatEntity(node: ts.Expression): string | null {
        if (node.kind === ts.SyntaxKind.ThisKeyword) return this.classes.bodyDimFor(this.owner) === 2 ? this.owner.name : null;
        const defined = this.tryDefinedExpr(node);
        if (defined) return defined.ent.hasBody && defined.ent.physics === 2 ? defined.ent.name : null;
        const cls = this.classes.classOf(this.checker.getNonNullableType(this.checker.getTypeAtLocation(node)).getSymbol());
        return cls && this.classes.bodyDimFor(cls) === 2 ? cls.name : null;
    }

    private navMeshMethod(value: Value, name: string, node: ts.CallExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        const r = value.code;
        switch (name) {
        case "triangleCount":
            this.args(node, 0);
            return { code: `${r}.TriangleCount()`, type: INT };
        case "build":
            this.args(node, 0);
            return { code: `${r}.Build()`, type: BOOL };
        case "nearest": {
            const args = this.args(node, [1, 2]);
            const pt = this.typed(args[0]!, VEC3);
            const mask = args.length === 2 ? this.typed(args[1]!, INT) : "-1";
            this.support.add("purrNavNearest");
            return { code: `purrNavNearest(${r}, ${pt}, ${mask})`, type: NAV_NEAREST };
        }
        case "findPath": {
            const args = this.args(node, [2, 3]);
            const from = this.typed(args[0]!, VEC3);
            const to = this.typed(args[1]!, VEC3);
            const mask = args.length === 3 ? this.typed(args[2]!, INT) : "-1";
            this.support.add("PurrNavPath").add("purrNavFindPath");
            return { code: `purrNavFindPath(${r}, ${from}, ${to}, ${mask})`, type: NAV_PATH };
        }
        case "raycast": {
            const args = this.args(node, [2, 3]);
            const from = this.typed(args[0]!, VEC3);
            const to = this.typed(args[1]!, VEC3);
            const mask = args.length === 3 ? this.typed(args[2]!, INT) : "-1";
            this.support.add("PurrNavHit").add("purrNavRaycast");
            return { code: `purrNavRaycast(${r}, ${from}, ${to}, ${mask})`, type: NAV_HIT };
        }
        }
        throw this.refuse("PTS0002", node, `Navigation.NavMesh has no ${name}. Use triangleCount, build, nearest, findPath or raycast.`);
    }

    /** The name an argument is of: a literal, or PurrAnimator.stringToHash's of one, also kept in a const. Null where only the game knows. */
    private animName(expr: ts.Expression): string | null {
        while (ts.isParenthesizedExpression(expr) || ts.isAsExpression(expr) || ts.isSatisfiesExpression(expr)) expr = expr.expression;
        const lit = textOf(expr);
        if (lit !== null) return lit;
        if (ts.isCallExpression(expr)) {
            const callee = expr.expression;
            return ts.isPropertyAccessExpression(callee) && callee.name.text === "stringToHash" && expr.arguments.length === 1
                && ownName(this.checker, this.checker.getSymbolAtLocation(callee.expression)) === "PurrAnimator" ? textOf(expr.arguments[0]!) : null;
        }
        if (!ts.isIdentifier(expr) && !ts.isPropertyAccessExpression(expr)) return null;
        let symbol = this.checker.getSymbolAtLocation(expr);
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        const kept = symbol?.valueDeclaration;
        const fixed = kept && (ts.isVariableDeclaration(kept) && (ts.getCombinedNodeFlags(kept) & ts.NodeFlags.Const) !== 0
            || ts.isPropertyDeclaration(kept) && (ts.getCombinedModifierFlags(kept) & ts.ModifierFlags.Readonly) !== 0);
        const value = fixed ? (kept as ts.VariableDeclaration | ts.PropertyDeclaration).initializer : undefined;
        return value ? this.animName(value) : null;
    }

    /** Has purr check a name against the controllers of the entities this class is on. */
    private animUses(kind: AnimatorUse["kind"], expr: ts.Expression, type: AnimatorUse["type"] = "", layer?: ts.Expression): void {
        const name = this.animName(expr);
        if (name === null) return;
        const at = layer && ts.isNumericLiteral(layer) ? Number(layer.text) : -1;
        const cls = this.method.params.some(p => p.component === "animator") ? this.owner.name : "";
        this.classes.animatorUses.set(JSON.stringify([cls, kind, name, type, at, expr.getSourceFile().fileName, expr.pos]),
                                      { class: cls, kind, name, type, layer: at, node: expr });
    }

    private animParamCode(a: string, expr: ts.Expression, type: AnimatorUse["type"]): string {
        this.animUses("parameter", expr, type);
        const lit = textOf(expr);
        if (lit !== null) return `Animator.ParameterOfHash(${a}.controller, ${intText(animatorHash(lit))})`;
        const v = this.expression(expr);
        if (v.type.k === "int") return `Animator.ParameterOfHash(${a}.controller, ${v.code})`;
        if (v.type.k === "text") return `Animator.ParameterIndex(${a}.controller, ${v.code})`;
        throw this.refuse("PTS0001", expr, `A PurrAnimator parameter needs a string or i32 hash, and this is ${spoken(v.type)}`);
    }

    private animStateCode(a: string, expr: ts.Expression, layerCode: string): string {
        const lit = textOf(expr);
        if (lit !== null) return `Animator.StateOfHash(${a}.controller, ${intText(animatorHash(lit))}, ${layerCode})`;
        const v = this.expression(expr);
        if (v.type.k === "int") return `Animator.StateOfHash(${a}.controller, ${v.code}, ${layerCode})`;
        if (v.type.k === "text") return `Animator.StateIndex(${a}.controller, ${v.code}, ${layerCode})`;
        throw this.refuse("PTS0001", expr, `A PurrAnimator state needs a string or i32 hash, and this is ${spoken(v.type)}`);
    }

    private animatorMethod(a: string, tsName: string, name: string, node: ts.CallExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        this.classes.usesAnimator = true;
        switch (name) {
        case "setTrigger": {
            const [p] = this.args(node, 1);
            this.needs.param(tsName, 2);
            return { code: `Animator.SetValue(${a}, ${this.animParamCode(a, p!, "Trigger")}, 1.0)`, type: VOID };
        }
        case "resetTrigger": {
            const [p] = this.args(node, 1);
            this.needs.param(tsName, 2);
            return { code: `Animator.SetValue(${a}, ${this.animParamCode(a, p!, "Trigger")}, 0.0)`, type: VOID };
        }
        case "setFloat": {
            const args = this.args(node, [2, 4]);
            if (args.length === 3) throw this.refuse("PTS0002", node, "PurrAnimator.setFloat takes (param, value) or (param, value, dampTime, deltaTime)");
            this.needs.param(tsName, 2);
            const p = this.animParamCode(a, args[0]!, "Float");
            const v = this.typed(args[1]!, FLOAT);
            if (args.length === 4) {
                return { code: `Animator.SetValue(${a}, ${p}, ${v}, ${this.typed(args[2]!, FLOAT)}, ${this.typed(args[3]!, FLOAT)})`, type: VOID };
            }
            return { code: `Animator.SetValue(${a}, ${p}, ${v})`, type: VOID };
        }
        case "setBool": {
            const [p, v] = this.args(node, 2);
            this.needs.param(tsName, 2);
            return { code: `Animator.SetValue(${a}, ${this.animParamCode(a, p!, "Bool")}, (${this.typed(v!, BOOL)}) ? 1.0 : 0.0)`, type: VOID };
        }
        case "setInteger": {
            const [p, v] = this.args(node, 2);
            this.needs.param(tsName, 2);
            return { code: `Animator.SetValue(${a}, ${this.animParamCode(a, p!, "Int")}, float(${this.typed(v!, INT)}))`, type: VOID };
        }
        case "getFloat": {
            const [p] = this.args(node, 1);
            this.needs.param(tsName, 1);
            return { code: `Animator.Value(${a}, ${this.animParamCode(a, p!, "Float")})`, type: FLOAT };
        }
        case "getBool": {
            const [p] = this.args(node, 1);
            this.needs.param(tsName, 1);
            return { code: `(Animator.Value(${a}, ${this.animParamCode(a, p!, "Bool")}) != 0.0)`, type: BOOL };
        }
        case "getInteger": {
            const [p] = this.args(node, 1);
            this.needs.param(tsName, 1);
            return { code: `int(Animator.Value(${a}, ${this.animParamCode(a, p!, "Int")}))`, type: INT };
        }
        case "getCurrentStateInfo":
        case "getNextStateInfo": {
            const [layer] = this.args(node, [0, 1]);
            this.needs.param(tsName, 1);
            return { code: `Animator.Info(${a}, ${layer ? this.typed(layer, INT) : "0"}, ${name === "getNextStateInfo"})`, type: ANIM_STATE_INFO };
        }
        case "getTransitionInfo": {
            const [layer] = this.args(node, [0, 1]);
            this.needs.param(tsName, 1);
            return { code: `Animator.Transitioning(${a}, ${layer ? this.typed(layer, INT) : "0"})`, type: ANIM_TRANSITION_INFO };
        }
        case "isInTransition": {
            const [layer] = this.args(node, [0, 1]);
            this.needs.param(tsName, 1);
            return { code: `Animator.InTransition(${a}, ${layer ? this.typed(layer, INT) : "0"})`, type: BOOL };
        }
        case "getLayerWeight": {
            const [layer] = this.args(node, 1);
            this.needs.param(tsName, 1);
            return { code: `Animator.LayerWeight(${a}, ${this.typed(layer!, INT)})`, type: FLOAT };
        }
        case "setLayerWeight": {
            const [layer, weight] = this.args(node, 2);
            this.needs.param(tsName, 2);
            return { code: `Animator.SetLayerWeight(${a}, ${this.typed(layer!, INT)}, ${this.typed(weight!, FLOAT)})`, type: VOID };
        }
        case "getLayerIndex": {
            const [layerName] = this.args(node, 1);
            this.needs.param(tsName, 1);
            this.animUses("layer", layerName!);
            return { code: `Animator.LayerIndex(${a}.controller, ${this.typed(layerName!, TEXT)})`, type: INT };
        }
        case "hasState": {
            const [layer, st] = this.args(node, 2);
            this.needs.param(tsName, 1);
            const lCode = this.typed(layer!, INT);
            return { code: `(${this.animStateCode(a, st!, lCode)} >= 0)`, type: BOOL };
        }
        case "play": {
            const [st, layer, nt] = this.args(node, [1, 3]);
            this.needs.param(tsName, 2);
            const lCode = layer ? this.typed(layer, INT) : "-1";
            const ntCode = nt ? this.typed(nt, FLOAT) : "(0.0 / 0.0)";
            this.animUses("state", st!, "", layer);
            return { code: `Animator.Play(${a}, ${this.animStateCode(a, st!, lCode)}, ${lCode}, ${ntCode})`, type: VOID };
        }
        case "crossFade":
        case "crossFadeInFixedTime": {
            const [st, dur, layer, off] = this.args(node, [2, 4]);
            this.needs.param(tsName, 2);
            const lCode = layer ? this.typed(layer, INT) : "-1";
            const offCode = off ? this.typed(off, FLOAT) : "(0.0 / 0.0)";
            this.animUses("state", st!, "", layer);
            return {
                code: `Animator.CrossFade(${a}, ${this.animStateCode(a, st!, lCode)}, ${this.typed(dur!, FLOAT)}, ${name === "crossFadeInFixedTime"}, ${lCode}, ${offCode})`,
                type: VOID,
            };
        }
        case "rebind": {
            this.args(node, 0);
            this.needs.param(tsName, 2);
            return { code: `Animator.Rebind(${a})`, type: VOID };
        }
        default:
            throw this.refuse("PTS0002", node, `PurrAnimator has no method ${name} in simulated code`);
        }
    }

    private animStateMethod(value: Value, name: string, node: ts.CallExpression): Value {
        this.classes.usesAnimator = true;
        if (name === "isName" || name === "isTag") {
            const [arg] = this.args(node, 1);
            const lit = textOf(arg!);
            if (lit === null) {
                throw this.refuse("PTS0002", arg!, `AnimatorStateInfo.${name} needs a string literal, like ${name}("Jab")`);
            }
            const h = intText(animatorHash(lit));
            if (name === "isName") {
                this.animUses("state", arg!);
                return { code: `(${value.code}.shortNameHash == ${h} || ${value.code}.fullPathHash == ${h})`, type: BOOL };
            }
            return { code: `(${value.code}.tagHash == ${h})`, type: BOOL };
        }
        throw this.refuse("PTS0002", node, `AnimatorStateInfo has no ${name}. Use isName or isTag.`);
    }

    private animTransitionMethod(value: Value, name: string, node: ts.CallExpression): Value {
        this.classes.usesAnimator = true;
        if (name === "isUserName") {
            const [arg] = this.args(node, 1);
            const lit = textOf(arg!);
            if (lit === null) {
                throw this.refuse("PTS0002", arg!, "AnimatorTransitionInfo.isUserName needs a string literal, like isUserName(\"Dodge\")");
            }
            return { code: `(${value.code}.nameHash == ${intText(animatorHash(lit))})`, type: BOOL };
        }
        throw this.refuse("PTS0002", node, `AnimatorTransitionInfo has no ${name}. Use isUserName.`);
    }

    private entityExpr(node: ts.Expression): string {
        if (node.kind === ts.SyntaxKind.ThisKeyword && !this.method.isStatic && !this.plain) return this.self();
        const v = this.expression(node);
        if (v.type.k === "entity" || v.type.k === "defined") return v.code;
        throw this.refuse("PTS0001", node, `Expected an entity, got ${spoken(v.type)}`);
    }

    private geoMeshMethod(value: Value, name: string, node: ts.CallExpression): Value {
        const r = value.code;
        switch (name) {
        case "clear": this.args(node, 0); return { code: `${r}.Clear()`, type: VOID };
        case "addBox": {
            const [c, s] = this.args(node, 2);
            return { code: `${r}.AddBox(${this.typed(c!, VEC3)}, ${this.typed(s!, VEC3)})`, type: VOID };
        }
        case "addGrid": {
            const args = this.args(node, [3, 5]);
            const first = this.expression(args[0]!);
            if (first.type.k === "vec3") {
                if (args.length < 4) throw this.refuse("PTS0002", node, "addGrid(center, size, cellsX, cellsZ[, heights]) takes 4 or 5 arguments");
                const sz = this.typed(args[1]!, VEC2);
                const cx = this.typed(args[2]!, INT), cz = this.typed(args[3]!, INT);
                const h = args.length === 5 && args[4]!.kind !== ts.SyntaxKind.NullKeyword
                    ? this.typed(args[4]!, { k: "list", of: FLOAT }) : "default";
                return { code: `${r}.AddGrid(${first.code}, ${sz}, int2(${cx}, ${cz}), ${h})`, type: VOID };
            }
            const cx = this.coerce(first, INT, args[0]!), cz = this.typed(args[1]!, INT), sz = this.typed(args[2]!, VEC2);
            const h = args.length === 4 && args[3]!.kind !== ts.SyntaxKind.NullKeyword
                ? this.typed(args[3]!, { k: "list", of: FLOAT }) : "default";
            return { code: `${r}.AddGrid(float3(0.0, 0.0, 0.0), ${sz}, int2(${cx}, ${cz}), ${h})`, type: VOID };
        }
        case "addSphere": {
            const [c, rad, segs, rings] = this.args(node, 4);
            return { code: `${r}.AddSphere(${this.typed(c!, VEC3)}, ${this.typed(rad!, FLOAT)}, ${this.typed(segs!, INT)}, ${this.typed(rings!, INT)})`, type: VOID };
        }
        case "addCylinder": {
            const [c, rad, h, segs] = this.args(node, 4);
            return { code: `${r}.AddCylinder(${this.typed(c!, VEC3)}, ${this.typed(rad!, FLOAT)}, ${this.typed(h!, FLOAT)}, ${this.typed(segs!, INT)})`, type: VOID };
        }
        case "append": {
            const [other] = this.args(node, 1);
            return { code: `${r}.Append(${this.typed(other!, GEO_MESH)})`, type: VOID };
        }
        case "weld": {
            const args = this.args(node, [0, 1]);
            const tol = args.length === 1 ? this.typed(args[0]!, FLOAT) : "0.0";
            return { code: `${r}.Weld(${tol})`, type: VOID };
        }
        case "recalculateNormals": this.args(node, 0); return { code: `${r}.RecalculateNormals()`, type: VOID };
        case "recalculateTangents": this.args(node, 0); return { code: `${r}.RecalculateTangents()`, type: VOID };
        case "transform": {
            const [off, rot, sc] = this.args(node, 3);
            return { code: `${r}.Transform(${this.typed(off!, VEC3)}, ${this.typed(rot!, QUAT)}, ${this.typed(sc!, VEC3)})`, type: VOID };
        }
        case "flipWinding": this.args(node, 0); return { code: `${r}.FlipWinding()`, type: VOID };
        case "triangleCount": this.args(node, 0); return { code: `${r}.TriangleCount()`, type: INT };
        case "getBounds": this.args(node, 0); return { code: `${r}.GetBounds()`, type: GEO_BOUNDS };
        case "valid": this.args(node, 0); return { code: `${r}.Valid()`, type: BOOL };
        }
        throw this.refuse("PTS0002", node, `Geometry.Mesh has no method ${name}`);
    }

    private geoBoundsMethod(value: Value, name: string, node: ts.CallExpression): Value {
        this.args(node, 0);
        if (name === "center") return { code: `${value.code}.Center()`, type: VEC3 };
        if (name === "extents") return { code: `${value.code}.Extents()`, type: VEC3 };
        throw this.refuse("PTS0002", node, `Geometry.Bounds has no method ${name}. Use center() or extents().`);
    }

    /** A behavior tree's run or reset on this entity. */
    private behaviorTreeCall(bt: SimBehaviorTree, name: string, node: ts.CallExpression): Value {
        if (name === "reset" && node.arguments.length === 1 && node.arguments[0]!.kind !== ts.SyntaxKind.ThisKeyword) {
            return this.resetOther(bt, node.arguments[0]!, node);
        }
        const place = this.formPlace(bt, name, node, "A tree runs for the entity whose method calls it.");
        if (name === "reset") return { code: `${place}.Reset()`, type: VOID };
        return { code: this.formRun(bt), type: BEHAVIOR_STATUS };
    }

    /** `Guard.tree.reset(other)`: that entity's place in the tree, through the World. */
    private resetOther(bt: SimBehaviorTree, arg: ts.Expression, node: ts.CallExpression): Value {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        const other = this.expression(arg);
        const cls = other.type.k === "entity" ? other.type.of ?? this.narrowedAny(arg) : null;
        if (!cls || (cls !== bt.owner && !this.tree.isUnder(cls, bt.owner))) {
            throw this.refuse("PTS0002", arg, `${bt.name}.reset takes a ${bt.owner.name}: the entity to start over from the tree's root`);
        }
        if (this.statementCall !== node) {
            throw this.refuse("PTS0002", node, `reset gives nothing back, so call it on its own line: ${node.getText()};`);
        }
        const edit = `purrEdit${++this.temps}`;
        this.needs.world = 2;
        this.edits.push(this.edit(bt.owner.name, this.cast(other.code, cls, bt.owner), edit));
        return { code: `${edit}.${bt.place}.Reset()`, type: VOID };
    }

    /**
     * Where this entity keeps its place in a tree: a field of the component of the class that declares it, so it takes
     * `this`, in that class's own methods. `another`: what to do about another entity's.
     */
    private formPlace(form: SimBehaviorTree, name: string, node: ts.CallExpression, another: string): string {
        if (this.isInput) throw this.refuse("PTS0002", node, "An input's sample can only read devices");
        const [arg] = this.args(node, 1);
        if (arg!.kind !== ts.SyntaxKind.ThisKeyword || this.method.isStatic) {
            throw this.refuse("PTS0002", arg!, `Call ${form.name}.${name}(this) from a method of ${form.owner.name}, with \`this\`. ${another}`);
        }
        // A method of a class under the form's: its own code isn't the form's class's (as C#'s refuses)
        if (this.method.owner !== form.owner) {
            throw this.refuse("PTS0002", node, `${form.name} is ${form.owner.name}'s: call ${form.owner.name}.${form.name}.${name}(this) in ` +
                `${form.owner.name}'s own methods, which run for ${this.method.owner.name} too.`);
        }
        this.need(form.owner, 2);
        // Where the tick runs apart for a class under it, its place is still in the form's class's component
        return `${this.componentName(form.owner)}.${form.place}`;
    }

    /** A call of its Run for the class this code runs for, and that each step it runs is written. */
    private formRun(form: SimBehaviorTree): string {
        const run = this.tree.treeRun(form, this.runsFor);
        form.runs.set(run.cls, run.purr);
        for (const leaf of form.leaves) this.ctx.use(this.tree.step(leaf, run.cls));
        return `${run.purr}()`;
    }

    /**
     * A call of a `@viewCall` method in simulated code: the send of its event, which carries the call's values (a
     * default where the call leaves one out) to the page's method, on `self`'s object.
     */
    private viewCallSend(method: SimMethod, node: ts.CallExpression, self: string): Value {
        const root = viewCallRoot(method);
        if (this.filter) throw this.filterCant({ node, does: `call ${node.expression.getText().replace(/\s+/g, "")}` });
        if (this.worker) {
            throw this.workerCant(node, `call the @viewCall ${method.name}, which the match sends`,
                `Return what it made, and call ${method.name} in the code that awaits the worker.`);
        }
        if (this.statementCall !== node) {
            throw this.refuse("PTS0002", node, `${method.name} is a @viewCall: it runs after the tick and gives nothing back. Call it on its own line: ${node.getText()};`);
        }
        const params = root.params;
        const args = this.args(node, [leastGiven(params), params.length]);
        const { event, line } = viewCallEvent(root);
        const values = params.map((p, i) => {
            const start = p.node.initializer, given = start && nothing(args[i] ?? start) === "undefined" ? start : args[i] ?? start;
            const none = start && given && given !== start ? noneIn(this.checker.getTypeAtLocation(given)) : null, may = orNone(p.type, "undefined");
            if (none === "either" && may?.k === "maybe") {
                throw this.refuse("PTS0002", given!, `${given!.getText()} can be null or undefined, and the match can't tell which. Add ?? with a value.`);
            }
            if (none === "undefined" && may?.k === "maybe") return `a${i} = ${this.typed(given!, may)} ?? (${this.typed(start!, p.type)})`;
            return `a${i} = ${given ? this.typed(given, p.type) : zeroOf(p.type)}`;
        });
        return { code: `Send(${event} { ${[`self = ${self}`, `line = ${line}`, ...values].join(", ")} })`, type: VOID };
    }

    /** A method the match's code may call: one with no mark. */
    private unmarked(method: SimMethod, node: ts.CallExpression): void {
        if (method.kind === "helper") {
            const page = this.ctx.helpers.pageOf(method);
            if (page && this.worker) {
                throw this.workerCant(node, `call ${page.name}, which ${this.ctx.helpers.uses(page)}`, "Pass the worker what it needs, and do the page's part with what it gives back.");
            }
            if (page) {
                const asked = this.statementCall !== node && !ts.isExpressionStatement(node.parent);
                throw this.refuse("PTS0007", node, this.ctx.helpers.refusal(page, node, asked));
            }
            if (method.signature) throw new Refused(); // Said where it's declared
            return;
        }
        if (method.kind === "worker") {
            if (this.worker) throw this.workerStarts(method, node);
            throw this.refuse("PTS0014", node, `Simulated code can't start the worker \`${method.name}\`, because every machine would finish it at ` +
                "a different time. Await it in a @view method or in the page's own code, and send a command with what it made if the match needs it.");
        }
        if (this.worker) {
            throw this.workerCant(node, `call ${method.name}, which the match runs`, "Move what both need to an undecorated static method, and call that.");
        }
        const how = method.kind === "view" ? "a @view method"
            : method.kind === "command" ? "a @command"
            : "a method the match runs itself";
        throw this.refuse("PTS0007", node, `Simulated code can't call ${method.name}, ${how}. Move the shared code to an undecorated method.`);
    }

    /**
     * A method called on another entity of `cls` (target.damage(2)): purrc hands it that entity's components, in an Edit
     * of those it changes (`F(2) at target`). Where classes under `cls` run another body for it, the call is of the
     * function that picks one by the entity's class (`Unit_takeDamage_any`).
     */
    private otherCall(cls: SimClass, name: string, node: ts.CallExpression, entity: Value): Value {
        const targetMethod = this.tree.method(name, cls)!;
        if (targetMethod.kind === "viewCall") return this.viewCallSend(targetMethod, node, entity.code);
        this.unmarked(targetMethod, node);
        const whole = this.statementCall === node || this.awaited === node;
        if (targetMethod.isAsync && !whole) {
            throw this.refuse("PTS0002", node, `${name} is async. Use await ${node.getText()}, or call it on its own line to run it in the background.`);
        }
        const picked = this.tree.dispatch(cls, name);
        const method = "any" in picked ? targetMethod : picked.direct.method;
        if (method.isAbstract && !("any" in picked)) {
            throw this.refuse("PTS0002", node, `${name} is abstract, and no class under ${cls.name} that can spawn implements it. Implement it in a subclass.`);
        }
        const args = this.handedTo(method, handsOf(this.tree, method), node, this.ctx.helpers.bodiesOf(method));
        if ("any" in picked) this.ctx.useAny(picked.any);
        else this.ctx.use(picked.direct);
        // `other?.hurt(1);` is the test that there is one: the call runs where there is
        const { expression: on, questionDotToken } = node.expression as ts.PropertyAccessExpression;
        const asked = !!questionDotToken && !entity.row && (this.statementCall === node || method.returns.k === "entity" || this.asksLate(node)), late = this.runsLate(on, node.arguments);
        if (whole && (late || asked && this.statementCall === node && method.returns.k !== "void" && !this.placed(on))) {
            // (A line that leaves what the call gives has purrc work out what's in the Maybe twice)
            const once = `purrOnce${++this.temps}`;
            this.out.line(this.line!.indent, `var ${once} = ${entity.code};`, node);
            entity = { ...entity, code: once };
        }
        const called = "any" in picked ? picked.any.purr : picked.direct.purr, at = asked ? `Maybe(${entity.code})` : entity.code;
        if (late && !whole && !asked) return { code: `${this.calledOn(called, cls, method)}(${[this.coerce(entity, { k: "entity", of: cls }, on), ...args].join(", ")})`, type: method.returns };
        const code = `${called}(${args.join(", ")}) at ${at}`;
        return { code: whole ? code : `(${code})`, type: method.returns };
    }

    /**
     * Whether what a method is called on has to be worked out before what it's handed, as JavaScript does and Purr's `F(2) at
     * target` doesn't: `this.pick().hurt(this.hp)`, whose pick may change this.hp.
     */
    private runsLate(on: ts.Expression, given: readonly ts.Expression[]): boolean {
        const worksOut = (n: ts.CallExpression) => callsThreeMath(this.checker, n) || ts.isPropertyAccessExpression(n.expression) && (n.expression.expression.getText() === "Math" ? n.expression.name.text !== "random"
            : ["get", "has"].includes(n.expression.name.text) && this.isMap(n.expression.expression));
        const runs = (n: ts.Node): boolean => !this.done.has(n) && (ts.isNewExpression(n) || !!writes(n) || ts.isCallExpression(n) && !worksOut(n) || !!ts.forEachChild(n, runs));
        const settled = (e: ts.Expression): boolean => {
            e = skipOuter(e);
            return ts.isLiteralExpression(e) || ts.isIdentifier(e) || e.kind === ts.SyntaxKind.ThisKeyword || e.kind === ts.SyntaxKind.TrueKeyword || e.kind === ts.SyntaxKind.FalseKeyword
                || e.kind === ts.SyntaxKind.NullKeyword || ts.isPrefixUnaryExpression(e) && settled(e.operand);
        };
        return runs(on) && !given.every(settled);
    }

    /** The function that calls `called`, a method of `cls`, on the entity it's handed first. */
    private calledOn(called: string, cls: SimClass, method: SimMethod): string {
        const name = this.classes.functions.of(`${called}_on`, `${called} on`), hands = handsOf(this.tree, method);
        this.customSupport.set(name, [
            `${purrType(method.returns)} ${name}(${[`Entity<${cls.name}> purrOn`, ...hands.map((h, i) => `${purrType(h.type)} purrGiven${i}`)].join(", ")})`,
            "{",
            `    return ${called}(${hands.map((_, i) => `purrGiven${i}`).join(", ")}) at purrOn;`,
            "}",
        ]);
        return name;
    }

    /**
     * `x instanceof Harvester`: whether the World's entity has Harvester's component (a class under the reference's),
     * or isn't null (a class at or above it).
     */
    private instanceOf(node: ts.BinaryExpression): Value {
        const named = this.classes.familyOf(node.right);
        if (named) {
            let value = this.expression(node.left);
            const { struct } = named.plain;
            if (value.type.k !== "struct" || value.type.of !== struct) {
                throw this.refuse("PTS0002", node, `${node.left.getText()} is ${spoken(value.type)}, so it can never be ${articled(named.plain.cls.name)}`);
            }
            const whole = named.kinds.length === struct.family!.kinds.length;
            if ((value.optional || !whole && named.kinds.length > 1) && !this.placed(node.left)) {
                if (this.first(node.left)) value = this.keptOnce(node.left, value);
                else throw this.refuse("PTS0002", node.left, `Keep this in a variable first, and test that: const it = ${node.left.getText()};`);
            }
            return whole ? this.isThere(value, struct, true) : this.isKind(value, struct, named.kinds);
        }
        const cls = this.classAt(node.right);
        if (!cls) {
            const { type } = this.expression(node.left);
            if (type.k === "struct" && type.of.family) {
                const kinds = type.of.family.kinds.map(k => k.cls.name);
                throw this.refuse("PTS0002", node.right, `${node.right.getText()} is none of the classes ${articled(type.of.said)} can be of, which ${kinds.length === 1 ? "is" : "are"} ` +
                    `${kinds.length === 1 ? kinds[0] : `${kinds.slice(0, -1).join(", ")} and ${kinds.at(-1)}`}`);
            }
            throw this.refuse("PTS0002", node.right, "instanceof needs a simulated class, like x instanceof Harvester");
        }
        if (skipOuter(node.left).kind === ts.SyntaxKind.ThisKeyword) {
            throw this.refuse("PTS0002", node, `this instanceof ${cls.name} isn't supported. Override a method in ${cls.name} instead.`);
        }
        let value = this.expression(node.left);
        if (value.optional && value.type.k === "entity") { // Nothing is of no class
            value = { code: value.there ? `(${value.there} ? ${value.code} : default)` : `(${held(value, STRENGTH["??"] + 1)} ?? default)`, type: value.type };
        }
        if (value.type.k === "entity" && !value.type.of) {
            this.needs.world = Math.max(this.needs.world, 1) as Access;
            return { code: `purrWorld.Has<${cls.name}>(${value.code})`, type: BOOL };
        }
        if (value.type.k !== "entity" || !value.type.of) {
            throw this.refuse("PTS0002", node.left, `instanceof needs an entity reference, like Unit | null, and this is ${spoken(value.type)}`);
        }
        const of = this.narrowed(node.left, value.type.of);
        if (this.tree.isUnder(of, cls)) return this.namesOne(node.left, value, true);
        if (!this.tree.isUnder(cls, of)) {
            throw this.refuse("PTS0002", node, `${node.left.getText()} is a ${of.name}, so it can never be a ${cls.name}`);
        }
        this.needs.world = Math.max(this.needs.world, 1) as Access;
        return { code: `purrWorld.Has<${cls.name}>(${value.code})`, type: BOOL };
    }

    private binary(node: ts.BinaryExpression, want?: PType): Value {
        const op = node.operatorToken.kind;
        const text = node.operatorToken.getText();
        if (isAssignment(op)) return this.assignedIn(node);
        if (op === ts.SyntaxKind.AmpersandAmpersandToken || op === ts.SyntaxKind.BarBarToken) return this.eitherIn(node, want);
        if (op === ts.SyntaxKind.InstanceOfKeyword) return this.instanceOf(node);
        if (op === ts.SyntaxKind.QuestionQuestionToken) return this.otherwise(node, this.asItIs(node.left, want && valueOf(want)), want);
        if (op === ts.SyntaxKind.AsteriskAsteriskToken) {
            const [base, by] = [node.left, node.right].map(e => this.numeric(e)), whole = isWhole(base!) && by!.whole !== undefined && by!.whole >= 0;
            return { code: `Math.Pow(${this.operand(base!, FLOAT, node.left)}, ${this.operand(by!, FLOAT, node.right)})`, type: FLOAT, ...(whole ? { rounded: true } : {}) };
        }
        if (op === ts.SyntaxKind.CommaToken || op === ts.SyntaxKind.InKeyword) {
            throw this.refuse("PTS0002", node.operatorToken, `${text} isn't supported in simulated code`);
        }
        const equality = isEquality(op);
        if (equality) {
            // undefined or null, beside a value that may be missing (Map.get's, pointAtHeight's): whether it is
            const isUndef = (e: ts.Expression) => {
                const c = skipOuter(e);
                return ts.isIdentifier(c) && c.text === "undefined" && !this.find("undefined") || c.kind === ts.SyntaxKind.NullKeyword;
            };
            const equal = op === ts.SyntaxKind.EqualsEqualsEqualsToken || op === ts.SyntaxKind.EqualsEqualsToken;
            // (of a family's, null is what it may be: === undefined it never is)
            const isNull = (e: ts.Expression) => skipOuter(e).kind === ts.SyntaxKind.NullKeyword || op === ts.SyntaxKind.EqualsEqualsToken || op === ts.SyntaxKind.ExclamationEqualsToken;
            for (const [none, one] of [[node.right, node.left], [node.left, node.right]] as const) {
                if (!isUndef(none)) continue;
                const has = nothing(none) === "undefined" || isNull(none) && isEither(op) ? this.hasMethod(one) : null; // `state.leave !== undefined`
                if (has) return equal ? not(has) : has;
                const value = this.asItIs(one), asked = skipOuter(none).kind === ts.SyntaxKind.NullKeyword ? "null" : "undefined";
                if (value.missing) return this.chainIsNone(value, value.missing, one, equal, asked === "null", isNull(none), node);
                if (value.reached && !isEither(op)) {
                    const none = this.isNone(value, true), is = asked === "undefined" ? `!${value.reached}` : `(${value.reached} && ${none.code})`;
                    return { code: equal ? is : asked === "undefined" ? value.reached : `!${is}`, type: BOOL };
                }
                if (value.optional) {
                    this.asksRight(node, one, noneOf(value), asked);
                    return this.isNone(value, equal);
                }
                const place = skipOuter(one);
                if (namesNone(value.type) && asked === "undefined" && !isNull(none) && ts.isElementAccessExpression(place)) {
                    // this.units[i] === undefined: past the list's end, where null is one of its own
                    if (!this.steadily(place)) throw this.inConstFirst(place);
                    const there: Value = { code: inList(this.receiver(place.expression), this.index(place.argumentExpression)), type: BOOL };
                    return equal ? not(there) : there;
                }
                if (namesNone(value.type) && value.code !== "default" && !this.ofChain(one)) {
                    // (One that no line leaves empty is so where its object was destroyed, whichever word asks)
                    const said = this.declaredNone(one) ?? (asked === "undefined" ? this.classes.nones.of(one) ?? "undefined" : null);
                    if (asked === "undefined" || said === "undefined" && !ts.isElementAccessExpression(skipOuter(one))) this.asksRight(node, one, said ?? "null", asked);
                    if (asked === "undefined") {
                        return value.type.k === "struct" ? this.isThere(value, value.type.of, !equal) : value.type.k === "entity" || value.type.k === "defined" ? this.namesOne(one, value, !equal)
                            : this.truth(one, value, !equal);
                    }
                }
                // A const of a chain, where null and undefined are both none: which of the two isn't known
                if (op !== ts.SyntaxKind.EqualsEqualsToken && op !== ts.SyntaxKind.ExclamationEqualsToken && this.ofChain(one)) {
                    throw this.refuse("PTS0002", node, `${one.getText()} may be null or undefined, which the match can't tell apart. Use ${one.getText()} ${equal ? "==" : "!="} null, which is both.`);
                }
                if (value.type.k === "struct" && value.type.of.family && isNull(none)) return this.isThere(value, value.type.of, !equal);
                if (!namesNone(value.type)) {
                    if (value.filled || this.always(one, value.type)) return this.known(one, value, !equal);
                    throw this.neverNone(one, value.type, asked, equal ? "===" : "!==");
                }
                break;
            }
        }
        // Literals beside each other are whole numbers where only those will do: 5 % 3, 1 << 2 | 1
        const whole = want?.k === "int" && !equality && !isComparison(op) || op === ts.SyntaxKind.PercentToken || isBitwise(op) ? INT : undefined;
        const alike = equality && this.samePlace(node, op === ts.SyntaxKind.EqualsEqualsEqualsToken || op === ts.SyntaxKind.EqualsEqualsToken);
        if (alike) return alike;
        if (equality) for (const side of [node.left, node.right]) this.ask(side);
        // "best: " + (this.best ?? "none")
        const joins = op === ts.SyntaxKind.PlusToken && (this.checker.getTypeAtLocation(node).flags & ts.TypeFlags.StringLike) !== 0;
        const left = joins ? this.joinedOn(node.left) : this.expression(node.left, whole);
        const right = joins ? this.joinedOn(node.right, isNumber(left.type) ? undefined : left.type) : this.expression(node.right, isNumber(left.type) ? whole : left.type);
        if (equality && (left.missing || right.missing || left.optional || right.optional)) {
            return this.equalOnce(node, left, right) ?? this.chainsEqual(node, this.asked(left, node.left), this.asked(right, node.right));
        }
        if (equality) for (const [e, { type }, other] of [[node.left, left, node.right], [node.right, right, node.left]] as const) {
            // A const of a chain names none where the chain found nothing, and undefined isn't null
            const loose = op === ts.SyntaxKind.EqualsEqualsToken || op === ts.SyntaxKind.ExclamationEqualsToken;
            if (type.k !== "entity" || loose || !this.ofChain(e) || !this.absentToo(other)) continue;
            throw this.refuse("PTS0002", e, `${e.getText()} may be undefined, which is equal to no reference, null too. Give what it is then where it's made, with ?? null.`);
        }
        return this.pair(node, left, right);
    }

    /** `given ?? node.right`, `given` being what the first of `node`'s two is. */
    private otherwise(node: ts.BinaryExpression, given: Value, want?: PType): Value {
        const left = given.missing?.value ?? given;
        // `this.first ?? this.second`, `this.best ?? null`: one that may be missing itself
        const second = () => this.expression(node.right, want?.k === "maybe" ? want : nothing(node.right) ? orNone(left.type, nothing(node.right)!) ?? left.type : left.type);
        const family = !left.optional && left.type.k === "struct" ? left.type.of.family : undefined;
        if (!left.optional && (given.missing || family || left.type.k === "entity")) {
            // this.state?.name() ?? "none", this.next ?? new Idle(), this.target?.hp ?? 0
            if (given.missing?.once) throw this.inConstFirst(given.missing.once);
            const asked = [...given.missing?.tests ?? []];
            if (family?.tag === "kind" && !given.missing && !this.placed(node.left)) { // this.find(3) ?? new Slot()
                const right = second(), type = this.common(left, right, node);
                this.support.add("purrSomeKind");
                return { code: `(purrSomeKind<${purrType(type)}>(${this.coerce(left, type, node.left)}) ?? ${this.coerce(right, type, node.right, STRENGTH["??"])})`, type };
            }
            if (family || left.type.k === "entity") {
                if (!this.placed(node.left) && !family && !given.missing) { // this.nearest() ?? this
                    const right = second(), type = this.common(left, right, node) as PType & { k: "entity" }, both = this.eitherEntity(left, right, type);
                    this.namesOne(node.left, left, true);
                    this.support.add("purrSomeEntity");
                    return { code: `(purrSomeEntity<${purrType(both)}>(purrWorld, ${this.arm(left, both, node.left)}) ?? ${this.arm(right, both, node.right)})`, type: both };
                }
                if (!this.placed(node.left)) throw this.inConstFirst(node.left);
                asked.push(family ? this.isThere(left, (left.type as { of: SimStruct }).of, true).code : this.namesOne(node.left, left, true).code);
            }
            const right = second();
            const type = this.common(left, right, node);
            if (right.optional && !namesNone(type)) {
                const may = orNone(type, noneOf(right)) as PType & { k: "maybe" }, there = `(${asked.join(" && ")} ? ${this.coerce(left, may, node.left)} : null)`;
                return { code: right.code === "null" ? there : `(${there} ?? ${this.coerce(right, may, node.right, STRENGTH["??"])})`, type, optional: noneOf(right) };
            }
            if (type.k === "entity") {
                const both = this.eitherEntity(left, right, type);
                return { code: `(${asked.join(" && ")} ? ${this.arm(left, both, node.left)} : ${this.arm(right, both, node.right)})`, type: both };
            }
            return { code: `(${asked.join(" && ")} ? ${this.operand(left, type, node.left)} : ${this.operand(right, type, node.right)})`, type,
                     rounded: type.k === "float" && isWhole(left) && isWhole(right) };
        }
        if (left.filled) {
            this.typed(node.right, left.type);
            return { ...left, filled: undefined };
        }
        if (!left.optional) {
            if (this.always(node.left, left.type)) {
                this.leftOut(node.right, "it never runs");
                return left;
            }
            throw this.neverOther(node.left, left.type, node.operatorToken.getText() as "??" | "||");
        }
        const right = second();
        if (right.optional && !namesNone(left.type)) {
            if (right.code === "null") return { ...left, optional: noneOf(right) };
            const may = orNone(left.type, noneOf(right));
            if (!may) throw this.mayBeMissing(right, node.right);
            return { code: `(${this.coerce(left, may, node.left, STRENGTH["??"] + 1)} ?? ${this.coerce(right, may, node.right, STRENGTH["??"])})`, type: left.type, optional: noneOf(right) };
        }
        if (left.there) return { code: `(${left.there} ? ${left.code} : ${this.coerce(right, left.type, node.right)})`, type: left.type, ...(left.rounded && isWhole(right) ? { rounded: true } : {}) };
        if (left.type.k === "int" && right.type.k === "float" && !isWhole(right)) { // this.hp || 0.5
            this.support.add("purrFloat");
            return { code: `(purrFloat(${left.code}) ?? ${this.coerce(right, FLOAT, node.right, STRENGTH["??"])})`, type: FLOAT };
        }
        return { code: `(${held(left, STRENGTH["??"] + 1)} ?? ${this.coerce(right, left.type, node.right, STRENGTH["??"])})`, type: left.type, ...(left.rounded && isWhole(right) ? { rounded: true } : {}) };
    }

    /** `this.name || "none"`, `this.target && this.target.hp`: the one of the two that JavaScript's truth of the first picks, as it is. */
    private eitherIn(node: ts.BinaryExpression, want?: PType): Value {
        const { left, right } = node, or = node.operatorToken.kind === ts.SyntaxKind.BarBarToken, whole = this.checker.getTypeAtLocation(node);
        if (whole.flags & ts.TypeFlags.BooleanLike) {
            const [first, second] = [left, right].map(e => this.truth(e, this.asItIs(e, BOOL), true));
            return joined(first!, or ? "||" : "&&", second!, BOOL);
        }
        if (or) {
            return this.otherwise(node, this.truthy(left, want && valueOf(want)), want); // (Of objects it's written as `??`: rewritten.ts)
        }
        const asked = this.asItIs(left, want && valueOf(want)), first = asked.missing ? this.settled(asked, left, true) : asked, { type } = first;
        const second = (as: PType | undefined) => {
            const then = this.expression(right, want ?? as);
            if (then.type.k === "void") throw this.refuse("PTS0002", node, `${right.getText()} gives nothing. Call it on a line of its own.`);
            if (!saysCopies && isKept(then.type)) throw this.refuse("PTS0002", node, `&& can't give ${spoken(then.type)}. Use ${left.getText()} ? ${right.getText()} : null.`);
            return then;
        };
        if (!isAsked(type)) {
            if (!first.optional && !namesNone(type)) { // A list, a vector: it's there
                const is = this.truth(left, first, true);
                if (is.code !== "true") throw this.inConstFirst(left);
                return second(undefined);
            }
            const is = held(this.truth(left, first, true), STRENGTH["?"] + 1), then = second(undefined), none = noneIn(whole) ?? "either";
            if (namesNone(then.type)) {
                const nobody = then.type.k === "struct" ? `${then.type.of.name} { }` : "default";
                return { code: `(${is} ? ${then.type.k === "entity" ? this.arm(then, then.type, right) : this.coerce(then, then.type, right)} : ${nobody})`, type: then.type };
            }
            const may = orNone(then.type, none);
            if (!may) throw this.mayBeMissing({ ...then, optional: none }, node);
            return { code: `(${is} ? ${this.coerce(then, may, right)} : null)`, type: then.type, optional: none };
        }
        if (this.placed(left)) {
            const is = held(this.truth(left, first, true), STRENGTH["?"] + 1), then = second(type), one = this.oneOf(node, is, [right, then], [left, first], want);
            return { ...one, code: `(${one.code})`, strength: undefined };
        }
        if (first.optional) throw this.inConstFirst(left);
        const then = this.present(second(type), right), as = this.common(then, first, node);
        return { code: `(${this.truthOf("purrNo", as)}(${this.operand(first, as, left)}) ?? ${this.coerce(then, as, right, STRENGTH["??"])})`, type: as };
    }

    /** What `node` is where JavaScript takes it for true, and none elsewhere: what `||` gives before it looks at its other side. */
    private truthy(node: ts.Expression, want?: PType): Value {
        const at = skipOuter(node), both = ts.isBinaryExpression(at) && at.operatorToken.kind === ts.SyntaxKind.AmpersandAmpersandToken ? at : null;
        if (both) { // near && this.hp || 3
            const is = held(this.condition(both.left), STRENGTH["?"] + 1), then = this.truthy(both.right, want), { type } = then;
            if (namesNone(type)) return { ...then, code: `(${is} ? ${this.coerce(then, type, both.right)} : ${type.k === "struct" ? `${type.of.name} { }` : "default"})`, strength: undefined };
            const may = orNone(type, "either");
            if (!may) throw this.mayBeMissing({ ...then, optional: "either" }, node);
            return { code: `(${is} ? ${this.coerce(then, may, both.right)} : null)`, type, optional: "either", ...(then.rounded ? { rounded: true } : {}) };
        }
        if (ts.isBinaryExpression(at) && at.operatorToken.kind === ts.SyntaxKind.BarBarToken) { // near || this.on && 3 || 4
            const [first, second] = [this.truthy(at.left, want), this.truthy(at.right, want)];
            if (isAsked(first.type) && sameType(first.type, second.type)) {
                return { code: `(${held(first, STRENGTH["??"] + 1)} ?? ${second.code})`, type: first.type, optional: "either", ...(first.rounded && second.rounded ? { rounded: true } : {}) };
            }
        }
        const value = this.asItIs(node, want), { type } = value;
        if (!isAsked(type)) return value;
        // (One found by a call reads as zero where there is none)
        const given = value.missing?.once ? this.coerce(value.missing.value, type, node) : this.coerce(value, orNone(type, "either")!, node);
        return { code: `${this.truthOf("purrSome", type)}(${given})`, type, optional: "either", ...(value.rounded || value.whole !== undefined ? { rounded: true } : {}) };
    }

    /** The function that gives a number, a text, a boolean or an enum's value on where JavaScript takes it for true (`purrSome`), or for false. */
    private truthOf(which: "purrSome" | "purrNo", type: PType): string {
        const name = `${which}${type.k === "int" ? "Int" : type.k === "float" ? "Float" : type.k === "text" ? "Text" : type.k === "bool" ? "Bool" : "Enum"}`;
        this.support.add(name);
        return isEnum(type) ? `${name}<${purrType(type)}>` : name;
    }

    /** One of two values, by `is`: `near ? 3 : this.hp`. */
    private oneOf(node: ts.Expression, is: string, [first, a]: readonly [ts.Expression, Value], [second, b]: readonly [ts.Expression, Value], want?: PType): Value {
        const type = this.common(a, b, node), strength = STRENGTH["?"];
        if (!namesNone(type) && (a.optional || b.optional || want?.k === "maybe" && (a.missing || b.missing))) {
            const may = orNone(type, noneOfEither(a, b));
            if (!may) throw this.mayBeMissing(a.optional ? a : b, a.optional ? first : second);
            const code = `${is} ? ${this.coerce(a, may, first)} : ${this.coerce(b, may, second)}`, optional = noneOfEither(a, b);
            if (a.code === "null" || b.code === "null") return { code, type, strength, optional };
            this.support.add("purrMay"); // (Purr takes two arms for a `T?` only where one is wanted)
            return { code: `purrMay<${purrType(type)}>(${code})`, type, optional };
        }
        if (type.k === "entity") {
            const both = this.eitherEntity(a, b, type);
            return { code: `${is} ? ${this.arm(a, both, first)} : ${this.arm(b, both, second)}`, type: both, strength };
        }
        return { code: `${is} ? ${this.operand(a, type, first)} : ${this.operand(b, type, second)}`, type, strength, rounded: inmost(type).k === "float" && isWhole(a) && isWhole(b) };
    }

    /** Whether `node` names a const of a chain that may have found nothing, `const armed = target?.armed`. */
    private ofChain(node: ts.Expression): boolean {
        const at = skipOuter(node), made = ts.isIdentifier(at) ? this.checker.getSymbolAtLocation(at)?.valueDeclaration : undefined;
        return !!made && ts.isVariableDeclaration(made) && !!made.initializer && ts.isOptionalChain(skipOuter(made.initializer)) && this.maybeUndefined(node);
    }

    /** Whether `node` always has a value, here and in TypeScript: `??` never gives its other side, and it is never undefined. */
    private always(node: ts.Expression, type: PType): boolean {
        return this.classes.outside.value(node) !== undefined || alwaysThere(this.checker, this.classes.options, node, type) && !this.classes.nones.unsaid(node);
    }

    /** `is`, the answer to what is asked of `node`, once what `node` calls has run: `this.bump() !== undefined` is true, and bumps. */
    private known(node: ts.Expression, value: Value, is: boolean): Value {
        if (this.placed(node)) return { code: `${is}`, type: BOOL };
        this.support.add("purrRan");
        return { code: `purrRan(${value.code}, ${is})`, type: BOOL };
    }

    /** What is wrong with asking whether `node` is `asked` where the match can't answer as TypeScript does, and what to write instead. */
    private neverNone(node: ts.Expression, type: PType, asked: "null" | "undefined", equal: string): Refused {
        const name = node.getText();
        if (type.k === "player" && asked === "null") return this.refuse("PTS0002", node, `${name} is ${spoken(type)}, which is never null in simulated code. Use ${name} ${equal} noPlayer.`);
        return this.refuseUnset(node, type, type.k === "player" ? `${name} is noPlayer when empty, never undefined. Use ${equal} noPlayer.` : `${name} is never ${asked}. Remove the check.`);
    }

    /** ...with `node ?? other` and `node ??= other`. */
    private neverOther(node: ts.Expression, type: PType, operator: "??" | "??=" | "||" | "?."): Refused {
        return this.refuseUnset(node, type, type.k === "player" ? `${node.getText()} is noPlayer when empty, never undefined. Check === noPlayer instead of ${operator}.` : `${operator} doesn't work on ${spoken(type)}. Use an if.`);
    }

    /** ...in the words of its declaration where that is what's wrong, or with `else_`. */
    private refuseUnset(node: ts.Expression, type: PType, else_: string): Refused {
        const unset = this.unsetSaid(node, type), from = this.problems.length, refused = this.refuse("PTS0002", node, unset?.said ?? else_), last = this.problems[from];
        if (last && unset?.declare) this.problems[from] = { ...last, declare: unset.declare };
        return refused;
    }

    /** What is wrong with asking whether `node` has a value where it's declared as one that has, and nothing gives it one: `hp!: i32`. */
    private unsetSaid(node: ts.Expression, type: PType): { readonly said: string; readonly declare?: Problem["declare"] } | null {
        const made = unsetAt(this.checker, this.classes.options, node), unsaid = made ? null : this.unsaid(node, type);
        if (!made) return unsaid;
        const name = made.name.getText(), as = made.type?.getText() ?? this.checker.typeToString(this.checker.getTypeAtLocation(made));
        const to = ts.isPropertyDeclaration(made) ? `${name}?: ${as}` : `${name}: ${as} | undefined`;
        return { said: `${node.getText()} is ${startOf(type)} until it's set, never undefined. Write ${to}.`, ...made.type ? declared(made.name, made.type, to) : {} };
    }

    /** ...where a line gives it what may be missing, and its type doesn't say so: `const name: string = this.names[i]!`. */
    private unsaid(node: ts.Expression, type: PType): { readonly said: string; readonly declare?: Problem["declare"] } | null {
        const none = alwaysThere(this.checker, this.classes.options, node, type) && this.classes.nones.unsaid(node), at = skipOuter(node);
        if (!none) return null;
        const made = ts.isCallExpression(at) ? this.checker.getResolvedSignature(at)?.declaration : this.checker.getSymbolAtLocation(ts.isPropertyAccessExpression(at) ? at.name : at)?.valueDeclaration;
        const given = (made as ts.VariableDeclaration | undefined)?.type, as = given?.getText() ?? this.checker.typeToString(this.checker.getTypeAtLocation(node));
        const said = `${node.getText()} can't be ${none} by its type. Declare it ${as} | ${none}.`;
        if (given) return { said, ...declared(given, given, `${ts.isFunctionTypeNode(given) ? `(${as})` : as} | ${none}`) };
        // (`const first = this.names[0]!`. What a loop or a pattern names takes no type)
        return { said, ...made && ts.isVariableDeclaration(made) && ts.isIdentifier(made.name) && ts.isVariableStatement(made.parent.parent) ? declared(made.name, made.name, `${made.name.text}: ${as} | ${none}`) : {} };
    }

    /** `left op right` of two values: arithmetic, a comparison, text joined. */
    private pair(node: ts.BinaryExpression, left: Value, right: Value): Value {
        const op = node.operatorToken.kind, text = node.operatorToken.getText(), equality = isEquality(op);
        const words = isWordType(left.type) ? left.type : right.type;
        if (equality && isWordType(words)) {
            const purr = op === ts.SyntaxKind.EqualsEqualsEqualsToken || op === ts.SyntaxKind.EqualsEqualsToken ? "==" : "!=";
            return { code: `${this.coerce(left, words, node.left, STRENGTH[purr])} ${purr} ${this.coerce(right, words, node.right, STRENGTH[purr] + 1)}`, type: BOOL, strength: STRENGTH[purr] };
        }
        if (equality && (left.type.k === "rayHit" || right.type.k === "rayHit")) {
            const purr = op === ts.SyntaxKind.EqualsEqualsEqualsToken || op === ts.SyntaxKind.EqualsEqualsToken ? "==" : "!=";
            if (left.type.k === "rayHit" && right.code === "default") return this.truth(node.left, left, purr === "!=");
            if (right.type.k === "rayHit" && left.code === "default") return this.truth(node.right, right, purr === "!=");
        }
        if (left.type.k === "text" || right.type.k === "text") {
            if (op === ts.SyntaxKind.PlusToken) {
                // Text joined with what it shows: text, a number, a boolean
                return joined(this.asText(left, node.left), "+", this.asText(right, node.right), TEXT);
            }
            if (equality) {
                if (left.type.k !== right.type.k) {
                    throw this.refuse("PTS0002", node, `Can't compare ${spoken(left.type)} with ${spoken(right.type)}. Convert one first, like String(n).`);
                }
                const equal = op === ts.SyntaxKind.EqualsEqualsEqualsToken || op === ts.SyntaxKind.EqualsEqualsToken;
                return joined(this.present(left, node.left), equal ? "==" : "!=", this.present(right, node.right), BOOL);
            }
            if (isComparison(op) && left.type.k === "text" && right.type.k === "text") {
                const [a, b] = [this.present(left, node.left), this.present(right, node.right)];
                return beside({ code: `${held(a, STRENGTH["."])}.CompareTo(${b.code})`, type: INT }, text as Operator, "0");
            }
            throw this.refuse("PTS0002", node.operatorToken, `${text} doesn't work on strings. Use +, ===, !==, <, <=, > or >=.`);
        }
        if (left.type.k === "struct" || right.type.k === "struct") {
            const struct = left.type.k === "struct" ? left.type.of : (right.type as { of: SimStruct }).of;
            const field = struct.fields[0]?.name ?? "x";
            throw this.refuse("PTS0002", node, `Can't use ${text} on ${spoken(left.type.k === "struct" ? left.type : right.type)}: ` +
                `two structs aren't compared whole. Compare the fields that matter, like a.${field} === b.${field}.`);
        }
        if (left.type.k === "list" || right.type.k === "list"
            || left.type.k === "map" || right.type.k === "map"
            || left.type.k === "set" || right.type.k === "set") {
            const kind = left.type.k === "list" || right.type.k === "list" ? "lists"
                : left.type.k === "map" || right.type.k === "map" ? "Maps" : "Sets";
            throw this.refuse("PTS0002", node, `Can't use ${text} on ${kind}. Compare their sizes and entries.`);
        }
        // An enum's value is its number, but beside another of the enum it is compared with
        const named = isEnum(left.type) && sameType(left.type, right.type) && (equality || isComparison(op));
        const a = named ? left : counted(left), b = named ? right : counted(right);
        const leftValue = a.whole !== undefined && b.type.k === "int" ? this.expression(node.left, INT) : a;
        const rightValue = b.whole !== undefined && leftValue.type.k === "int" ? this.expression(node.right, INT) : b;
        if (equality) {
            const purr = op === ts.SyntaxKind.EqualsEqualsEqualsToken || op === ts.SyntaxKind.EqualsEqualsToken ? "==" : "!=";
            if (isVector(leftValue.type) || leftValue.type.k === "quat") {
                throw this.refuse("PTS0002", node, `${text} doesn't work on ${leftValue.type.k === "quat" ? "Quat" : "Vec"}s. Use a.equals(b).`);
            }
            if (isNumber(leftValue.type) && isNumber(rightValue.type)) {
                const type = this.arith(leftValue, rightValue);
                return this.beside(node, leftValue, purr, rightValue, type, BOOL);
            }
            const isEntLike = (t: PType) => t.k === "entity" || t.k === "defined";
            const wheels = (a: Value, b: Value) => (a.type.k === "wheel" || isNav(a.type)) && (b.type.k === a.type.k || b.code === "default");
            const same = wheels(leftValue, rightValue) || wheels(rightValue, leftValue) || (leftValue.type.k === "enum" ? sameType(leftValue.type, rightValue.type) : leftValue.type.k === rightValue.type.k)
                || (isEntLike(leftValue.type) && (isEntLike(rightValue.type) || rightValue.code === "default"))
                || (isEntLike(rightValue.type) && (isEntLike(leftValue.type) || leftValue.code === "default"));
            if (!same) {
                throw this.refuse("PTS0002", node, `Can't compare ${spoken(leftValue.type)} with ${spoken(rightValue.type)}`);
            }
            if (isEntLike(leftValue.type) && rightValue.code === "default") return this.namesOne(node.left, leftValue, purr === "!=");
            if (isEntLike(rightValue.type) && leftValue.code === "default") return this.namesOne(node.right, rightValue, purr === "!=");
            return joined(this.present(leftValue, node.left), purr, this.present(rightValue, node.right), BOOL);
        }
        const comparison = isComparison(op);
        if (comparison && isEnum(leftValue.type) && sameType(leftValue.type, rightValue.type)) {
            return joined(leftValue, text as Operator, rightValue, BOOL);
        }
        if (!isNumber(leftValue.type) || !isNumber(rightValue.type)) {
            const vectors = isVector(leftValue.type) || isVector(rightValue.type);
            const player = leftValue.type.k === "player" || rightValue.type.k === "player";
            throw this.refuse("PTS0002", node, vectors ? `${text} doesn't work on vectors. Use a.${opMethod(op)}(b).`
                : player ? `${text} needs numbers, and a PlayerID isn't one. To number players, count them in a static i32 field in @on(Events.PlayerJoined), and give each one's object its number as you spawn it.`
                : `${text} needs numbers, and this is ${spoken(isNumber(leftValue.type) ? rightValue.type : leftValue.type)}`);
        }
        const type = this.arith(leftValue, rightValue);
        if (comparison) {
            return this.beside(node, leftValue, text as Operator, rightValue, type, BOOL);
        }
        if (isBitwise(op)) {
            const isCut = /^(?:\||>>)$/.test(text) && ts.isNumericLiteral(skipOuter(node.right)) && this.constNumber(node.right) === 0; // `x | 0`
            const whole = (value: Value, e: ts.Expression, cut: boolean) => value.whole !== undefined ? this.expression(e, INT) : value.type.k === "float" && (cut || isRoundedBy(e)) ? this.cut(value, e) : value;
            const bwLeft = whole(left.whole !== undefined ? left : leftValue, node.left, isCut);
            if (isCut && leftValue.type.k === "float" && bwLeft.type.k === "int") return bwLeft;
            const bwRight = whole(right.whole !== undefined ? right : rightValue, node.right, false);
            if (bwLeft.type.k !== "int" || bwRight.type.k !== "int") {
                throw this.refuse("PTS0002", node, `${text} needs whole numbers. Declare them as i32, like hp: i32.`);
            }
            return joined(bwLeft, text as Operator, bwRight, INT);
        }
        if (op === ts.SyntaxKind.SlashToken && type.k === "int") {
            // TypeScript's / of two whole numbers gives a fraction: so does the match's
            const least = STRENGTH["/"], under = this.operand(rightValue, INT, node.right, least + 1);
            return { code: `float(${this.operand(leftValue, INT, node.left)}) / ${under}`, type: FLOAT, strength: least,
                     ratio: { over: this.operand(leftValue, INT, node.left, least), under } };
        }

        if (![ts.SyntaxKind.PlusToken, ts.SyntaxKind.MinusToken, ts.SyntaxKind.AsteriskToken, ts.SyntaxKind.SlashToken,
              ts.SyntaxKind.PercentToken].includes(op)) {
            throw this.refuse("PTS0002", node.operatorToken, `${text} isn't supported in simulated code`);
        }
        const wholeResult = op !== ts.SyntaxKind.SlashToken && isWhole(leftValue) && isWhole(rightValue);
        return {
            ...this.beside(node, leftValue, text as Operator, rightValue, type, type),
            ...(type.k === "float" && wholeResult ? { rounded: true } : {}),
            ...(type.k === "int" && text === "-" ? { less: this.beside(node, leftValue, "<", rightValue, type, BOOL).code } : {}),
        };
    }

    /** `value`, a fraction that `|`, `>>` or `~` takes: whole, and round to the other end past 32 bits, as in JavaScript. */
    private cut(value: Value, e: ts.Expression): Value {
        const { ratio } = value = this.present(value, e);
        if (ratio) return { code: `${ratio.over} / ${ratio.under}`, type: INT, strength: STRENGTH["/"], number: true }; // (As Math.trunc of two i32s: an f32 would lose some of them)
        this.support.add("purrCut");
        return { code: `purrCut(${value.code})`, type: INT, number: true };
    }

    /** `left op right` of two numbers worked in `as`. */
    private beside(node: ts.BinaryExpression, left: Value, op: Operator, right: Value, as: PType, type: PType): Value {
        const strength = STRENGTH[op];
        return { code: `${this.operand(left, as, node.left, strength)} ${op} ${this.operand(right, as, node.right, strength + 1)}`, type, strength };
    }

    /** A value that is there, refused where it may not be. */
    private present(value: Value, node: ts.Expression): Value {
        if (value.optional) throw this.mayBeMissing(value, node);
        return this.settled(value, node);
    }

    /** Whether TypeScript has `node` be undefined here, which the match keeps no value for. */
    private maybeUndefined(node: ts.Expression): boolean {
        const type = this.checker.getTypeAtLocation(node), none = ts.TypeFlags.Undefined;
        return (type.flags & none) !== 0 || type.isUnion() && type.types.some(t => (t.flags & none) !== 0);
    }

    /** What to write where a value has to be asked first and working it out twice would do it twice. */
    private inConstFirst(node: ts.Expression): Refused {
        return this.refuse("PTS0002", node, `Keep this in a variable first, and ask that: const it = ${node.getText()};`);
    }

    /**
     * `target?.hp === 3`: undefined where there is no target, which is equal to nothing but another such. What's beside it
     * with a call in it runs whether there is a target or not, so the asking comes after it.
     */
    private chainsEqual(node: ts.BinaryExpression, left: Value, right: Value): Value {
        const equal = node.operatorToken.kind === ts.SyntaxKind.EqualsEqualsEqualsToken || node.operatorToken.kind === ts.SyntaxKind.EqualsEqualsToken;
        for (const { missing } of [left, right]) if (missing?.once) throw this.inConstFirst(missing.once);
        const strict = !isEither(node.operatorToken.kind);
        // (A reference that is none reads as one, and is what == takes nothing for)
        if (!strict && [left, right].every(v => v.type.k === "entity")) return this.pair(node, this.settled(left, node.left), this.settled(right, node.right));
        const is = this.pair(node, left.missing?.value ?? left, right.missing?.value ?? right);
        const a = left.missing ? allOf(left.missing.tests) : null, b = right.missing ? allOf(right.missing.tests) : null;
        if (a && b) {
            // Both with no value are equal, but for null beside undefined, which only == takes for one
            const [one, other] = [noneOf(left), noneOf(right)];
            if (strict && (one === "either" || other === "either")) {
                throw this.refuse("PTS0002", node, `${(one === "either" ? node.left : node.right).getText()} can be null or undefined, and the match can't tell which. Use ${equal ? "==" : "!="}.`);
            }
            if (strict && one !== other) {
                return equal ? joined(joined(a, "&&", b, BOOL), "&&", is, BOOL) : joined(not({ ...joined(a, "&&", b, BOOL), code: `(${joined(a, "&&", b, BOOL).code})`, strength: undefined }), "||", is, BOOL);
            }
            // (Both sides run, whether the other has a value or not: equalOnce)
            if (!this.steadily(node.left) || !this.steadily(node.right)) throw this.inConstFirst(this.steadily(node.left) ? node.right : node.left);
            const none = joined({ code: `(${a.code})`, type: BOOL }, equal ? "==" : "!=", { code: `(${b.code})`, type: BOOL }, BOOL);
            return { code: `${joined(a, "&&", b, BOOL).code} ? ${is.code} : ${none.code}`, type: BOOL, strength: STRENGTH["?"] };
        }
        const there = (a ?? b)!, late = !this.placed(a ? node.right : node.left);
        const test = equal ? there : not(there), op = equal ? "&&" : "||";
        if (late && this.handsOn(skipOuter(a ? node.left : node.right)) === "runs") throw this.inConstFirst(a ? node.left : node.right);
        return late ? joined(is, op, test, BOOL) : joined(test, op, is, BOOL);
    }

    /**
     * `this.items[this.next()] === 3`, `this.other?.hp === this.next?.bump()`: one that may be missing, where either side has a
     * call in it. Each side is worked out once and in its turn, and a function of the match's compares what they gave. Null
     * where chainsEqual does.
     */
    private equalOnce(node: ts.BinaryExpression, left: Value, right: Value): Value | null {
        if (this.steadily(node.left) && this.steadily(node.right) || left.missing?.once || right.missing?.once) return null;
        const strict = !isEither(node.operatorToken.kind), both = (left.missing || left.optional) && (right.missing || right.optional);
        if (both && strict && (noneOf(left) === "either" || noneOf(right) === "either")) return null;
        // (`other?.hp === this.next()` asks after both: chainsEqual)
        if (!both && (left.missing ? this.placed(node.right) || !this.handsOn(skipOuter(node.left)) : right.missing && (this.placed(node.left) || !this.handsOn(skipOuter(node.right))))) return null;
        if (!strict && [left, right].every(v => v.type.k === "entity")) return null;
        const whole = (v: Value) => v.type.k === "int" || v.whole !== undefined, number = (v: Value) => isNumber(v.type) || isEnum(v.type);
        const type = sameType(left.type, right.type) && !(whole(left) && whole(right)) ? left.type
            : left.type.k === "entity" && right.type.k === "entity" ? { k: "entity" as const, of: null }
            : isEnum(left.type) && right.whole !== undefined ? left.type : isEnum(right.type) && left.whole !== undefined ? right.type
            : number(left) && number(right) ? [left, right].every(v => whole(v) || isEnum(v.type)) ? INT : FLOAT : null;
        if (!type || !number({ code: "", type }) && !["bool", "text", "player", "entity"].includes(type.k) && !isWordType(type)) return null;
        const given = (v: Value, e: ts.Expression) => v.missing ? `(${allOf(v.missing.tests).code} ? ${this.coerce(v.missing.value, type, e, STRENGTH["?"] + 1)} : null)`
            : !v.optional ? this.coerce(v, type, e) : this.numberOf(v.there ? `(${v.there} ? ${v.code} : null)` : v.code, v.type, type);
        const [a, b] = [given(left, node.left), given(right, node.right)];
        // (`default` beside a T? is nothing in Purr, not noPlayer)
        const one = b === "default" ? [a, b] : a === "default" ? [b, a] : null, same = one ? "purrIs" : both && strict && noneOf(left) !== noneOf(right) ? "purrBoth" : "purrSame";
        this.support.add(same);
        const is: Value = { code: `${same}<${purrType(type)}>(${(one ?? [a, b]).join(", ")})`, type: BOOL };
        return [ts.SyntaxKind.EqualsEqualsEqualsToken, ts.SyntaxKind.EqualsEqualsToken].includes(node.operatorToken.kind) ? is : not(is);
    }

    /** The code of an `of` that may be missing, as an `as` that may be: an enum's number, a whole number as an f32. */
    private numberOf(code: string, of: PType, as: PType): string {
        if (isEnum(of) && isNumber(as)) {
            this.support.add("purrWhole");
            code = `purrWhole<${purrType(of)}>(${code})`;
            of = INT;
        }
        if (of.k !== "int" || as.k !== "float") return code;
        this.support.add("purrFloat");
        return `purrFloat(${code})`;
    }

    /** `target?.next === undefined`, `target?.next == null` (`either`): of a chain, with nothing on its other side. */
    private chainIsNone(value: Value, chain: Missing, one: ts.Expression, equal: boolean, nullWritten: boolean, either: boolean, node: ts.Node): Value {
        if (chain.once) throw this.inConstFirst(chain.once);
        let there = allOf(chain.tests);
        const { type } = chain.value, family = type.k === "struct" ? type.of.family : undefined;
        const strict = nullWritten && !(ts.isBinaryExpression(node) && [ts.SyntaxKind.EqualsEqualsToken, ts.SyntaxKind.ExclamationEqualsToken].includes(node.operatorToken.kind));
        if (!either || type.k !== "entity" && !family) {
            if (strict) {
                throw this.refuse("PTS0002", node, `${one.getText()} is undefined where there is no ${this.familyIn(skipOuter(one))}, and never null. Use ${equal ? "===" : "!=="} undefined.`);
            }
            // (What it calls runs, though only whether there is one is asked)
            const ran = this.placed(one) ? null : this.known(one, chain.value, !equal);
            return equal ? ran ? joined(not(there), "||", ran, BOOL) : not(there) : ran ? joined(there, "&&", ran, BOOL) : there;
        }
        const names = (of: Value, yes: boolean) => family ? this.isThere(of, (type as { of: SimStruct }).of, yes) : this.namesOne(one, of, yes);
        // == null is of a chain that finds nothing too, which reads as none
        if (!strict) return names(value, !equal);
        return equal ? joined(there, "&&", names(chain.value, false), BOOL) : joined(not(there), "||", names(chain.value, true), BOOL);
    }

    private prefix(node: ts.PrefixUnaryExpression, want?: PType): Value {
        if (node.operator === ts.SyntaxKind.ExclamationToken) {
            const under = skipOuter(node.operand);
            if (ts.isBinaryExpression(under) && (under.operatorToken.kind === ts.SyntaxKind.AmpersandAmpersandToken || under.operatorToken.kind === ts.SyntaxKind.BarBarToken)) {
                return not(this.condition(node.operand));
            }
            const has = this.hasMethod(node.operand);
            return has ? not(has) : this.truth(node.operand, this.asItIs(node.operand, BOOL), false);
        }
        if (node.operator === ts.SyntaxKind.MinusToken) {
            if (ts.isNumericLiteral(node.operand)) return this.number(`-${node.operand.text}`, node, want);
            const value = counted(this.expression(node.operand, want));
            if (value.missing) throw this.mayBeUndefined(node.operand);
            if (isNumber(value.type) || isVector(value.type)) {
                const code = held(value, STRENGTH["!"]);
                return { code: code.startsWith("-") ? `-(${code})` : `-${code}`, type: value.type, strength: STRENGTH["!"], ...(value.type.k === "float" && isWhole(value) ? { rounded: true } : {}) };
            }
            throw this.refuse("PTS0002", node, `- needs a number, and this is ${spoken(value.type)}`);
        }
        if (node.operator === ts.SyntaxKind.PlusToken) return this.numeric(node.operand, want);
        if (node.operator === ts.SyntaxKind.TildeToken) {
            const twice = skipOuter(node.operand); // `~~x`
            const cut = ts.isPrefixUnaryExpression(twice) && twice.operator === ts.SyntaxKind.TildeToken ? counted(this.expression(twice.operand, INT)) : null;
            if (cut?.type.k === "float") return this.cut(cut, (twice as ts.PrefixUnaryExpression).operand);
            let value = counted(this.expression(node.operand, INT));
            if (value.type.k === "float" && isRoundedBy(node.operand)) value = this.cut(value, node.operand);
            if (value.type.k !== "int") throw this.refuse("PTS0002", node, "~ needs a whole number. Declare it as i32.");
            return { code: `~${held(this.present(value, node.operand), STRENGTH["!"])}`, type: INT, strength: STRENGTH["!"] };
        }
        return this.stepped(node);
    }

    /** `items[i++]`, `--this.lives`: Purr's own, which reads and writes in its turn, left to right as in TypeScript. */
    private stepped(node: ts.PrefixUnaryExpression | ts.PostfixUnaryExpression): Value {
        const text = node.operator === ts.SyntaxKind.PlusPlusToken ? "++" : "--", first = ts.isPrefixUnaryExpression(node), at = skipOuter(node.operand);
        if (ts.isElementAccessExpression(at) && this.acts(at.argumentExpression)) this.heldBefore(at.expression, [at.argumentExpression]);
        const place = this.writtenIn(node, node.operand), { type } = place;
        if (!isNumber(type)) throw this.refuse("PTS0002", node, `${text} only works on numbers, and this is ${spoken(type)}.`);
        const was = this.expression(node.operand), rounded = was.rounded ? { rounded: true } : {};
        if (place.kind === "plain") return { code: first ? `${text}${place.code}` : `${place.code}${text}`, type, strength: STRENGTH[first ? "!" : "."], ...rounded };
        const now = this.setIn(place, `${was.code} ${text[0]} 1`);
        if (!first) this.support.add("purrWas");
        return { code: first ? now : `purrWas(${was.code}, ${now})`, type, ...rounded };
    }

    /** `if ((this.best = this.next()) > 0)`, `this.vx = this.vy = 0`: the place first, then the value, which is what it gives. */
    private assignedIn(node: ts.BinaryExpression): Value {
        const { left, right } = node, operator = node.operatorToken.getText(), place = this.writtenIn(node, left), { type } = place;
        if (operator === "??=" || operator === "||=" || operator === "&&=") return this.settledIn(node, operator, place);
        const text = operator === "+=" && type.k === "text", value = text ? this.joinedOn(right, type) : this.expression(right, type);
        if (operator === "=") {
            return this.read(node, { code: this.setIn(place, type.k === "entity" ? this.arm(value, type, right) : this.coerce(value, type, right)), type, ...(type.k === "float" && isWhole(value) ? { rounded: true } : {}) });
        }
        const by = text ? this.asText(value, right).code : this.changeBy(left, operator, right, type, value, node);
        if (operator === "**=") return { code: this.setIn(place, `Math.Pow(${this.expression(left).code}, ${by})`), type };
        return { code: this.setIn(place, `${this.expression(left).code} ${operator.slice(0, -1)} (${by})`), type };
    }

    /** `const n = (this.n ||= this.next())`: what is there, or what is put there where that is asked for, which alone works it out. */
    private settledIn(node: ts.BinaryExpression, operator: "??=" | "||=" | "&&=", place: Target): Value {
        const { left, right } = node, { type } = place;
        if (type.k === "maybe") throw this.refuse("PTS0002", node, "Put this assignment on its own line in simulated code");
        const was = this.expression(left);
        if (operator === "??=") {
            if (!this.always(left, type)) throw this.neverOther(left, type, "??=");
            this.leftOut(right, "it never runs");
            this.effects?.excuse(node);
            return was;
        }
        const is = held(this.truth(left, this.asItIs(left), true), STRENGTH["?"] + 1), value = this.expression(right, type), set = this.setIn(place, this.coerce(value, type, right));
        return { code: `(${is} ? ${operator === "||=" ? `${was.code} : ${set}` : `${set} : ${was.code}`})`, type, ...(was.rounded && isWhole(value) ? { rounded: true } : {}) };
    }

    /** What gives `value` and has `place` have it by then. */
    private setIn(place: Target, value: string): string {
        const own = place.kind === "plain" && place.type.k === "maybe" ? /^(\w+)\.(\w+)$/.exec(place.code) : null;
        if (own) { // Purr hands no `T?` field over to be changed, so what has it is
            const of = this.plain?.name ?? this.owner.name, name = this.classes.functions.of(`purrSet_own_${of}_${own[2]}`, `purrSet own ${of}.${own[2]}`);
            this.customSupport.set(name, setsOwnField(name, of, own[2]!, purrType(place.type)));
            return `${name}(${own[1]}, ${value})`;
        }
        if (place.kind === "plain") {
            const set = place.in ? "purrSetAt" : place.type.k === "maybe" ? "purrSetMaybe" : "purrSet";
            this.support.add(set);
            return `${set}<${purrType(valueOf(place.type))}>(${place.in ? `${place.in.list}, ${place.in.at}` : place.code}, ${value})`;
        }
        const { component, field } = place, name = this.classes.functions.of(`purrSet_${component}_${field.replaceAll(".", "_")}`, `purrSet ${component}.${field}`);
        this.customSupport.set(name, setsField(name, component, field, purrType(place.type)));
        return `${name}(purrWorld, ${place.entity}, ${value})`;
    }

    /** The place that `node`, a part of a line, writes. What more than that an assignment's own line does is left to one. */
    private writtenIn(node: ts.PrefixUnaryExpression | ts.PostfixUnaryExpression | ts.BinaryExpression, at: ts.Expression): Target {
        const alone = () => this.refuse("PTS0002", node, ts.isBinaryExpression(node) ? "Put this assignment on its own line in simulated code" : "Put ++ and -- on their own line in simulated code");
        const place = skipOuter(at), given = ts.isBinaryExpression(node) ? node : null, only = given?.operatorToken.kind === ts.SyntaxKind.EqualsToken;
        const on = ts.isPropertyAccessExpression(place) || ts.isElementAccessExpression(place) ? skipOuter(place.expression) : null;
        this.ownParameter(place);
        if (!on && !ts.isIdentifier(place) || on && ts.isPropertyAccessExpression(place)
            && (place.name.text === "length" || this.navOf(on) || this.isWheel(on) || ts.isPropertyAccessExpression(on) && this.isWheel(skipOuter(on.expression)) || this.classes.parenting && ["position", "rotation"].includes(place.name.text)
                || ts.isIdentifier(on) && ownName(this.checker, this.checker.getSymbolAtLocation(on)) === "Match")) throw alone();
        if (!only && given && on && !this.placed(place) && this.first(node)) this.holdStill(place); // const n = this.rows[this.next()] ||= 9
        const target = only ? this.place(at) : this.target(at), edit = target.kind === "edit" ? target : null;
        if (given && target.element && (!target.in || target.in.list.includes("["))) throw alone(); // (A `++` is Purr's own, there too)
        if (target.guard || target.not || target.asLong || target.set || target.flat || !VALUES.has(valueOf(target.type).k) && !(saysCopies && KEPT.has(valueOf(target.type).k)) || edit && !(/^\w+$/.test(edit.component) && /^[\w.]+$/.test(edit.field))) throw alone();
        if (target.kind === "plain" && target.type.k === "maybe" && on && (on.kind !== ts.SyntaxKind.ThisKeyword || !this.plain && this.instanceField(this.owner, (place as ts.PropertyAccessExpression).name.text, place).owner !== this.owner)) throw alone();
        // (What it was is read beside it, which finds the place again)
        if (!only && (given || edit) && !this.placed(place)) throw alone();
        if (given && on) this.staysDuring(on, [given.right], true);
        return target;
    }

    /** The type two numbers are worked in: i32 when both are (or an i32 with an integer literal), f32 otherwise. */
    private arith(a: Value, b: Value): PType {
        if (a.type.k === "int" && (b.type.k === "int" || b.whole !== undefined)) return INT;
        if (b.type.k === "int" && (a.type.k === "int" || a.whole !== undefined)) return INT;
        return FLOAT;
    }

    private common(a: Value, b: Value, node: ts.Node): PType {
        if (!sameType(a.type, b.type)) [a, b] = [counted(a), counted(b)];
        if (isNumber(a.type) && isNumber(b.type)) return this.arith(a, b);
        const nothing = (of: Value, other: Value) => (["entity", "defined", "rayHit", "wheel", "agent", "obstacle", "link"].includes(of.type.k) || of.type.k === "struct" && !!of.type.of.family)
            && other.code === "default";
        if (nothing(a, b)) return a.type;
        if (nothing(b, a)) return b.type;
        if (a.type.k !== b.type.k || ((a.type.k === "enum" || a.type.k === "struct") && !sameType(a.type, b.type))) {
            throw this.refuse("PTS0002", node, `Both sides need the same type. These are ${spoken(a.type)} and ${spoken(b.type)}.`);
        }
        return a.type;
    }

    /** What one of two references is, `near ? near : this`: the class above the other's, or any entity where one is untyped. */
    private eitherEntity(a: Value, b: Value, type: PType & { k: "entity" }): PType & { k: "entity" } {
        if (a.type.k !== "entity" || b.type.k !== "entity" || a.code === "default" || b.code === "default") return type;
        if (!a.type.of || !b.type.of) return { k: "entity", of: null };
        return this.tree.isUnder(a.type.of, b.type.of) ? b.type : a.type;
    }

    /** One of two references as `type`. A system's own `this` is any entity in Purr, as one just made is, so its class is said: `Entity<Hero>(this)`. */
    private arm(value: Value, type: PType & { k: "entity" }, node: ts.Expression): string {
        if (type.of && /^(?:\(*this\)*$|Spawn\()/.test(value.code)) return `Entity<${type.of.name}>(${this.coerce(value, { k: "entity", of: null }, node)})`;
        return this.coerce(value, type, node);
    }

    /** A value that may be missing used as a value: what to write instead. */
    private mayBeMissing(value: Value, node: ts.Node): Refused {
        if (value.optional === "ray") {
            // The fix, in the developer's own line: `const p = <it>; if (p) <the line, with p in its place>`
            const text = node.getText();
            const named = ts.isIdentifier(skipOuter(node as ts.Expression)) ? text : "p";
            const declare = named === text ? "" : `const p = ${text}; `;
            let statement: ts.Node = node;
            while (statement.parent && !ts.isStatement(statement) && !ts.isBlock(statement.parent)) statement = statement.parent;
            const line = ts.isExpressionStatement(statement) ? statement.getText() : "";
            const at = node.getStart() - statement.getStart();
            const use = line ? line.slice(0, at) + named + line.slice(at + text.length) : `... ${named} ...`;
            return this.refuse("PTS0002", node, `${text} is null where the ray never reaches that height (it points away ` +
                `from it or runs level with it). Check it first: ${declare}if (${named}) ${use}${use.endsWith(";") ? "" : ";"} ` +
                `Or give a fallback: ${text} ?? Vec3.zero`);
        }
        const none = noneOf(value);
        return this.refuse("PTS0002", node, `This can be ${none === "undefined" ? "undefined" : "null"}. Add ?? with a fallback, or check ${asks(none, false)} first.`);
    }

    /** A value where a number of `type` is: an i32 in an f32's place as it is (Purr widens it). */
    private operand(value: Value, type: PType, node: ts.Node, least: number = STRENGTH["?"]): string {
        if (value.optional && !namesNone(type)) throw this.mayBeMissing(value, node);
        value = this.settled(value, node);
        if (isNumber(type)) value = counted(value);
        if (type.k === "int") {
            if (value.whole !== undefined) return intText(value.whole);
            if (value.rounded) return `int(${value.code})`;
        }
        if (type.k === "float" && value.whole !== undefined && value.type.k === "int") return floatText(value.whole);
        return type.k === "struct" && value.code === "default" ? `${type.of.name} { }` : held(value, least);
    }

    /** A value given to a place of `type` (a variable, a field, a parameter): said where it can't be. `least`: how tight the place needs it. */
    private coerce(value: Value, type: PType, node: ts.Node, least: number = STRENGTH["?"]): string {
        if (type.k === "maybe") return this.orNothing(value, type, node, least);
        if (value.optional && namesNone(type)) { // A reference that names nothing is what the match has for none
            const none = value.type.k === "struct" ? `${value.type.of.name} { }` : "default";
            value = { code: value.there ? `(${value.there} ? ${value.code} : ${none})` : `(${held(value, STRENGTH["??"] + 1)} ?? ${none})`, type: value.type };
        }
        if (value.optional) throw this.mayBeMissing(value, node);
        value = this.settled(value, node);
        if (least > STRENGTH["?"] && value.strength !== undefined) value = { ...value, code: held(value, least), strength: undefined };
        // An enum's value is its number and a whole number may be one's, as TypeScript has them
        if (isNumber(type)) value = counted(value);
        if (type.k === "enum" && (value.type.k === "int" || value.whole !== undefined)) {
            return `${purrType(type)}(${value.whole !== undefined ? intText(value.whole) : value.code})`;
        }
        if (type.k === "enum" && value.type.k === "float") {
            if (value.rounded) return `${purrType(type)}(int(${value.code}))`;
            throw this.refuse("PTS0005", node, `${node.getText()} may be a fraction, and ${spoken(type)} is a whole number. Use Math.floor(${node.getText()}).`);
        }
        if (isWordType(type)) {
            if (value.type.k === type.k) return value.code;
            const word = value.textLiteral === undefined ? null : wordPurr(type, value.textLiteral);
            if (word) return word;
            throw this.refuse("PTS0001", node, `Expected ${wordsOf(type).list}, got ${spoken(value.type)}`);
        }
        // A link itself, where a link's settings go: those it has now
        if (type.k === "linkSettings" && value.type.k === "link") {
            this.needs.world = Math.max(this.needs.world, 1) as Access;
            return `purrWorld.Get<${LINK_PART.component}>(${value.code}).info`;
        }
        const own = ownEnum(type);
        if (own && value.type.k !== type.k) throw this.refuse("PTS0001", node, `Expected one of ${own.said}'s names (${ownEnumNames(own)}), got ${spoken(value.type)}`);
        if (type.k === "rayHit" && value.code === "default") return "default";
        if (type.k === "struct" && type.of.family && value.code === "default") return `${type.of.name} { }`;
        if ((type.k === "defined" || type.k === "wheel" || isNav(type)) && value.code === "default") return "default";
        if (type.k === "int") {
            if (value.type.k === "int") return value.code;
            if (value.whole !== undefined) return intText(value.whole);
            if (value.rounded) return `int(${value.code})`;
            if (value.type.k === "float") {
                // A variable: it can be declared whole, which says what it holds where it's made
                const named = ts.isIdentifier(node) && !/^given\d+$/.test(node.text) && this.find(node.text) ? node.text : null;
                throw this.refuse("PTS0005", node, `${node.getText()} may be a fraction, and an i32 is needed. Use Math.trunc(${node.getText()}), or floor, round or ceil` +
                    (named ? `, or make ${named} an i32 where it's declared (let ${named}: i32)` : "") + ".");
            }
        }
        if (type.k === "float" && isNumber(value.type)) return value.whole !== undefined ? floatText(value.whole) : value.code;
        // A list of i32s where one of f32s goes, and one of f32s that are all whole where one of i32s does
        if (type.k === "list" && value.type.k === "list") {
            const [to, from] = [type, value.type].map(inmost) as [PType, PType], as = to.k === "float" && from.k === "int" ? "purrFloats" : to.k === "int" && from.k === "float" && value.rounded ? "purrInts" : null;
            if (as && depth(type) === depth(value.type)) {
                this.support.add(as);
                const each = (of: string, t: PType & { k: "list" }, n: number): string => t.of.k === "list" ? `${of}.Select<${purrType(t.of)}>(purrRow${n}) { return ${each(`purrRow${n}`, t.of, n + 1)}; }` : `${as}(${of})`;
                return each(held(value, STRENGTH["."]), type, 1);
            }
        }
        if (type.k === "struct" && type.of !== (value.type.k === "struct" ? value.type.of : null)) this.givenAs(type, value, node);
        if (type.k === "entity" && value.type.k === "defined") {
            if (!type.of) return value.code;
            if (value.type.of.slots.some(s => s.kind === "simulated" && this.tree.isUnder(s.cls, type.of!))) {
                return `Entity<${type.of.name}>(${value.code})`;
            }
            throw this.refuse("PTS0001", node, `Expected ${spoken(type)}, got ${spoken(value.type)}`);
        }
        if (type.k === "entity" && value.type.k === "entity") {
            if (value.code === "default" || !type.of || value.type.of === type.of) return value.code;
            // A Harvester where a Unit is: said, as Purr asks, and nothing is checked
            if (value.type.of && this.tree.isUnder(value.type.of, type.of)) return `Entity<${type.of.name}>(${value.code})`;
            if (!value.type.of) return `Entity<${type.of.name}>(${value.code})`;
            throw this.refuse("PTS0001", node, `Expected ${spoken(type)}, got ${spoken(value.type)}`);
        }
        if (type.k === "struct" && value.type.k === "struct" && type.of !== value.type.of) {
            const part = this.cutTo(value, value.type.of, type.of, node);
            if (part) return part;
        }
        if ((type.k === "list" || type.k === "map" || type.k === "set" || type.k === "enum" || type.k === "struct" || type.k === "rayHit" || type.k === "shared") && value.type.k === type.k && !sameType(type, value.type)) {
            throw this.refuse("PTS0001", node, `Expected ${spoken(type)}, got ${spoken(value.type)}`);
        }
        if (type.k === value.type.k) return value.code;
        if (type.k === "shared" && objects[type.name]) {
            const fields = [...objects[type.name]![0]];
            throw this.refuse("PTS0001", node, `Expected { ${fields.join(", ")} }, got ${spoken(value.type)}. Write { ${fields.map(f => f + ": ...").join(", ")} } here.`);
        }
        throw this.refuse("PTS0001", node, `Expected ${spoken(type)}, got ${spoken(value.type)}`);
    }

    /** Says what stops `value`, an object of a class, from being read as what the interface `type` asks for (given-as.ts). */
    private givenAs(type: PType, value: Value, node: ts.Node): void {
        const call = node.parent;
        if (!ts.isCallExpression(call) || !call.arguments.includes(node as ts.Expression)) return;
        const given = this.ctx.helpers.given.of(call, node as ts.Expression);
        if (!given || "names" in given) return;
        if (given.why === "again") throw this.inConstFirst(node as ts.Expression);
        const said = node.getText();
        if (given.why === "later") throw this.refuse("PTS0002", node, `${given.by.getText()} changes ${said} after it's given. Do it on a line before: const first = ${given.by.getText()};`);
        const name = given.to.name.getText(), is = spoken(value.type), cls = this.checker.getTypeAtLocation(node).getSymbol()!.name;
        throw this.refuse("PTS0001", node, `${call.expression.getText()} does more than read ${name}, so it can't take ${is} as ${spoken(type)}. Declare it as ${name}: ${cls}.`);
    }

    /** The `to` in `value`, a `from` with every field that one has (`interface Gun extends Item`): null where it hasn't. */
    private cutTo(value: Value, from: SimStruct, to: SimStruct, node: ts.Node): string | null {
        const has = to.fields.every(f => from.fields.some(g => g.name === f.name && sameType(g.type, f.type) && maySkip(g.node) === maySkip(f.node)));
        if (!has || from.family || to.family || from.plain || to.plain) return null;
        if (!this.steadily(node)) throw this.inConstFirst(node as ts.Expression);
        const of = held(value, STRENGTH["."]);
        return `${to.name} { ${to.fields.map(f => `${purrWord(f.name)} = ${of}.${purrWord(f.name)}`).join(", ")} }`;
    }

    // ---------------------------------------------------------------------------------------------------- names

    private self(): string {
        if (this.inHelper) {
            this.needs.entity = true;
            return "purrEntity";
        }
        if (!this.hasMatchedEntity) {
            throw new Refused("This static method has no entity. Add a component parameter.");
        }
        return "this";
    }

    /** This entity as one of `owner`'s: an Entity<Unit> said so from this code's own. */
    private entityAs(owner: SimClass): string {
        const self = this.self();
        return owner === this.owner ? self : `Entity<${owner.name}>(${self})`;
    }

    /** That the code reaches this entity's component of `cls`, as it does: purrSelf for its own class. */
    private need(cls: SimClass, access: Access): void {
        if (cls === this.owner) this.needs.self = Math.max(this.needs.self, access) as Access;
        else this.needs.component(cls, access);
    }

    private componentName(cls: SimClass): string {
        return componentName(cls, this.owner);
    }

    /** A reference of `from` where one of `to` is: `Entity<Harvester>(target)`, which checks nothing. */
    private cast(code: string, from: SimClass, to: SimClass): string {
        return from === to ? code : `Entity<${to.name}>(${code})`;
    }

    /** The class TypeScript knows a reference of `of` is where it's read: a class under it after instanceof. */
    private narrowed(node: ts.Expression, of: SimClass): SimClass {
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(node));
        const cls = this.classes.classOf(type.getSymbol());
        return cls && cls !== of && this.tree.isUnder(cls, of) ? cls : of;
    }

    /** The Simulated class TypeScript narrowed an untyped `Entity` (`e.other`, `hit.entity`) to after `instanceof`. */
    private narrowedAny(node: ts.Expression): SimClass | null {
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(node));
        const cls = this.classes.classOf(type.getSymbol());
        return cls?.kind === "simulated" ? cls : null;
    }

    /** Whether `node` names a simulated class with a static `name`. */
    private staticAt(node: ts.Expression, name: string): boolean {
        const cls = this.classAt(node);
        return !!cls && !!this.tree.staticField(name, cls);
    }

    private find(name: string): Local | undefined {
        for (let i = this.scopes.length - 1; i >= 0; i--) {
            const local = this.scopes[i]!.get(name);
            if (local) return local;
        }
        return undefined;
    }

    private checkName(name: string, at: ts.Node): void {
        if (RESERVED.test(name)) {
            throw this.refuse("PTS0006", at, `Rename ${name}. Names that start with purr and a capital letter are reserved.`);
        }
        // (One around it is another variable, but for a component's, which the match's own code names too)
        if (this.scopes[this.scopes.length - 1]!.has(name) || this.find(name)?.componentParam) throw this.twice(name, at);
    }

    private twice(name: string, at: ts.Node): Refused {
        return this.refuse("PTS0002", at, `${name} is already declared in an outer scope. Rename one.`);
    }

    private declare(name: string, type: PType, at: ts.Node, rounded = false, given = false,
                    componentParam?: ComponentParam,
                    optional: Optional = false): string {
        this.checkName(name, at);
        // Purr has one variable of a name at a time, and an input's Sample writes its fields by their bare names: one of the same name would hide it
        const taken = (n: string) => this.isInput && this.method.owner.fields.some(f => f.purr === n)
            || this.scopes.some(scope => [...scope.values()].some(l => l.purr === n || l.purr === `purrOwn_${n}`));
        let purr = purrLocal(name, this.classes.all);
        for (let i = 2; taken(purr); i++) purr = this.isInput ? `${purr}_` : purrLocal(`${name}${/\d$/.test(name) ? "_" : ""}${i}`, this.classes.all);
        this.scopes[this.scopes.length - 1]!.set(name, {
            purr, type, ...(rounded ? { rounded } : {}), ...(given ? { given } : {}),
            ...(componentParam ? { componentParam } : {}), ...(optional ? { optional } : {}),
        });
        return purr;
    }

    private refuse(code: string, node: ts.Node, message: string): Refused {
        // A line of the page's in a helper that changes the match too: which of the two it does is what has to go
        if (this.method.kind === "helper" && !this.worker && (code === "PTS0003" || code === "PTS0002" || code === "PTS0007")) {
            const also = this.ctx.helpers.alsoChanges(this.method);
            const use = also ? this.ctx.helpers.pageUse(this.method, node) : null;
            if (use && !use.plain) {
                code = "PTS0003";
                message = this.method.begins ? constructorCant(use, this.method.owner.name) : use.local && !use.local.sets && (use.local.holds.kind === "device" || use.local.holds.own) ? notInMatch(this.method.name, use.local.name, use.local.holds)
                    : `${this.method.name} ${use.said}, which belongs to the page, and it also ${also}. Put the page's part in View(() => ...), or in a method of its own.`;
            }
        }
        // (...a method that shows nothing has no View to put it in)
        if (this.method.kind === "shouldPredict" && code === "PTS0003") message = `${message.replace(/ (?:Use|Move|Put|Write|Read|Call|Store) [^.]*View\(\(\) => \.\.\.\).*$/, "")} A @shouldPredict method only reads the match.`;
        if (this.method.kind === "shouldPredict" && code === "PTS0007") {
            message = message.replace(/(: it uses console \([^)]*\), which belongs to the page\.) .*$/, `$1 Log in ${this.method.name} itself.`)
                .replace(/ Write View\(.*$/, " A @shouldPredict method only reads the match.");
        }
        if (!this.unknown.size || !this.ofUnknown(node)) this.problems.push(problemAt(code, node, message));
        return new Refused(message);
    }

    /** Whether the expression `node` is in uses a variable whose own value was refused: that was said, and this follows from it. */
    private ofUnknown(node: ts.Node): boolean {
        while (ts.isExpression(node.parent) || ts.isPropertyAssignment(node.parent) || ts.isSpreadAssignment(node.parent)) node = node.parent;
        const uses = (n: ts.Node): boolean => (ts.isIdentifier(n) && this.unknown.has(this.checker.getSymbolAtLocation(n)!)) || !!ts.forEachChild(n, uses);
        return uses(node);
    }
}


/** `to` for what is written from `from` to the end of `end`, as what a declaration has to be (Problem.declare). */
function declared(from: ts.Node, end: ts.Node, to: string): Pick<Problem, "declare"> {
    const file = from.getSourceFile(), start = from.getStart(file), { line, character } = file.getLineAndCharacterOfPosition(start);
    return file.isDeclarationFile ? {} : { declare: { file: file.fileName, line: line + 1, column: character + 1, from: file.text.slice(start, end.end), to } };
}

/** The methods that each simulated object has, which a call by their names runs. */
const SIMULATEDS = new Set(["destroy", "snap", "send", "setParent", "giveOwnership", "removeOwnership"]);

/** What to write for a list JavaScript's Array would make: `new Array(4)`, `Array(4).fill(0)`, `Array.from(...)`. */
function noArray(written: string): string {
    return `${written} doesn't work here. Push each item to [] in a loop.`;
}

/** What to write for a `findAll()` outside a loop's head. `gathers`: whether a list can hold what it finds. */
function loopedOver(name: string, node: ts.CallExpression, gathers = false): string {
    const each = `for (const one of ${name}.findAll())`, on = node.parent, asked = ts.isPropertyAccessExpression(on) ? on.name.text : "";
    return `${name}.findAll() only works in a loop. ` + (asked === "length" ? `Count them: let count = 0; ${each} count++;`
        : gathers && (asked || ts.isSpreadElement(on)) ? `Gather them first: const all: ${name}[] = []; ${each} all.push(one);`
        : `Write ${each}`);
}

/** What a list has, or the lists in it: the i32 of `i32[][]`. */
function inmost(type: PType): PType {
    while (type.k === "list") type = type.of;
    return type;
}

/** How many lists in each other `type` is. */
function depth(type: PType): number {
    return type.k === "list" ? 1 + depth(type.of) : 0;
}

/** Whether `type` is a list of what TypeScript has one of in two places: of structs, of lists. */
function hasObjects(type: PType): boolean {
    return type.k === "list" && (type.of.k === "struct" || type.of.k === "list");
}

/** Whether `list` has an item at `at`. */
function inList({ code, count = `${code}.count` }: Pick<Value, "code" | "count">, at: string): string {
    if (/[?&|^<>=]/.test(at)) at = `(${at})`; // (What is held together less than a comparison is)
    return /^\d+$/.test(at) ? `(${count} > ${at})` : `(${at} >= 0 && ${at} < ${count})`;
}

/** Whether `node` is asked for whether it has a value: `if (slot)`, `slot === undefined`, `slot ?? other`, `slot?.count`. */
function asksWhether(node: ts.Expression): boolean {
    if (asksBefore(node)) return true;
    while (ts.isParenthesizedExpression(node.parent)) node = node.parent;
    const up = node.parent;
    if (ts.isPrefixUnaryExpression(up)) return up.operator === ts.SyntaxKind.ExclamationToken;
    if (ts.isIfStatement(up) || ts.isWhileStatement(up) || ts.isDoStatement(up)) return up.expression === node;
    if (ts.isConditionalExpression(up) || ts.isForStatement(up)) return up.condition === node;
    if (!ts.isBinaryExpression(up)) return false;
    const op = up.operatorToken.kind;
    return op === ts.SyntaxKind.AmpersandAmpersandToken || op === ts.SyntaxKind.BarBarToken || (op === ts.SyntaxKind.QuestionQuestionToken || op === ts.SyntaxKind.QuestionQuestionEqualsToken) && up.left === node
        || isEquality(op) && !!nothing(up.left === node ? up.right : up.left);
}

/** What a constructor can't do with the page's, `uses document`, and where to do it. */
function constructorCant({ said, local }: Use, cls: string): string {
    const [, does, what] = /^(\w+?)s (.*)$/s.exec(said.replace(/ \([^()]*:\d+\)$/, "").replace(/, a @local field$/, "")) ?? ["", "use", said];
    const where = !local ? "in a @view" : local.declared ? "where it's declared" : `in ${madeIn(local.holds, cls)}`;
    if (local?.sets && what === local.name) return `A constructor can't set ${what}, it's this machine's. Set it ${where}.`;
    if (local && what === local.name) return `A constructor can't use ${what}, it's this machine's. ${instead(local.holds, `Use it ${where}.`)}`;
    return `A constructor can't ${does} ${what}. ${does![0]!.toUpperCase()}${does!.slice(1)} it ${where}.`;
}

/** Whether a list's method `name` sorts it: `sort`, `toSorted`. The others turn it round. */
function sorts(name: string): boolean {
    return name === "sort" || name === "toSorted";
}

/** `node` without the `!`s that say it has a value: in `this.best! ?? 3` it's asked for it all the same. */
function unsaid(node: ts.Expression): ts.Expression {
    let at = node;
    while (ts.isParenthesizedExpression(at)) at = at.expression;
    return ts.isNonNullExpression(at) ? unsaid(at.expression) : node;
}

/** Whether `node` is asked for which of true, false and nothing it is: `armed === false`, `armed ?? true`. */
function asksWhich(node: ts.Expression): boolean {
    while (ts.isParenthesizedExpression(node.parent)) node = node.parent;
    const up = node.parent, op = ts.isBinaryExpression(up) ? up.operatorToken.kind : undefined;
    return op !== undefined && (isEquality(op) || (op === ts.SyntaxKind.QuestionQuestionToken || op === ts.SyntaxKind.QuestionQuestionEqualsToken) && (up as ts.BinaryExpression).left === node);
}

/** Whether `node` is what a `?.` asks about: `this.path` of `this.path?.length`. */
function asksBefore(node: ts.Expression): boolean {
    while (ts.isParenthesizedExpression(node.parent)) node = node.parent;
    const up = node.parent;
    return (ts.isPropertyAccessExpression(up) || ts.isElementAccessExpression(up)) && up.expression === node && !!up.questionDotToken;
}

/** `a ?? b`, `a || b` and `a && b`, which are one of the two. */
function isEitherOf(node: ts.Expression): boolean {
    return ts.isBinaryExpression(node) && [ts.SyntaxKind.QuestionQuestionToken, ts.SyntaxKind.BarBarToken, ts.SyntaxKind.AmpersandAmpersandToken].includes(node.operatorToken.kind);
}

/** Whether a struct's field has only whole numbers, by what all that make one give it (objects.ts). */
function saysWhole(field: ts.Node): boolean {
    return ts.isPropertySignature(field) && isSaidWhole(field.type);
}

/** Whether an object may be written without the field `node`: `aim?: Vec3`. */
export function maySkip(node: ts.Node): boolean {
    return (ts.isPropertySignature(node) || ts.isPropertyDeclaration(node) || ts.isParameter(node)) && !!node.questionToken;
}

/** An enum's value as the number it is, and any other as it is. */
function counted(value: Value): Value {
    return isEnum(value.type) && !value.optional ? { code: `int(${value.code})`, type: INT, missing: value.missing } : value;
}

function isNumber(type: PType): boolean {
    return type.k === "float" || type.k === "int";
}

function isBitwise(op: ts.SyntaxKind): boolean {
    return [ts.SyntaxKind.AmpersandToken, ts.SyntaxKind.BarToken, ts.SyntaxKind.CaretToken, ts.SyntaxKind.LessThanLessThanToken,
            ts.SyntaxKind.GreaterThanGreaterThanToken].includes(op);
}

function isVector(type: PType): boolean {
    return type.k === "vec2" || type.k === "vec3";
}

function opMethod(op: ts.SyntaxKind): string {
    switch (op) {
    case ts.SyntaxKind.PlusToken: return "add";
    case ts.SyntaxKind.MinusToken: return "sub";
    case ts.SyntaxKind.AsteriskToken: return "scale";
    case ts.SyntaxKind.SlashToken: return "div";
    default: return "equals";
    }
}

/** A number as Purr's float literal: the same 32-bit value, with a point so it's never an int. */
export function floatText(value: number): string {
    if (Object.is(value, -0)) return "-0.0";
    if (Math.abs(value) === Infinity) return value > 0 ? "3.4028235e38" : "-3.4028235e38"; // The largest float, as in simulated C#
    let text = String(value);
    // Large integers already have an exponent. toFixed preserves it, and appending .0 would corrupt it.
    if (/e\+/i.test(text)) return text;
    if (/e/i.test(text)) {
        text = value.toFixed(Math.min(100, Math.max(0, -Math.floor(Math.log10(Math.abs(value))) + 17)));
        text = text.replace(/(\.\d*?)0+$/, "$1").replace(/\.$/, ".0");
    }
    return /[.]/.test(text) ? text : `${text}.0`;
}

/** The text a string literal or a template with no `${}` holds, or null for anything else. */
export function textOf(node: ts.Expression): string | null {
    while (ts.isParenthesizedExpression(node)) node = node.expression;
    return ts.isStringLiteral(node) || ts.isNoSubstitutionTemplateLiteral(node) ? node.text : null;
}

/** Text as Purr's literal: its escapes are \", \\, \n, \r and \t; other control characters it can't write. */
export function purrText(text: string): string | null {
    let out = "";
    for (const c of text) {
        const code = c.codePointAt(0)!;
        if (c === "\"" || c === "\\") out += `\\${c}`;
        else if (c === "\n") out += "\\n";
        else if (c === "\r") out += "\\r";
        else if (c === "\t") out += "\\t";
        else if (code < 0x20 || code === 0x7f || (code >= 0xd800 && code <= 0xdfff)) return null;
        else out += c;
    }
    return `"${out}"`;
}

/** A type's zero as Purr writes it, for an element of a list written out. */
export function zeroOf(type: PType): string {
    switch (type.k) {
    case "maybe": return "null";
    case "int": return "0";
    case "float": return "0.0";
    case "bool": return "false";
    case "text": return "\"\"";
    default: return "default";
    }
}

/** ...as a value that is there, where a place may have none and `default` would say that: null where Purr has no such words. */
export function typedZero(type: PType): string | null {
    switch (type.k) {
    case "vec2": return "float2(0, 0)";
    case "vec3": return "float3(0, 0, 0)";
    case "int3": return "int3(0, 0, 0)";
    case "list": case "map": case "set": return "[]";
    case "struct": case "shared": case "geoMesh": case "geoBounds": return `${purrType(type)} { }`;
    default: return zeroOf(type) === "default" ? null : zeroOf(type);
    }
}

/** Functions the lowering's code calls where TypeScript's meaning takes more than one of Purr's: written once. */
export const SUPPORT: Readonly<Record<string, readonly string[]>> = {
    // A type's zero where `default` would say there is no value
    purrZero: ["T purrZero<T>() { return default; }"],
    purrTextOr: ['string purrTextOr<T>(T? x, string none) { return x == null ? none : $"{x!}"; }'],
    // What a list has at a place that takes a call to work out. The place comes first, unless the list takes one too
    purrAt: ["T? purrAt<T>(int at, List<T> list) { return at >= 0 && at < list.count ? list[at] : null; }"],
    purrItemOf: ["T purrItemOf<T>(List<T> list, int at) { return list[at]; }"],
    purrAtOf: ["T? purrAtOf<T>(List<T> list, int at) { return at >= 0 && at < list.count ? list[at] : null; }"],
    // === of what may be missing: nothing is equal to nothing alone
    purrRan: ["bool purrRan<T>(T ran, bool answer) { return answer; }"],
    purrSame: ["bool purrSame<T>(T? a, T? b) { return a == null || b == null ? (a == null) == (b == null) : a! == b!; }"],
    purrBoth: ["bool purrBoth<T>(T? a, T? b) { return a != null && b != null && a! == b!; }"],
    purrIs: ["bool purrIs<T>(T? a, T b) { return a != null && a! == b; }"],
    purrWhole: ["int? purrWhole<T>(T? x) { return x == null ? null : int(x!); }"],
    purrFloat: ["float? purrFloat(int? x) { return x == null ? null : float(x!); }"],
    // `x | 0`
    purrCut: ["int purrCut(float x) { return Math.Abs(x) < 2147483648.0 ? int(x) : int(long(x % 4294967296.0)); }"],
    // A number in a condition: 0 is false, and so is NaN, which is equal to nothing
    purrTrue: ["bool purrTrue(float x) { return x != 0.0 && x == x; }"],
    ...WRITES_SUPPORT,
    ...TRUTH_SUPPORT,
    ...WHEEL_SUPPORT,
    ...OBSTACLE_SUPPORT,
    ...LINK_SUPPORT,
    ...THREE_SUPPORT,
    // The page's camera (PurrPageCamera, written by the page each frame) asked about a place on the screen: in clip
    // space z goes from -1 at the near plane to 1 at the far one, as WebGL's and Three.js's
    purrRay: [
        "struct PurrRay { float3 origin; float3 direction; }",
        "float3 purrClipToWorld(PurrPageCamera camera, float2 screenPoint, float z)",
        "{",
        "    float2 size = Math.Max(camera.screen, float2(1.0, 1.0));",
        "    float4 clip = float4(screenPoint.x / size.x * 2.0 - 1.0, screenPoint.y / size.y * 2.0 - 1.0, z, 1.0);",
        "    float4 world = Math.Mul(float4x4(camera.toWorld0, camera.toWorld1, camera.toWorld2, camera.toWorld3), clip);",
        "    if (world.w == 0.0) return float3(world.x, world.y, world.z);",
        "    return float3(world.x, world.y, world.z) / world.w;",
        "}",
        "PurrRay purrPointerRay(PurrPageCamera camera, float2 screenPoint)",
        "{",
        "    float3 near = purrClipToWorld(camera, screenPoint, -1.0);",
        "    float3 far = purrClipToWorld(camera, screenPoint, 1.0);",
        "    return PurrRay { origin = near, direction = Math.Normalize(far - near) };",
        "}",
        "float3 purrScreenToWorld(PurrPageCamera camera, float2 screenPoint, float depth)",
        "{",
        "    PurrRay ray = purrPointerRay(camera, screenPoint);",
        "    float along = Math.Dot(ray.direction, camera.forward);",
        "    if (along == 0.0) return ray.origin;",
        "    return ray.origin + ray.direction * ((depth - Math.Dot(ray.origin - camera.position, camera.forward)) / along);",
        "}",
        // Where the ray meets the level plane at `height`, ahead of its origin; null where it never does (level with the
        // plane, pointing away from it, or no camera yet), as Unity's Plane.Raycast
        "float3? purrRayAtHeight(PurrRay ray, float height)",
        "{",
        "    if (ray.direction.y == 0.0) return null;",
        "    float along = (height - ray.origin.y) / ray.direction.y;",
        "    if (along < 0.0) return null;",
        "    return ray.origin + ray.direction * along;",
        "}",
    ],
    purrVisSetGroup: [
        "void purrVisSetGroup(mut World world, Entity e, VisibilityGroup g)",
        "{",
        "    Expected(e);",
        "    if (world.Has<Visibility>(e))",
        "    {",
        "        world.Edit<Visibility>(e, v) { v.group = g; }",
        "    }",
        "    else",
        "    {",
        "        e.PatchVisibility(Visibility { group = g });",
        "    }",
        "}",
    ],
    purrNavNearest: [
        "struct PurrNavNearest { bool found; int triangle; float3 point; }",
        "PurrNavNearest purrNavNearest(Navigation.NavMesh nav, float3 p, int mask)",
        "{",
        "    int tri = nav.Nearest(p, mask, out var pt);",
        "    return PurrNavNearest { found = tri >= 0, triangle = tri, point = pt };",
        "}",
    ],
    PurrNavHit: ["struct PurrNavHit { bool hit; float3 point; }"],
    PurrNavPath: ["struct PurrNavPath { Navigation.PathStatus status; List<float3> corners; }"],
    purrNavFindPath: [
        "PurrNavPath purrNavFindPath(Navigation.NavMesh nav, float3 from, float3 to, int mask)",
        "{",
        "    mut List<float3> corners = [];",
        "    Navigation.PathStatus st = nav.FindPath(from, to, mask, corners);",
        "    return PurrNavPath { status = st, corners = corners };",
        "}",
    ],
    purrGroundNearest: [
        "struct PurrNavGround { bool found; float3 point; }",
        "PurrNavGround purrGroundNearest(float3 p, int mask)",
        "{",
        "    bool there = Navigation.BakedNearest(\"\", p, mask, out var pt);",
        "    return PurrNavGround { found = there, point = pt };",
        "}",
    ],
    purrGroundPath: [
        "PurrNavPath purrGroundPath(float3 from, float3 to, int mask)",
        "{",
        "    mut List<float3> corners = [];",
        "    Navigation.PathStatus st = Navigation.BakedPath(\"\", from, to, mask, corners);",
        "    return PurrNavPath { status = st, corners = corners };",
        "}",
    ],
    purrGroundRaycast: [
        "PurrNavHit purrGroundRaycast(float3 from, float3 to, int mask)",
        "{",
        "    bool blocked = Navigation.BakedRaycast(\"\", from, to, mask, out var pt);",
        "    return PurrNavHit { hit = blocked, point = pt };",
        "}",
    ],
    purrNavRaycast: [
        "PurrNavHit purrNavRaycast(Navigation.NavMesh nav, float3 from, float3 to, int mask)",
        "{",
        "    bool blocked = nav.Raycast(from, to, mask, out var pt);",
        "    return PurrNavHit { hit = blocked, point = pt };",
        "}",
    ],
    purrRound: [
        "/// TypeScript's Math.round(x): the nearest whole number, up at a half. x + 0.5 would itself be rounded, up from just under one.",
        "float purrRound(float x)",
        "{",
        "    float low = Math.Floor(x);",
        "    return x - low < 0.5 ? low : low + 1.0;",
        "}",
    ],
    purrFloorDivide: [
        "/// TypeScript's Math.floor(a / b) of whole numbers: Purr's / goes toward 0, so one under 0 goes down.",
        "int purrFloorDivide(int a, int b)",
        "{",
        "    int whole = a / b;",
        "    return a % b != 0 && (a < 0) != (b < 0) ? whole - 1 : whole;",
        "}",
    ],
    purrCeilDivide: [
        "/// TypeScript's Math.ceil(a / b) of whole numbers: Purr's / goes toward 0, so one over 0 goes up.",
        "int purrCeilDivide(int a, int b)",
        "{",
        "    int whole = a / b;",
        "    return a % b != 0 && (a < 0) == (b < 0) ? whole + 1 : whole;",
        "}",
    ],
    purrTextSlice: [
        "/// TypeScript's text.slice(start, end): a start or an end under 0 counts from the end.",
        "string purrTextSlice(string text, int start, int end)",
        "{",
        "    int count = text.length;",
        "    int from = start < 0 ? Math.Max(count + start, 0) : Math.Min(start, count);",
        "    int to = end < 0 ? Math.Max(count + end, 0) : Math.Min(end, count);",
        "    return text.Substring(from, Math.Max(to - from, 0));",
        "}",
    ],
    purrSplit: [
        "/// TypeScript's text.split(by): each character where `by` is empty.",
        "List<string> purrSplit(string text, string by)",
        "{",
        "    if (by != \"\") return text.Split(by);",
        "    mut List<string> all = [];",
        "    foreach (var c in text) all.Add(\"\" + c);",
        "    return all;",
        "}",
    ],
    purrPadding: [
        "/// What goes beside `text` to have `width` characters.",
        "string purrPadding(string text, int width, string fill)",
        "{",
        "    int more = width - text.length;",
        "    return more <= 0 || fill == \"\" ? \"\" : fill.Repeat(more / fill.length + 1).Substring(0, more);",
        "}",
    ],
    purrPadStart: ["string purrPadStart(string text, int width, string fill) { return purrPadding(text, width, fill) + text; }"],
    purrPadEnd: ["string purrPadEnd(string text, int width, string fill) { return text + purrPadding(text, width, fill); }"],
    purrPlaces: [
        "/// 0, 1 and on to count - 1, as TypeScript's Array(count).keys().",
        "List<int> purrPlaces(int count)",
        "{",
        "    mut List<int> all = [];",
        "    for (mut int i = 0; i < count; i++) all.Add(i);",
        "    return all;",
        "}",
    ],
    purrNoNames: ["List<string> purrNoNames() { return []; }"],
    purrLetter: ['string? purrLetter(string text, int at) { return at >= 0 && at < text.length ? "" + text[at] : null; }'],
    purrLetters: [
        "/// The characters that TypeScript's for (const c of text) goes over.",
        "List<string> purrLetters(string text)",
        "{",
        "    mut List<string> all = [];",
        '    for (mut int i = 0; i < text.length; i++) all.Add("" + text[i]);',
        "    return all;",
        "}",
    ],
    purrFlat: [
        "/// The items of every list in `lists`, in one.",
        "List<purrItem> purrFlat<purrItem>(List<List<purrItem>> lists)",
        "{",
        "    mut List<purrItem> all = [];",
        "    foreach (List<purrItem> one in lists) foreach (purrItem item in one) all.Add(item);",
        "    return all;",
        "}",
    ],
    purrSlice: [
        "/// TypeScript's all.slice(start, end): a start or an end under 0 counts from the end.",
        "List<purrItem> purrSlice<purrItem>(int start, int end, List<purrItem> all)",
        "{",
        "    int count = all.count;",
        "    int from = start < 0 ? Math.Max(count + start, 0) : start;",
        "    int to = end < 0 ? count + end : Math.Min(end, count);",
        "    mut List<purrItem> some = [];",
        "    for (mut int i = from; i < to; i++) some.Add(all[i]);",
        "    return some;",
        "}",
    ],
    purrJoinText: [
        "/// TypeScript's all.join(between).",
        "string purrJoinText(string between, List<string> all)",
        "{",
        '    mut string text = "";',
        "    for (mut int i = 0; i < all.count; i++) text = i == 0 ? all[i] : text + between + all[i];",
        "    return text;",
        "}",
    ],
    purrJoined: [
        "/// TypeScript's [...all, ...more].",
        "List<purrItem> purrJoined<purrItem>(List<purrItem> all, List<purrItem> more)",
        "{",
        `    mut List<purrItem> joined = all${saidCopy};`,
        "    foreach (var item in more) joined.Add(item);",
        "    return joined;",
        "}",
    ],
    purrFloats: [
        "List<float> purrFloats(List<int> all)",
        "{",
        "    mut List<float> floats = [];",
        "    foreach (var item in all) floats.Add(float(item));",
        "    return floats;",
        "}",
    ],
    purrInts: [
        "/// A list of numbers that are all whole.",
        "List<int> purrInts(List<float> all)",
        "{",
        "    mut List<int> ints = [];",
        "    foreach (var item in all) ints.Add(int(item));",
        "    return ints;",
        "}",
    ],
    purrMostOf: [
        "/// TypeScript's Math.max(...all), which has a value.",
        "purrItem purrMostOf<purrItem>(List<purrItem> all)",
        "{",
        "    mut purrItem most = all[0];",
        "    foreach (var item in all) most = Math.Max(most, item);",
        "    return most;",
        "}",
    ],
    purrLeastOf: [
        "/// TypeScript's Math.min(...all), which has a value.",
        "purrItem purrLeastOf<purrItem>(List<purrItem> all)",
        "{",
        "    mut purrItem least = all[0];",
        "    foreach (var item in all) least = Math.Min(least, item);",
        "    return least;",
        "}",
    ],
    purrInside: [
        "List<Entity> purrInside(Physics physics, Entity sensor)",
        "{",
        "    if (physics.Inside(sensor, out var found)) return found;",
        "    return [];",
        "}",
    ],
    // What a joint breaks past, its options' 0 being one that never does
    purrBreaksPast: [
        "float purrBreaksPast(float force)",
        "{",
        "    return force > 0 ? force : 3.4028235e38;",
        "}",
    ],
    // 3D CharacterController wrappers
    purrMoveCharacter: [
        "int purrMoveCharacter(Physics physics, mut Body body, mut CharacterController controller, Capsule capsule, float3 motion, float dt)",
        "{",
        "    body.position = physics.Move(controller, capsule, body.position, motion, dt);",
        "    return controller.collisionFlags;",
        "}",
    ],
    purrSimpleMoveCharacter: [
        "bool purrSimpleMoveCharacter(Physics physics, mut Body body, mut CharacterController controller, Capsule capsule, float3 speed, float dt)",
        "{",
        "    body.position = physics.SimpleMove(controller, capsule, body.position, speed, dt);",
        "    return (controller.collisionFlags & 4) != 0;",
        "}",
    ],
    // 3D Physics (Box3D) query wrappers
    purrRaycast3D: [
        "RayHit purrRaycast3D(Physics physics, float3 from, float3 to, Body ignore, bool includeSensors, QueryFilter filter)",
        "{",
        "    if (physics.Raycast(from, to, out var hit, ignore, includeSensors, filter)) return hit;",
        "    return default;",
        "}",
    ],
    purrRaycastAll3D: [
        "List<RayHit> purrRaycastAll3D(Physics physics, float3 from, float3 to, Body ignore, bool includeSensors, QueryFilter filter)",
        "{",
        "    if (physics.RaycastAll(from, to, out var hits, ignore, includeSensors, filter)) return hits;",
        "    return [];",
        "}",
    ],
    ...Object.fromEntries(["Box", "Sphere", "Capsule"].flatMap(shape => [
        [`purrCast${shape}3D`, [
            `RayHit purrCast${shape}3D(Physics physics, ${shape} shape, float3 from, quaternion rotation, float3 to, Body ignore, bool includeSensors, bool includeStart, QueryFilter filter)`,
            "{",
            "    if (physics.Cast(shape, from, rotation, to, out var hit, ignore, includeSensors, includeStart, filter)) return hit;",
            "    return default;",
            "}",
        ]],
        [`purrCastAll${shape}3D`, [
            `List<RayHit> purrCastAll${shape}3D(Physics physics, ${shape} shape, float3 from, quaternion rotation, float3 to, Body ignore, bool includeSensors, QueryFilter filter)`,
            "{",
            "    if (physics.CastAll(shape, from, rotation, to, out var hits, ignore, includeSensors, filter)) return hits;",
            "    return [];",
            "}",
        ]],
        [`purrOverlap${shape}3D`, [
            `List<Entity> purrOverlap${shape}3D(Physics physics, ${shape} shape, float3 at, quaternion rotation, bool includeSensors, QueryFilter filter)`,
            "{",
            "    if (physics.Overlap(shape, at, rotation, out var found, includeSensors, filter)) return found;",
            "    return [];",
            "}",
        ]],
    ])),
    purrSweep3D: [
        "RayHit purrSweep3D(Physics physics, Body body, float3 way, bool includeSensors, bool includeStart)",
        "{",
        "    if (physics.Cast(body, way, out RayHit hit, includeSensors, includeStart)) return hit;",
        "    return default;",
        "}",
    ],
    purrSweepAll3D: [
        "List<RayHit> purrSweepAll3D(Physics physics, Body body, float3 way, bool includeSensors, bool includeStart)",
        "{",
        "    if (physics.CastAll(body, way, out List<RayHit> hits, includeSensors, includeStart)) return hits;",
        "    return [];",
        "}",
    ],
    purrSweepBy3D: [
        "RayHit purrSweepBy3D(Physics physics, Body body, float3 way, QueryFilter filter, bool includeSensors, bool includeStart)",
        "{",
        "    if (physics.Cast(body, way, out RayHit hit, filter, includeSensors, includeStart)) return hit;",
        "    return default;",
        "}",
    ],
    purrSweepAllBy3D: [
        "List<RayHit> purrSweepAllBy3D(Physics physics, Body body, float3 way, QueryFilter filter, bool includeSensors, bool includeStart)",
        "{",
        "    if (physics.CastAll(body, way, out List<RayHit> hits, filter, includeSensors, includeStart)) return hits;",
        "    return [];",
        "}",
    ],
    purrBodyAt3D: [
        "Body purrBodyAt3D(Body body, float3 position)",
        "{",
        "    mut var there = body;",
        "    there.position = position;",
        "    return there;",
        "}",
    ],
    purrBodyTurned3D: [
        "Body purrBodyTurned3D(Body body, quaternion rotation)",
        "{",
        "    mut var turned = body;",
        "    turned.rotation = rotation;",
        "    return turned;",
        "}",
    ],
    // 2D Physics (Box2D) query wrappers
    purrRaycast2D: [
        "RayHit purrRaycast2D(Physics physics, float2 from, float2 to, Body ignore, bool includeSensors, QueryFilter filter)",
        "{",
        "    if (physics.Raycast(from, to, out var hit, ignore, includeSensors, filter)) return hit;",
        "    return default;",
        "}",
    ],
    purrRaycastAll2D: [
        "List<RayHit> purrRaycastAll2D(Physics physics, float2 from, float2 to, Body ignore, bool includeSensors, QueryFilter filter)",
        "{",
        "    if (physics.RaycastAll(from, to, out var hits, ignore, includeSensors, filter)) return hits;",
        "    return [];",
        "}",
    ],
    ...Object.fromEntries(["Box", "Circle", "Capsule", "Polygon", "Segment"].flatMap(shape => [
        [`purrCast${shape}2D`, [
            `RayHit purrCast${shape}2D(Physics physics, ${shape} shape, float2 from, float angle, float2 to, Body ignore, bool includeSensors, QueryFilter filter, float skin)`,
            "{",
            "    if (physics.Cast(shape, from, angle, to, out var hit, ignore, includeSensors, filter, skin)) return hit;",
            "    return default;",
            "}",
        ]],
        [`purrCastAll${shape}2D`, [
            `List<RayHit> purrCastAll${shape}2D(Physics physics, ${shape} shape, float2 from, float angle, float2 to, Body ignore, bool includeSensors, QueryFilter filter, float skin)`,
            "{",
            "    if (physics.CastAll(shape, from, angle, to, out var hits, ignore, includeSensors, filter, skin)) return hits;",
            "    return [];",
            "}",
        ]],
    ])),
    ...Object.fromEntries(["Box", "Circle", "Capsule", "Polygon"].map(shape => [
        `purrOverlap${shape}2D`, [
            `List<Entity> purrOverlap${shape}2D(Physics physics, ${shape} shape, float2 at, float angle, bool includeSensors, QueryFilter filter)`,
            "{",
            "    if (physics.Overlap(shape, at, angle, out var found, includeSensors, filter)) return found;",
            "    return [];",
            "}",
        ],
    ])),
    purrSweep2D: [
        "RayHit purrSweep2D(Physics physics, Body body, float2 way, bool includeSensors, bool includeStart)",
        "{",
        "    if (physics.Cast(body, body.position, body.angle, way, out RayHit hit, includeSensors, includeStart)) return hit;",
        "    return default;",
        "}",
    ],
    purrSweepAll2D: [
        "List<RayHit> purrSweepAll2D(Physics physics, Body body, float2 way, bool includeSensors, bool includeStart)",
        "{",
        "    if (physics.CastAll(body, body.position, body.angle, way, out List<RayHit> hits, includeSensors, includeStart)) return hits;",
        "    return [];",
        "}",
    ],
    purrSweepBy2D: [
        "RayHit purrSweepBy2D(Physics physics, Body body, float2 way, QueryFilter filter, bool includeSensors, bool includeStart)",
        "{",
        "    if (physics.Cast(body, body.position, body.angle, way, out RayHit hit, filter, includeSensors, includeStart)) return hit;",
        "    return default;",
        "}",
    ],
    purrSweepAllBy2D: [
        "List<RayHit> purrSweepAllBy2D(Physics physics, Body body, float2 way, QueryFilter filter, bool includeSensors, bool includeStart)",
        "{",
        "    if (physics.CastAll(body, body.position, body.angle, way, out List<RayHit> hits, filter, includeSensors, includeStart)) return hits;",
        "    return [];",
        "}",
    ],
    purrBodyAt2D: [
        "Body purrBodyAt2D(Body body, float2 position)",
        "{",
        "    mut var there = body;",
        "    there.position = position;",
        "    return there;",
        "}",
    ],
    purrBodyTurned2D: [
        "Body purrBodyTurned2D(Body body, float angle)",
        "{",
        "    mut var turned = body;",
        "    turned.angle = angle;",
        "    return turned;",
        "}",
    ],
    purrOverlapPoint2D: [
        "List<Entity> purrOverlapPoint2D(Physics physics, float2 at, bool includeSensors, QueryFilter filter)",
        "{",
        "    if (physics.OverlapPoint(at, out var found, includeSensors, filter)) return found;",
        "    return [];",
        "}",
    ],
    // Lag-compensated (Rewind) 3D & 2D physics query wrappers
    purrRewindRaycast3D: [
        "RayHit purrRewindRaycast3D(Physics physics, ViewTime viewTime, float3 from, float3 to, Body ignore, bool includeSensors, QueryFilter filter)",
        "{",
        "    if (physics.Rewind(viewTime, out var rw) && rw.Raycast(from, to, out var hit, ignore, includeSensors, filter)) return hit;",
        "    return default;",
        "}",
    ],
    purrRewindRaycastAll3D: [
        "List<RayHit> purrRewindRaycastAll3D(Physics physics, ViewTime viewTime, float3 from, float3 to, Body ignore, bool includeSensors, QueryFilter filter)",
        "{",
        "    if (physics.Rewind(viewTime, out var rw) && rw.RaycastAll(from, to, out var hits, ignore, includeSensors, filter)) return hits;",
        "    return [];",
        "}",
    ],
    ...Object.fromEntries(["Box", "Sphere", "Capsule"].flatMap(shape => [
        [`purrRewindCast${shape}3D`, [
            `RayHit purrRewindCast${shape}3D(Physics physics, ViewTime viewTime, ${shape} shape, float3 from, quaternion rotation, float3 to, Body ignore, bool includeSensors, bool includeStart, QueryFilter filter)`,
            "{",
            "    if (physics.Rewind(viewTime, out var rw) && rw.Cast(shape, from, rotation, to, out var hit, ignore, includeSensors, includeStart, filter)) return hit;",
            "    return default;",
            "}",
        ]],
        [`purrRewindCastAll${shape}3D`, [
            `List<RayHit> purrRewindCastAll${shape}3D(Physics physics, ViewTime viewTime, ${shape} shape, float3 from, quaternion rotation, float3 to, Body ignore, bool includeSensors, QueryFilter filter)`,
            "{",
            "    if (physics.Rewind(viewTime, out var rw) && rw.CastAll(shape, from, rotation, to, out var hits, ignore, includeSensors, filter)) return hits;",
            "    return [];",
            "}",
        ]],
        [`purrRewindOverlap${shape}3D`, [
            `List<Entity> purrRewindOverlap${shape}3D(Physics physics, ViewTime viewTime, ${shape} shape, float3 at, quaternion rotation, bool includeSensors, QueryFilter filter)`,
            "{",
            "    if (physics.Rewind(viewTime, out var rw) && rw.Overlap(shape, at, rotation, out var found, includeSensors, filter)) return found;",
            "    return [];",
            "}",
        ]],
    ])),
    purrRewindRaycast2D: [
        "RayHit purrRewindRaycast2D(Physics physics, ViewTime viewTime, float2 from, float2 to, Body ignore, bool includeSensors, QueryFilter filter)",
        "{",
        "    if (physics.Rewind(viewTime, out var rw) && rw.Raycast(from, to, out var hit, ignore, includeSensors, filter)) return hit;",
        "    return default;",
        "}",
    ],
    purrRewindRaycastAll2D: [
        "List<RayHit> purrRewindRaycastAll2D(Physics physics, ViewTime viewTime, float2 from, float2 to, Body ignore, bool includeSensors, QueryFilter filter)",
        "{",
        "    if (physics.Rewind(viewTime, out var rw) && rw.RaycastAll(from, to, out var hits, ignore, includeSensors, filter)) return hits;",
        "    return [];",
        "}",
    ],
    ...Object.fromEntries(["Box", "Circle", "Capsule", "Polygon", "Segment"].flatMap(shape => [
        [`purrRewindCast${shape}2D`, [
            `RayHit purrRewindCast${shape}2D(Physics physics, ViewTime viewTime, ${shape} shape, float2 from, float angle, float2 to, Body ignore, bool includeSensors, QueryFilter filter, float skin)`,
            "{",
            "    if (physics.Rewind(viewTime, out var rw) && rw.Cast(shape, from, angle, to, out var hit, ignore, includeSensors, filter, skin)) return hit;",
            "    return default;",
            "}",
        ]],
        [`purrRewindCastAll${shape}2D`, [
            `List<RayHit> purrRewindCastAll${shape}2D(Physics physics, ViewTime viewTime, ${shape} shape, float2 from, float angle, float2 to, Body ignore, bool includeSensors, QueryFilter filter, float skin)`,
            "{",
            "    if (physics.Rewind(viewTime, out var rw) && rw.CastAll(shape, from, angle, to, out var hits, ignore, includeSensors, filter, skin)) return hits;",
            "    return [];",
            "}",
        ]],
    ])),
    ...Object.fromEntries(["Box", "Circle", "Capsule", "Polygon"].map(shape => [
        `purrRewindOverlap${shape}2D`, [
            `List<Entity> purrRewindOverlap${shape}2D(Physics physics, ViewTime viewTime, ${shape} shape, float2 at, float angle, bool includeSensors, QueryFilter filter)`,
            "{",
            "    if (physics.Rewind(viewTime, out var rw) && rw.Overlap(shape, at, angle, out var found, includeSensors, filter)) return found;",
            "    return [];",
            "}",
        ],
    ])),
    purrRewindOverlapPoint2D: [
        "List<Entity> purrRewindOverlapPoint2D(Physics physics, ViewTime viewTime, float2 at, bool includeSensors, QueryFilter filter)",
        "{",
        "    if (physics.Rewind(viewTime, out var rw) && rw.OverlapPoint(at, out var found, includeSensors, filter)) return found;",
        "    return [];",
        "}",
    ],
};

function animatorHash(name: string): number {
    const bytes = new TextEncoder().encode(name);
    let crc = 0xFFFFFFFF;
    for (const b of bytes) {
        crc ^= b;
        for (let k = 0; k < 8; k++) {
            crc = (crc & 1) !== 0 ? (crc >>> 1) ^ 0xEDB88320 : crc >>> 1;
        }
    }
    return (~crc) | 0;
}

export function intText(h: number): string {
    return h === -2147483648 ? "(-2147483647 - 1)" : String(h);
}

/** What does the work of a physics component's method that isn't there: other engines' names (`addForce`) are fields here. */
function fieldsInstead(dim: PhysicsDim, component: string, object: string, method: string): string {
    const fields = Object.keys(physicsComponentSpec(dim, component)?.fields ?? {});
    const word = method.toLowerCase();
    const near = /torque|angularimpulse/.test(word) ? ["torque", "angularImpulse", "turn"]
        : /force|impulse/.test(word) ? ["force", "impulse"]
        : fields.filter(f => word.includes(f.toLowerCase()));
    const found = near.filter(f => fields.includes(f));
    return found.length ? `Set ${found.map(f => `${object}.${f}`).join(" or ")}.` : `It has ${fields.join(", ")}.`;
}

function isComparison(op: ts.SyntaxKind): boolean {
    return op === ts.SyntaxKind.LessThanToken || op === ts.SyntaxKind.LessThanEqualsToken
        || op === ts.SyntaxKind.GreaterThanToken || op === ts.SyntaxKind.GreaterThanEqualsToken;
}

function isEquality(op: ts.SyntaxKind): boolean {
    return op === ts.SyntaxKind.EqualsEqualsEqualsToken || op === ts.SyntaxKind.ExclamationEqualsEqualsToken
        || op === ts.SyntaxKind.EqualsEqualsToken || op === ts.SyntaxKind.ExclamationEqualsToken;
}

/** What a message writes after `new`: a class of a family, as its root may be an interface or abstract. */
export function madeOf(struct: SimStruct): string {
    return struct.family?.kinds[0]?.cls.name ?? struct.name;
}

/** The class whose constructor runs for one of `plain`: its own, or the nearest above it with one. */
export function maker(plain: SimPlain | null): SimPlain | null {
    while (plain && !plain.maker) plain = plain.above;
    return plain;
}

/** The first wait in `node`. */
function awaitIn(node: ts.Node): ts.Node | undefined {
    return ts.isAwaitExpression(node) ? node : ts.isFunctionLike(node) ? undefined : ts.forEachChild(node, awaitIn);
}

/** Whether working `node` out runs code that may change something. */
function callsIn(node: ts.Node): boolean {
    return ts.isCallExpression(node) || ts.isAwaitExpression(node) || !!writes(node) || !!ts.forEachChild(node, callsIn);
}

/** `list.push(x)` and what else may make a list longer. */
function addsTo(n: ts.Node): boolean {
    return ts.isCallExpression(n) && ts.isPropertyAccessExpression(n.expression) && ["push", "splice"].includes(n.expression.name.text);
}

/** `list.push(x)`, which moves nothing that is in the list. */
function isPush(n: ts.Node): boolean {
    return ts.isCallExpression(n) && ts.isPropertyAccessExpression(n.expression) && n.expression.name.text === "push";
}

/** The block a variable is in, which it's gone after. */
function blockOf(node: ts.Node): ts.Node {
    while (!ts.isBlock(node) && !ts.isCaseBlock(node) && !ts.isFunctionLike(node)) node = node.parent;
    return node;
}

/** Whether a case's statements end in a line that says so, as Purr has every case end. */
function endsInJump(statements: ts.NodeArray<ts.Statement>): boolean {
    const last = statements[statements.length - 1];
    if (!last) return false;
    if (ts.isBreakStatement(last) || ts.isReturnStatement(last) || ts.isContinueStatement(last)) return true;
    return ts.isBlock(last) && endsInJump(last.statements);
}

/** "Hero.ts:12" */
function fileLine(node: ts.Node): string {
    return `${node.getSourceFile().fileName.replace(/^.*[\\/]/, "")}:${lineOf(node)}`;
}

/** Whether `e` is `Math.floor(...)` or another that gives a whole number. */
function isRoundedBy(e: ts.Expression): boolean {
    const at = skipOuter(e);
    return ts.isCallExpression(at) && /^Math\.(?:floor|ceil|round|trunc)$/.test(at.expression.getText());
}

/** `code`, a key before the `:` of a Map's literal, which a `?:` in it would end. */
function keyText(code: string): string {
    return /^(?:-?[\w.]+|"(?:[^"\\]|\\.)*")$/.test(code) ? code : `(${code})`;
}

/** `[]`, which says nothing of what it holds. */
function isEmptyList(node: ts.Expression): boolean {
    const e = skipOuter(node);
    return ts.isArrayLiteralExpression(e) && !e.elements.length;
}

/** What the place `left` is found by: `this.at` of `this.rows[this.at]!.hp` and of `this.ranks.get(this.at)!.hp`. */
function placesIn(left: ts.Expression): ts.Expression[] {
    const e = skipOuter(left);
    if (ts.isElementAccessExpression(e)) return [...placesIn(e.expression), e.argumentExpression];
    if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "get") return [...placesIn(e.expression.expression), ...e.arguments];
    return ts.isPropertyAccessExpression(e) ? placesIn(e.expression) : [];
}
