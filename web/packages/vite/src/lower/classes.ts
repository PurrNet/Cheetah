// Reads the simulated classes of a program: each class that extends
// @purrnet/cheetah's Simulated or Input, its fields and methods, with what's refused at its place.

import type { Shared } from "../shared.js";
import ts from "@typescript/typescript6";
import { extended, wasWritten } from "./accessors.js";
import { fieldAbove, isNarrower, typeAbove } from "./again.js";
import { Anys } from "./anys.js";
import { bare } from "./changes.js";
import { pairsOf } from "./filled.js";
import { skipOuter } from "./lost.js";
import {
    animatedClasses,
    parseAnimatorController,
    sanitizeIdent,
    type AnimatorUse,
    type SimAnimatorController,
} from "./animator.js";
import { NAV_PARTS, navNamed } from "./agents.js";
import { isGiven } from "./gives.js";
import { isConstant } from "./helpers.js";
import { Families, isNull, type Declared, type Runs } from "./families.js";
import { Nones } from "./nones.js";
import { whyNameless } from "./objects.js";
import { Outside } from "./outside.js";
import { written } from "./sharing.js";
import { isNothing, listPicked, mapCopied, orNothing, pickedBy, pickOf, placeIn, sourcesOf } from "./picks.js";
import { isAll, listed, literalType } from "./literals.js";
import {
    ANIMATOR, ANIM_STATE_INFO, ANIM_TRANSITION_INFO, AUDIENCE, BODY_TYPE, BOOL, CAR_DRIVE, CHUNK, FLOAT, GEO_BOUNDS, GEO_MESH, INT, INT3, LINK_DATA, LINK_SETTINGS, NAV_GROUND, NAV_HIT, NAV_MESH, NAV_NEAREST, NAV_PATH, OBSTACLE_SETTINGS, PLAYER, PLAYER_CAMERA, QUAT, TEXT, VEC2, VEC3, VISIBILITY_GROUP, VOID,
    articled, CARRIED, docOf, filterOf, isEnum, OWN_ENUMS, ownEnumNamed, PACKAGE, FunctionNames, problemAt, purrType, purrWord, RESERVED, sameKept, sameType, schemaName, spoken,
    holdsText, holdsPart, isNav, isNavSlot, NAV, navSlot, WHEEL,
    type MethodKind, type PType, type Problem, type SimTreeNode, type NavKind, type NavSlot, type SimClass, type SimEntity, type SimEntitySlot, type SimPlain, type SimStruct,
    type SimField, type SimMethod, type SimParam,
} from "./model.js";
import {
    PHYSICS2D_EVENTS, PHYSICS3D_EVENTS, physicsComponentFromOwn, physicsComponentSpec, type PhysicsDim,
} from "./physics.js";
import { fieldsOf, onlyHas } from "./joined.js";
import { bodyOf, instead, madeIn, PageTypes } from "./page-types.js";
import { isWheel, trackedStruct, WHEEL_STRUCTS, wheelsOf, wheelStruct, type PhysicsSlot } from "./wheels.js";
import { leftOut, noneIn, noneWritten, nothing, orNone, valueOf, type None } from "./maybe.js";
import { GrowingMap, GrowingSet } from "./growing.js";
import { BUILTIN, ENGINE, WORDS } from "./words.g.js";

// The page binds a class and a struct by its own name, so unlike a field's it can't be written otherwise in the game
const reservedType = (name: string) => BUILTIN.has(name) || ENGINE.has(name) || WORDS.has(name) || name === "Main";

/** What a struct declared in TypeScript holds: values, references, containers and other structs. */
const STRUCT_HOLDS: readonly string[] = ["float", "int", "bool", "vec2", "vec3", "int3", "quat", "player", "enum", "text", "list", "map", "set",
                                        "entity", "defined", "struct", "shared", "linkSettings", ...Object.keys(OWN_ENUMS)];

/** What an input's field can be marked, as Purr writes it, and what a late player's guessed input does with it. */
const GUESSES: ReadonlyMap<string, { readonly purr: NonNullable<SimField["guess"]>; readonly does: string }> = new Map([
    ["absolute", { purr: "Absolute", does: "keeps an @absolute field" }],
    ["dontExtrapolate", { purr: "DontExtrapolate", does: "sets a @dontExtrapolate one back to its default" }],
    ["accumulate", { purr: "Accumulate", does: "has an @accumulate one at zero" }],
]);

/** What @accumulate adds up. */
const ADDS_UP: ReadonlySet<string> = new Set(["float", "int", "bool", "vec2", "vec3", "int3"]);

/** Where @purrnet/cheetah's own declarations are: what a name of the game's code is checked against. */
export const OWN_FILE = /[\\/]cheetah[\\/](?:dist|src)[\\/](authoring|types|math|physics3d|physics2d|simulation|geometry|chunks|behavior-trees|animator|visibility|navigation|nav-agent|nav-obstacle|nav-link|avoidance|packets)\.(?:d\.ts|ts)$/;

/** ...and all of @purrnet/cheetah's: none of what it has is a page's by its type. */
const FRAMEWORK_FILE = /[\\/]cheetah[\\/](?:dist|src)[\\/][\w-]+\.(?:d\.ts|ts)$/;

/** Whether `node` is a getter, or a method that a simulated class's is read as. */
function isGetter(node: ts.Node): boolean {
    return ts.isGetAccessor(node) || wasWritten(node)?.as === "get";
}

/** Whether `node` is in a file of the game's own. */
function isGames(node: ts.Node): boolean {
    const file = node.getSourceFile();
    return !file.isDeclarationFile && !OWN_FILE.test(file.fileName) && !/[\\/]node_modules[\\/]/.test(file.fileName);
}

/** What names `type`: what its alias does, and what `Readonly<Cell>` is of. */
function nameOf(type: ts.Type): ts.Symbol | undefined {
    const { aliasSymbol: alias, aliasTypeArguments: given } = type;
    return alias?.name === "Readonly" && given?.length === 1 && alias.declarations?.[0]?.getSourceFile().isDeclarationFile ? nameOf(given[0]!) : alias ?? type.getSymbol();
}

/** What a variable names (Classes.named). `each`: one of those in `of`, which a loop goes over, or a copy of that: `for (const slot of [...this.bag])`. */
export interface NamedPlace {
    readonly of: ts.Expression;
    readonly each: boolean;
    readonly copied?: boolean;
    /** All that the variable is ever given, each one of one list's objects or nothing: `let best = null; for (const p of this.ps) if (...) best = p;`. `of` is then whichever it has. */
    readonly gets?: readonly ts.Expression[];
}

/** The name @purrnet/cheetah exports `symbol` as, or undefined for a symbol of anything else. */
export function ownName(checker: ts.TypeChecker, symbol: ts.Symbol | undefined): string | undefined {
    if (!symbol) return undefined;
    if (symbol.flags & ts.SymbolFlags.Alias) symbol = checker.getAliasedSymbol(symbol);
    const declaration = symbol.declarations?.[0];
    if (!declaration || !OWN_FILE.test(declaration.getSourceFile().fileName)) return undefined;
    // A member of a namespace (Events.PlayerJoined) is named by its namespace too
    const parent = (symbol as { parent?: ts.Symbol }).parent;
    if (parent && parent.flags & ts.SymbolFlags.Module && !(parent.flags & ts.SymbolFlags.ValueModule && parent.valueDeclaration && ts.isSourceFile(parent.valueDeclaration))) return `${parent.name}.${symbol.name}`;
    return symbol.name;
}

/** The package's own whose use says which physics a game has. */
const PHYSICS_NAMES: readonly string[] = ["Physics3D", "Physics2D", "PurrMeshCollider"];

/** Whether holdsSimulated may find something in a file of this text. */
export function mayHoldSimulated(text: string): boolean {
    return SIMULATED_TEXT.test(text) || /\bextends\b|@\s*[\w(/]/.test(text);
}

/** A file's text names what the lowering reads: a base of the framework's, a defined entity or an animator controller. */
const SIMULATED_TEXT = /\b(Simulated|Input|MatchEvent|defineEntity|AnimatorController)\b|@(?:simulate|shouldPredict|on|onChanged|command|viewCall|matchResult|native)\b/;

/**
 * A file the lowering reads: one SIMULATED_TEXT finds, or one whose top-level class extends a simulated class of
 * another file (`class Coin extends Pickup`), or that marks something by another name (`import { simulate as tick }`),
 * which names none of those words.
 */
export function holdsSimulated(checker: ts.TypeChecker, file: ts.SourceFile): boolean {
    if (SIMULATED_TEXT.test(file.text)) return true;
    if (!mayHoldSimulated(file.text)) return false;
    const marked = (node: ts.Node): boolean => ts.canHaveDecorators(node) && !!ts.getDecorators(node)?.some(d => markOf(checker, d)) || !!ts.forEachChild(node, n => marked(n) || undefined);
    if (file.statements.some(marked)) return true;
    for (const node of file.statements) {
        if (!ts.isClassDeclaration(node)) continue;
        const heritage = node.heritageClauses?.find(h => h.token === ts.SyntaxKind.ExtendsKeyword)?.types[0];
        if (!heritage) continue;
        for (let at = checker.getTypeAtLocation(heritage.expression).getConstructSignatures()[0]?.getReturnType(); at;) {
            const name = ownName(checker, at.getSymbol());
            if (name === "Simulated" || name === "Input" || name === "MatchEvent") return true;
            at = checker.getBaseTypes(at as ts.InterfaceType)[0];
            if (!at || !(at.flags & ts.TypeFlags.Object)) break;
        }
    }
    return false;
}

export const EVENTS = ["Started", "EarlySpawned", "Spawned", "Destroyed", "PlayerJoined", "PlayerLeft"] as const;

/** Events' that this machine hears with `@on(...) @local`: the rest are the match's alone. */
const HEARD = ["Spawned", "Destroyed", "PlayerJoined", "PlayerLeft", "Shown", "Hidden"];
/** What this machine alone hears: it starts or stops showing an entity. */
const SHOWN = ["Shown", "Hidden"];

/** The function a decorator is, `on` of `@(on)(Events.Started)`, and its call where it's handed something. */
function decoratorOf(decorator: ts.Decorator): { callee: ts.Expression; call: ts.CallExpression | null } {
    const expression = skipOuter(decorator.expression);
    return ts.isCallExpression(expression) ? { callee: skipOuter(expression.expression), call: expression } : { callee: expression, call: null };
}

/** What @purrnet/cheetah calls a decorator, whatever name the file has for it, or undefined for one of anything else. */
function markOf(checker: ts.TypeChecker, decorator: ts.Decorator): string | undefined {
    const own = (node: ts.Node | undefined) => node && ownName(checker, checker.getSymbolAtLocation(node));
    const known = own(decoratorOf(decorator).callee);
    if (known) return known;
    const is = checker.getResolvedSignature(decorator)?.declaration; // `const tick = simulate; ... @tick`
    return is && ts.isFunctionDeclaration(is) ? own(is.name) : undefined;
}

/** A decorator of @purrnet/cheetah's on a member: its name, and what it's handed. */
interface Mark {
    readonly name: string;
    readonly node: ts.Decorator;
    /** Whether it has parentheses after it. */
    readonly called: boolean;
    readonly args: readonly ts.Expression[];
}

/** What a constructor can't take: a part of an entity, which isn't there before it's made, and what only a method the match runs is handed. */
const ENTITYS_OWN: ReadonlySet<PType["k"]> = new Set(["physicsComp", "animator"]);
const NOT_MADE_WITH: ReadonlySet<PType["k"]> = new Set(["event", "input", "devices", "camera", "screen", "playerCamera", "obstacleSettings"]);

/** What a class extends, among @purrnet/cheetah's: what it is to the match. */
const BASES = { Simulated: "simulated", Input: "input", MatchEvent: "event" } as const;

/** A plain class as it is read. */
type Reading = { -readonly [K in keyof SimPlain]: SimPlain[K] } & { readonly has: Set<string>; readonly starts: Map<string, ts.Expression>; readonly kept: Set<string> };

export class Classes {
    readonly all: SimClass[] = [];
    /** Only enums referenced by the match, including imports from files with no simulated class. */
    readonly enums = new GrowingSet<ts.EnumDeclaration>();
    /** The structs the match's code names, by their declarations, in the order they were first named. */
    readonly structs = new GrowingMap<ts.TypeAliasDeclaration | ts.InterfaceDeclaration | ts.ClassDeclaration, SimStruct>();
    /** How many structs are being read (one names another), and those asked whether they hold themselves. */
    private structsOpen = 0;
    private readonly structsAsked = new Set<SimStruct>();
    readonly byNode = new Map<ts.ClassDeclaration, SimClass>();
    /** The plain classes under a base class or an interface, and what a call of their methods runs. */
    readonly families: Families;
    readonly pageTypes: PageTypes;
    readonly entities: SimEntity[] = [];
    readonly byEntityNode = new Map<ts.VariableDeclaration, SimEntity>();
    readonly animatorControllers: SimAnimatorController[] = [];
    readonly byAnimatorControllerNode = new Map<ts.VariableDeclaration, SimAnimatorController>();
    /** Each controller an entity of the match plays, by its Purr name: the classes on those entities. */
    private readonly animatorPlayers = new Map<string, Set<string>>();
    /** The names the match's code uses of an animator, each once where it's written. */
    readonly animatorUses = new Map<string, AnimatorUse>();
    readonly problems: Problem[] = [];
    /** Which physics package the game uses (3 = Box3D, 2 = Box2D), or null when none. */
    physics: PhysicsDim | null = null;
    /** First AST node that referenced Physics3D / Physics2D, used as origin for `using Box3D;` / `using Box2D;`. */
    physicsOrigin: ts.Node | null = null;
    parenting = false;
    /** The game names a Body's `layer`, `mask` or `group` anywhere, so every body says what its are (CollisionFilter). */
    usesLayers = false;
    /** ...and one is set as the game runs or by a spawn, which every collider of the body then follows (FiltersAsBody). */
    setsLayers = false;
    /** A Body's member that is BodySettings' is named (`body.force`, `body.lockRotationX`), so every 3D body has them. */
    usesBodySettings = false;
    usesAnimator = false;
    /** Which of PurrNavMeshAgent, PurrNavMeshObstacle and PurrNavMeshLink the game has anywhere. */
    readonly usesNav = new Set<NavKind>();
    /** Where the first of them is. */
    navOrigin: ts.Node | null = null;
    /** Whether the game's code sets an obstacle's `carving`, and each setting of one that has a hole, of one that's told of none, by what it does. */
    setsCarving = false;
    readonly carvingAsks = new Map<ts.Node, string>();
    /** Whether the game's code gives an object its ground (`Navigation.setGround`), and each line that asks for the match's, by what it does. */
    laysGround = false;
    readonly groundAsks = new Map<ts.Node, string>();
    /** Whether code gives anything an obstacle, and where it takes one away. */
    givesObstacles = false;
    readonly removesObstacles: ts.Node[] = [];
    /** ...and any links, and where it only takes them away. */
    givesLinks = false;
    readonly removesLinks: ts.Node[] = [];
    /** The members of a link that code sets anywhere, and what's wrong with one that's made unless code sets one of `unless`. */
    readonly setsLink = new Set<string>();
    readonly linkAsks = new Map<ts.Node, { readonly why: string; readonly unless: readonly string[] }>();
    private readonly pendingBehaviorTrees: { cls: SimClass; node: ts.PropertyDeclaration; name: string }[] = [];
    /** The static marked @matchResult, whose class declares it, and whether the lowered code sets it. */
    matchResult: SimField | null = null;
    private matchResultOf: SimClass | null = null;
    matchResultSet = false;
    /** The methods marked @after or @before, said once every class is read. */
    private readonly orders: { method: SimMethod; marks: Mark[] }[] = [];
    /** Each override of a @simulate or @on method, and what it replaces: an unmarked one runs where that does. */
    private readonly replaces = new Map<SimMethod, SimMethod>();
    readonly localCommands = new Map<ts.MethodDeclaration, { name: string; args: { name: string; type: string; values?: Record<string, number | string> }[]; isStatic: boolean }>();

    // Local console methods can also live on ordinary page classes. The checker resolves import aliases.
    private scanLocalCommands(file: ts.SourceFile): void {
        if (!file.text.includes("@")) return;
        for (const cls of file.statements) {
            if (!ts.isClassDeclaration(cls) || !cls.name) continue;
            for (const node of cls.members) {
                if (!ts.isMethodDeclaration(node) || !ts.isIdentifier(node.name)) continue;
                const decorators = ts.getDecorators(node);
                if (!decorators || decorators.length < 2) continue;
                const marks = decorators.map(d => ownName(this.checker, this.checker.getSymbolAtLocation(d.expression)));
                if (!marks.includes("command") || !marks.includes("local")) continue;
                const flags = ts.getCombinedModifierFlags(node);
                const signature = this.checker.getSignatureFromDeclaration(node);
                if (signature && !isAll(this.checker.getReturnTypeOfSignature(signature), ts.TypeFlags.Void | ts.TypeFlags.StringLike)) {
                    this.problems.push(problemAt("PTS0004", node, "Return void or a string for the console to display."));
                }
                if (marks.length !== 3 || !marks.includes("dev") || !node.body || node.asteriskToken ||
                    node.typeParameters || flags & ts.ModifierFlags.Async || node.parameters.length > 64) {
                    this.problems.push(problemAt("PTS0004", node, "Use @dev @command @local on a synchronous method without ownership or other decorators."));
                    continue;
                }
                const args = [];
                for (const p of node.parameters) {
                    const symbol = p.type && ts.isTypeReferenceNode(p.type) ? this.checker.getSymbolAtLocation(p.type.typeName) : undefined;
                    const own = ownName(this.checker, symbol);
                    const decl = symbol && (symbol.flags & ts.SymbolFlags.Alias ? this.checker.getAliasedSymbol(symbol) : symbol).declarations?.[0];
                    const kind = p.type?.kind;
                    let type = own === "i32" ? "int" : own === "f32" ? "float" : own === "Vec2" ? "float2" : own === "Vec3" ? "float3" :
                        kind === ts.SyntaxKind.NumberKeyword ? "double" : kind === ts.SyntaxKind.BooleanKeyword ? "bool" :
                        kind === ts.SyntaxKind.StringKeyword ? "string" : "";
                    const values: Record<string, number | string> = Object.create(null);
                    if (decl && ts.isEnumDeclaration(decl)) {
                        for (const member of decl.members) {
                            const value = this.checker.getConstantValue(member);
                            if (value !== undefined && ts.isIdentifier(member.name)) values[member.name.text] = value;
                        }
                        if (decl.members.length && Object.keys(values).length === decl.members.length)
                            type = decl.name.text + "=" + Object.keys(values).join(",");
                    }
                    if (!type || !ts.isIdentifier(p.name) || p.questionToken || p.initializer || p.dotDotDotToken) {
                        this.problems.push(problemAt("PTS0004", p, "Local commands take required number, f32, i32, boolean, string, Vec2, Vec3 or enum arguments. Remove sender and optional parameters."));
                        continue;
                    }
                    args.push({ name: p.name.text, type, ...(type.includes("=") ? { values } : {}) });
                }
                this.localCommands.set(node, { name: node.name.text, args, isStatic: !!(flags & ts.ModifierFlags.Static) });
            }
        }
    }

    /** The class each class under another extends, by its declaration, until every class is found. */
    private readonly above = new Map<SimClass, ts.ClassDeclaration>();

    /** What each method is as a function of Purr's. */
    readonly functions: FunctionNames;

    /** What a reference whose type doesn't say is where it names nothing. */
    readonly nones: Nones;

    /** The constants outside the classes. */
    readonly outside: Outside;

    private readonly anys: Anys;

    /** `files`: those with simulated code. `sources`: every file of the project's own, which may name a collider. */
    constructor(private readonly checker: ts.TypeChecker, private readonly files: readonly ts.SourceFile[], readonly shared: Shared,
                private readonly sources: readonly ts.SourceFile[] = files, readonly defines = true, readonly options: ts.CompilerOptions = { strict: true }) {
        this.functions = new FunctionNames(this.all);
        this.nones = new Nones(checker, sources, options);
        this.anys = new Anys(checker, sources);
        this.outside = new Outside(checker, sources, e => this.enumValue(e), cls => this.byNode.has(cls));
        this.families = new Families(checker, symbol => this.gamesNode(symbol), () => this.byNode.keys(), sources);
        this.pageTypes = new PageTypes(checker, isGames, ({ symbol }) => !!symbol && (!!this.classOf(symbol) || !!this.entityOf(symbol) || !!shared.name(checker, symbol)
            || !!symbol.declarations?.some(d => FRAMEWORK_FILE.test(d.getSourceFile().fileName))));
        for (const file of files) this.scanLocalCommands(file);
        // The classes first, so a field or defineEntity may name one declared after it
        for (const file of files) ts.forEachChild(file, node => this.find(file, node));
        this.link();
        // Top-level `export const Name = defineEntity({ ... })` bundles
        for (const file of files) ts.forEachChild(file, node => this.findEntity(file, node));
        // Scan files for Physics3D/Physics2D usage (e.g. queries/joints/gravity in methods) before ordering checks
        for (const file of files) this.scanPhysics(file, new Set(PHYSICS_NAMES));
        for (const file of files) this.scanBodies(file);
        // Those above a class first, so an override knows what it replaces
        const depth = (c: SimClass) => { let n = 0; for (let at = c.base; at; at = at.base) n++; return n; };
        for (const cls of [...this.all].sort((a, b) => depth(a) - depth(b))) this.read(cls);
        for (const file of files) ts.forEachChild(file, node => this.findAnimatorController(file, node));
        this.parseBehaviorTrees();
        this.scanMatchFeatures();
        this.order();
        for (const type of [...this.all, ...this.entities]) {
            const refuse = (message: string) => this.problems.push(problemAt("PTS0006", type.node.name ?? type.node, message));
            if (reservedType(type.name))
                refuse(`${type.name} is reserved for the simulation's own use. Rename the class, like Game${type.name[0]!.toUpperCase()}${type.name.slice(1)}.`);
            else if (type.name.startsWith("purr_")) refuse(`A name that starts with purr_ is reserved. Rename ${type.name}, like GameActor.`);
            else if (!/^[a-zA-Z_][a-zA-Z_0-9]*$/.test(type.name))
                refuse(`Rename ${type.name} using ASCII letters, digits and underscores, like GameActor`);
        }
        const names = new Map<string, { file: string; kind: string }>();
        for (const cls of this.all) {
            const other = names.get(cls.name);
            if (other) {
                this.problems.push(problemAt("PTS0008", cls.node.name ?? cls.node,
                    `Two simulated classes are named ${cls.name} (here and in ${other.file}). Rename one.`));
            }
            names.set(cls.name, { file: cls.file.fileName, kind: "class" });
        }
        for (const ent of this.entities) {
            const other = names.get(ent.name);
            if (other) {
                this.problems.push(problemAt("PTS0008", ent.node.name,
                    `${ent.name} is already declared as a ${other.kind} in ${other.file}. Rename one.`));
            }
            names.set(ent.name, { file: ent.file.fileName, kind: "defineEntity" });
        }
    }

    private useNav(nav: NavKind, at: ts.Node): void {
        this.usesNav.add(nav);
        this.navOrigin ??= at;
    }

    /** Records that the game uses Physics3D or Physics2D; refuses mixing both in one game. */
    usePhysics(dim: PhysicsDim, at: ts.Node): void {
        if (this.physics === null) {
            this.physics = dim;
            this.physicsOrigin = at;
        } else if (this.physics !== dim) {
            this.problems.push(problemAt("PTS0004", at,
                `A game can't use both Physics${this.physics}D and Physics${dim}D. Pick one.`));
        }
    }

    enumOf(symbol: ts.Symbol | undefined): PType | undefined {
        if (!symbol) return undefined;
        if (symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        const decl = symbol.valueDeclaration;
        if (!decl) return undefined;
        const node = ts.isEnumMember(decl) ? decl.parent : ts.isEnumDeclaration(decl) ? decl : undefined;
        if (!node || node.getSourceFile().isDeclarationFile || OWN_FILE.test(node.getSourceFile().fileName)) return undefined;
        // enum Side { Left = "left" }: a text, in the match as on the page
        if (node.members.length && node.members.every(m => typeof this.checker.getConstantValue(m) === "string")) return TEXT;
        this.enums.add(node);
        return { k: "enum", of: node };
    }

    /** The declaration of a type that may be a struct: an alias, an interface or a plain class of the game's own, or one of @purrnet/cheetah's that is (ownStruct). */
    private structNode(symbol: ts.Symbol | undefined): ts.TypeAliasDeclaration | ts.InterfaceDeclaration | ts.ClassDeclaration | undefined {
        const decl = this.typeNode(symbol);
        return decl && (!ts.isClassDeclaration(decl) && this.ownStruct(decl) || isGames(decl)) ? decl : undefined;
    }

    /** The declaration of an alias, an interface or a class that is no simulated one, the game's or a library's. */
    private typeNode(symbol: ts.Symbol | undefined): ts.TypeAliasDeclaration | ts.InterfaceDeclaration | ts.ClassDeclaration | undefined {
        if (!symbol) return undefined;
        if (symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        let decl: ts.Node | undefined = symbol.declarations?.[0];
        // The object type an alias names has no name of its own: it is the alias's
        if (decl && ts.isTypeLiteralNode(decl) && ts.isTypeAliasDeclaration(decl.parent)) decl = decl.parent;
        if (!decl || (!ts.isTypeAliasDeclaration(decl) && !ts.isInterfaceDeclaration(decl) && !ts.isClassDeclaration(decl))) return undefined;
        return ts.isClassDeclaration(decl) && (!decl.name || !ts.isSourceFile(decl.parent) || this.byNode.has(decl)) ? undefined : decl;
    }

    /** As structNode, for the game's own only: asking about one of @purrnet/cheetah's gives the game no struct of it. */
    private gamesNode(symbol: ts.Symbol | undefined): ts.TypeAliasDeclaration | ts.InterfaceDeclaration | ts.ClassDeclaration | undefined {
        const decl = this.typeNode(symbol);
        return decl && isGames(decl) ? decl : undefined;
    }

    /** One of @purrnet/cheetah's values that is a struct of the match's (a TrackedTransform, a wheel's curve, spring or pose), by its declaration. */
    private ownStruct(node: ts.TypeAliasDeclaration | ts.InterfaceDeclaration): SimStruct | undefined {
        if (node.name.text === "TrackedTransform" && ownName(this.checker, this.checker.getSymbolAtLocation(node.name)) === "TrackedTransform") {
            const tracked = this.structs.get(node) ?? trackedStruct(node);
            this.structs.set(node, tracked);
            return tracked;
        }
        if (!Object.hasOwn(WHEEL_STRUCTS, node.name.text) || ownName(this.checker, this.checker.getSymbolAtLocation(node.name)) !== `Physics3D.${node.name.text}`) {
            return undefined;
        }
        const known = this.structs.get(node) ?? wheelStruct(node.name.text, node);
        this.structs.set(node, known);
        return known;
    }

    /** What the match keeps one of `type`'s values as, of a type that says which there are: `"idle" | "run"`, `-1 | 0 | 1 | null`. Undefined for any other. */
    private pickedOf(type: ts.Type, at: ts.Node): PType | null | undefined {
        const of = literalType(this.checker.getNonNullableType(type), symbol => this.enumOf(symbol)), none = of && noneIn(type);
        return none ? this.orNone(of!, none, at) : of;
    }

    /** The enum that an input could have for the texts it can't: `enum Action { Jump, Duck }`. */
    private enumFor(type: ts.Type, name: string): string | null {
        const texts = (type.isUnion() ? type.types : [type]).map(t => t.isStringLiteral() ? t.value : "");
        const names = texts.map(v => v.charAt(0).toUpperCase() + v.slice(1).replace(/[^\w$]+(\w?)/g, (_, c: string) => c.toUpperCase()));
        return names.every(n => /^[A-Za-z_$][\w$]*$/.test(n)) ? `enum ${type.aliasSymbol?.name ?? name.charAt(0).toUpperCase() + name.slice(1)} { ${names.join(", ")} }` : null;
    }

    /** The aliases that are being followed, and what each that was is. */
    private readonly followed = new GrowingMap<ts.TypeAliasDeclaration, PType | null | undefined>();

    /**
     * What another name for a type is: `type Kind = "idle" | "run"`, `type Seed = i32`, `type Team = Runner[]`. Undefined for one of an
     * object's fields or of several objects, which structOf has.
     */
    private aliased(symbol: ts.Symbol | undefined, node: ts.TypeNode, at: ts.Node): PType | null | undefined {
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        const alias = symbol?.declarations?.find(ts.isTypeAliasDeclaration);
        if (!alias || !isGames(alias)) return undefined;
        const picked = this.pickedOf(this.checker.getTypeAtLocation(node), at);
        if (picked !== undefined || alias.typeParameters) return picked;
        let type: ts.TypeNode = alias.type;
        while (ts.isParenthesizedTypeNode(type)) type = type.type;
        if (ts.isTypeLiteralNode(type) || ts.isIntersectionTypeNode(type)) return undefined;
        if (ts.isUnionTypeNode(type) && type.types.filter(t => !isNull(t) && t.kind !== ts.SyntaxKind.UndefinedKeyword).length > 1) return undefined;
        if (this.followed.has(alias)) return this.followed.get(alias);
        this.followed.set(alias, null); // (One that names itself is none)
        const of = this.typeOfNode(type, type);
        this.followed.set(alias, of);
        return of;
    }

    /**
     * The struct a type's name declares: `type Cell = { x: i32; y: i32 }`, or an interface of
     * that shape. undefined for a name that is no such type; null after saying, at `at`, why a type of the game's
     * that isn't an object's can't be one.
     */
    private structOf(symbol: ts.Symbol | undefined, at: ts.Node): PType | null | undefined {
        const node = this.structNode(symbol);
        if (!node) return undefined;
        const known = this.structs.get(node);
        if (known) return { k: "struct", of: known };
        if (ts.isClassDeclaration(node) || ts.isInterfaceDeclaration(node) && this.families.of(node)) return this.plainOf(node, at);
        const name = node.name.text;
        if (ts.isTypeAliasDeclaration(node) && !ts.isTypeLiteralNode(node.type)) {
            let type: ts.TypeNode = node.type;
            while (ts.isParenthesizedTypeNode(type)) type = type.type;
            if (ts.isUnionTypeNode(type)) {
                const one = this.oneFamily(type.types.filter(t => !isNull(t)), at, name); // type WolfState = Idle | Hunt
                if (one !== undefined) return one;
                this.problems.push(problemAt("PTS0001", at, `${name} is a union, and a struct is one set of fields. Declare one type with every ` +
                    `field, and an enum field that says which it is: type ${name} = { kind: ${name}Kind; ... }`));
                return null;
            }
            if (!ts.isIntersectionTypeNode(type)) return undefined; // (aliased)
        }
        if (node.typeParameters?.length) {
            this.problems.push(problemAt("PTS0001", at, `${name} has a type parameter, and a struct's fields have one type each. Declare a type ` +
                `for each, without <${node.typeParameters.map(p => p.name.text).join(", ")}>.`));
            return null;
        }
        const struct: SimStruct = { name, said: name, node, fields: [], broken: false, doc: docOf(node) };
        this.structs.set(node, struct); // Before its fields: one of them may be a list of it
        this.structsOpen++;
        const refuse = (code: string, where: ts.Node, message: string) => {
            struct.broken = true;
            this.problems.push(problemAt(code, where, message));
        };
        if (!/^[a-zA-Z_][a-zA-Z_0-9]*$/.test(name) || name.startsWith("purr_")) {
            refuse("PTS0006", node.name, `Rename ${name} using ASCII letters, digits and underscores, like GameData`);
        } else if (reservedType(name) || purrWord(name) !== name) {
            refuse("PTS0006", node.name, `Rename ${name}: the game keeps that name for its own. Use another, like ${name}Data.`);
        }
        if (ts.isInterfaceDeclaration(node)) {
            const symbolOf = this.checker.getSymbolAtLocation(node.name);
            if ((symbolOf?.declarations?.length ?? 1) > 1) {
                refuse("PTS0001", node.name, `${name} is declared more than once, and a struct is declared in one place. Write every field in one ${name}.`);
            }
        }
        const written = fieldsOf(this.checker, node), members = "what" in written ? [] : written;
        if ("what" in written) {
            refuse("PTS0001", written.at, written.twice ? `${name} has two types for ${written.what}. Give it one.`
                : `${name} can't be made from ${written.what}. Write its fields in ${name}.`);
        }
        for (const member of members) {
            if (ts.isMethodSignature(member) || (ts.isPropertySignature(member) && member.type
                && (ts.isFunctionTypeNode(member.type) || ts.isConstructorTypeNode(member.type)))) {
                refuse("PTS0001", member.name, `A struct holds values only, so ${name} can't have the function ${member.name.getText()}. ` +
                    `Write it as a static method that takes ${articled(name)}` + (ts.isMethodSignature(member) && ts.isInterfaceDeclaration(node)
                        ? `, or say which classes have it: class Idle implements ${name}.` : "."));
                continue;
            }
            if (ts.isIndexSignatureDeclaration(member)) {
                refuse("PTS0001", member, `A struct's fields are named, so ${name} can't have [key]. Give it a Map<K, V> field.`);
                continue;
            }
            if (!ts.isPropertySignature(member) || !ts.isIdentifier(member.name)) {
                refuse("PTS0001", member, `${name} can only have fields with plain names, like x: i32`);
                continue;
            }
            const field = member.name.text;
            if (schemaName(purrWord(field)) !== field) {
                // The page reads a struct's values by its fields' names, so one can't be spelled otherwise in the game
                refuse("PTS0006", member.name, `Rename ${name}.${field} using ASCII letters, digits and underscores, and no purr_ first, like ${field.replace(/^purr_/, "").replace(/[^A-Za-z0-9_]/g, "") || "value"}.`);
                continue;
            }
            if (field === "constructor" || field === "__proto__") {
                refuse("PTS0006", member.name, keptByJavaScript(name, field));
                continue;
            }
            if (!member.type) {
                refuse("PTS0001", member.name, `${name}.${field} needs a type, like : f32 or : Vec3`);
                continue;
            }
            if (this.cantHoldPages(member, name)) {
                struct.broken = true;
                continue;
            }
            const before = this.problems.length;
            const written = this.typeOfNode(member.type, member.name), type = member.questionToken ? this.mayBeLeftOut(written, member.name) : written;
            if (!type) {
                struct.broken = true;
                if (this.problems.length === before) this.problems.push(problemAt("PTS0001", member.name, `${name}.${field}'s type isn't one the match can hold`));
                continue;
            }
            const why = this.structCantHold(name, field, type);
            if (why) {
                refuse("PTS0001", member.name, why);
                continue;
            }
            struct.fields.push({ name: field, type, node: member, doc: docOf(member) });
        }
        if (!members.length && !struct.broken) refuse("PTS0001", node.name, `${name} has no fields. A struct needs one, like type ${name} = { x: i32 }.`);
        if (--this.structsOpen === 0) this.structLoops();
        return { k: "struct", of: struct };
    }

    /** Why the field `field` of the struct `name` can't be of `type`, or null where it can. */
    private structCantHold(name: string, field: string, type: PType): string | null {
        type = valueOf(type);
        return !STRUCT_HOLDS.includes(type.k) || holdsPart(type) || (type.k === "shared" && this.shared.components.has(type.name))
            ? `A struct can't hold ${spoken(type)}. ${name}.${field} can be a number, boolean, string, vector, Quat, ` +
                "PlayerID, enum, entity reference, list, Map, Set or another struct."
            : null;
    }

    /**
     * The struct a plain class declares: `class Machine { state = State.Idle; go(next: State): void { ... } }`, whose
     * fields the match keeps and whose methods are functions of one. A class of a family (Families) is one struct with
     * the others: which class it is, and every class's fields. What the match can't have of one is said in it, with
     * where simulated code named it, since a class of the page's may be the one that is out of place.
     */
    private plainOf(node: Declared, at: ts.Node): { k: "struct"; of: SimStruct } {
        const group = this.families.of(node);
        const root = group?.root ?? node, name = root.name!.text;
        const members = new Map<ts.Node, Reading>(), kinds: SimPlain[] = [];
        const struct: { -readonly [K in keyof SimStruct]: SimStruct[K] } = { name, said: name, node: root, fields: [], broken: false, doc: docOf(root) };
        for (const n of group?.nodes ?? [node]) {
            const above = members.get(this.families.above(n) ?? n) ?? null;
            const cls: SimClass = {
                name: n.name!.text, kind: "plain", node: n as ts.ClassDeclaration, file: n.getSourceFile(), doc: docOf(n), fields: [], statics: [],
                behaviorTrees: [], locals: [], pageTyped: new Map(), methods: [], staticsName: `${n.name!.text}Statics`, base: above?.cls ?? null,
                isAbstract: !group?.kinds.includes(n as ts.ClassDeclaration) && !!group,
            };
            members.set(n, { struct, above, has: new Set(), cls, starts: new Map(), maker: null, kept: new Set() });
            this.structs.set(n, struct); // Before its fields: one of them may be a list of it
        }
        struct.plain = members.get(root)!;
        if (group) {
            kinds.push(...group.kinds.map(k => members.get(k)!));
            // (a field may be a constructor's too: `constructor(public kind: Kind)`)
            const named = group.nodes.flatMap(n => n.members.flatMap((m): readonly ts.Node[] => ts.isConstructorDeclaration(m) ? m.parameters : [m]))
                .some(m => { const { name } = m as ts.NamedDeclaration; return !!name && ts.isIdentifier(name) && name.text === "kind"; });
            struct.family = { tag: named ? "purrKind" : "kind", members, kinds };
        }
        this.structsOpen++;
        for (const [n, reading] of members) this.readPlain(struct, n as Declared, reading, at);
        if (group && !kinds.length && !struct.broken) {
            struct.broken = true;
            this.problems.push(problemAt("PTS0001", root.name!, `${name} is abstract, and no class of the game's extends it, so there is nothing for the match to keep. ` +
                `Write one: class Idle extends ${name} { ... }.`));
        }
        if (--this.structsOpen === 0) this.structLoops();
        return { k: "struct", of: struct };
    }

    /** Reads one plain class's fields and constructor, or an interface's members, into its struct. */
    private readPlain(struct: SimStruct, node: Declared, plain: Reading, at: ts.Node): void {
        const { cls, starts, kept } = plain, { name } = cls, isClass = ts.isClassDeclaration(node), group = this.families.of(node);
        for (const field of plain.above?.has ?? []) plain.has.add(field); // (The class above is read by now)
        const file = node.getSourceFile(), from = at.getSourceFile();
        const used = from === file && at.pos >= node.pos && at.end <= node.end ? ""
            : ` (${from.fileName.replace(/^.*[\\/]/, "")}:${from.getLineAndCharacterOfPosition(at.getStart(from)).line + 1} has ${articled(struct.name)} in simulated code. ` +
                "If only the page uses it, mark that @local.)";
        const refuse = (code: string, where: ts.Node, message: string) => {
            struct.broken = true;
            this.problems.push(problemAt(code, where, message + used));
        };
        if (!/^[a-zA-Z_][a-zA-Z_0-9]*$/.test(name) || name.startsWith("purr_")) {
            refuse("PTS0006", node.name!, `Rename ${name} using ASCII letters, digits and underscores, like GameData.`);
        } else if (name === struct.name && (reservedType(name) || purrWord(name) !== name)) {
            refuse("PTS0006", node.name!, `Rename ${name}: the game keeps that name for its own. Use another, like ${name}Data.`);
        }
        const above = isClass ? node.heritageClauses?.find(h => h.token === ts.SyntaxKind.ExtendsKeyword) : undefined;
        if (above && !plain.above) {
            refuse("PTS0001", above, `The match keeps ${articled(name)} as its own fields, so ${name} can only extend a class of the game's own with a name. Write what it ` +
                `needs of ${above.types[0]?.expression.getText() ?? "it"} in ${name}, or hold the other in a field.`);
        } else if (isClass && !group && ts.getCombinedModifierFlags(node) & ts.ModifierFlags.Abstract) {
            refuse("PTS0001", node.name!, `${name} is abstract, and no class of the game's extends it, so there is nothing for the match to keep. ` +
                `Write one: class Idle extends ${name} { ... }.`);
        }
        if (node.typeParameters?.length) {
            refuse("PTS0001", node.typeParameters[0]!, `${name} has a type parameter, and the match's fields have one type each. Declare a class ` +
                `for each, without <${node.typeParameters.map(p => p.name.text).join(", ")}>.`);
        }
        const add = (named: ts.Identifier, member: ts.PropertyDeclaration | ts.ParameterDeclaration, read: () => PType | null) => {
            const field = named.text;
            if (schemaName(purrWord(field)) !== field) {
                refuse("PTS0006", named, `Rename ${name}.${field} using ASCII letters, digits and underscores, and no purr_ first, like ${field.replace(/^purr_/, "").replace(/[^A-Za-z0-9_]/g, "") || "value"}.`);
                return;
            }
            if (field === "constructor" || field === "__proto__") {
                refuse("PTS0006", named, keptByJavaScript(name, field));
                return;
            }
            const before = this.problems.length;
            const type = read();
            if (!type || this.problems.length !== before) {
                struct.broken = true;
                const said = this.problems.splice(before);
                this.problems.push(...said.map(p => ({ ...p, message: p.message + used })));
                if (!said.length) refuse("PTS0001", named, `${name}.${field}'s type isn't one the match can hold.`);
                return;
            }
            const why = this.structCantHold(name, field, type);
            if (why) {
                refuse("PTS0001", named, why);
                return;
            }
            // Two classes of a family with a field of one name and type share its place
            const other = struct.fields.find(f => f.name === field);
            if (other && !sameKept(other.type, type) && typeAbove(plain, field)) {
                let owner = plain.above!;
                while (owner.above?.has.has(field)) owner = owner.above;
                refuse("PTS0001", named, twoTypes(field, type, other.type, owner.cls.name));
                return;
            }
            if (other && !sameKept(other.type, type)) {
                const theirs = (other.node.parent as ts.ClassDeclaration).name?.text ?? (other.node.parent.parent as ts.ClassDeclaration).name!.text;
                refuse("PTS0001", named, `${name}.${field} is ${spoken(type)} and ${theirs}.${field} is ${spoken(other.type)}, and the match keeps both classes' fields in one ` +
                    `${struct.name}. Rename one.`);
                return;
            }
            plain.has.add(field);
            if (!other) struct.fields.push({ name: field, type, node: member, doc: docOf(member) });
        };
        const maker = isClass ? node.members.find((m): m is ts.ConstructorDeclaration => ts.isConstructorDeclaration(m) && !!m.body) : undefined;
        let top: SimPlain = plain;
        while (top.above && ts.isClassDeclaration(top.above.cls.node)) top = top.above;
        const isPages = ts.isClassDeclaration(top.cls.node) && !!extended(top.cls.node);
        for (const member of node.members as Iterable<ts.ClassElement | ts.TypeElement>) {
            // Under a class of the page's, which is refused above, setters and # names are as they were written (accessors.ts)
            if (isPages && (ts.isSetAccessor(member) || member.name && ts.isPrivateIdentifier(member.name))) {
                struct.broken = true;
                continue;
            }
            const mark = ts.canHaveDecorators(member) ? ts.getDecorators(member)?.[0] : undefined;
            if (mark && this.markOf(mark) && !this.compiled(mark)) {
                struct.broken = true; // Said where the class was found (unread)
            } else if (mark) {
                refuse("PTS0004", mark, `Only a class that extends Simulated has these. Remove the decorator from ${name}, or mark the method that calls it.`);
            } else if (ts.isPropertyDeclaration(member) || ts.isPropertySignature(member)) {
                const flags = ts.getCombinedModifierFlags(member);
                if (flags & ts.ModifierFlags.Static) continue; // The page's, unless the match's code names it (plainStatic)
                if (!ts.isIdentifier(member.name)) {
                    refuse("PTS0001", member.name, `${name} can only have fields with plain names, like x: i32.`);
                    continue;
                }
                const field = member.name.text, start = ts.isPropertyDeclaration(member) ? member.initializer : undefined;
                if (start && (ts.isArrowFunction(start) || ts.isFunctionExpression(start)) || member.type && ts.isFunctionTypeNode(member.type)) {
                    refuse("PTS0001", member.name, `The match keeps values, so ${name} can't hold the function ${field}. Write it as a method: ${field}(...)` +
                        `${isClass && !(flags & ts.ModifierFlags.Abstract) ? " { ... }" : `: ${member.type && ts.isFunctionTypeNode(member.type) ? member.type.type.getText() : "void"}`}.`);
                    continue;
                }
                const loose = member.questionToken || ts.isPropertyDeclaration(member) && member.exclamationToken;
                if (ts.isPropertySignature(member) || flags & (ts.ModifierFlags.Abstract | ts.ModifierFlags.Ambient)) {
                    // What each class of it has: a field of its own there, or a getter
                    if (loose) refuse("PTS0001", member.name, `The match has a value for every field, so ${name}.${field} can't be optional. Remove the ?, and give it one in each class.`);
                    continue;
                }
                if (this.cantHoldPages(member, name)) {
                    struct.broken = true;
                    continue;
                }
                if (!loose && !start && !maker) {
                    refuse("PTS0001", member.name, `${name}.${field} needs a starting value, like = 0.`);
                    continue;
                }
                if (start) starts.set(field, start);
                // (One that a class above has and that says no type is what it is there)
                const had = member.type ? undefined : typeAbove(plain, field);
                add(member.name, member, () => had ?? (member.questionToken ? this.mayBeLeftOut(this.fieldType(member), member.name) : this.fieldType(member)));

            } else if (ts.isClassStaticBlockDeclaration(member)) {
                refuse("PTS0002", member, "The match's classes can't have static blocks.");
            } else if (ts.isMethodDeclaration(member) || ts.isGetAccessor(member) || ts.isMethodSignature(member)) {
                if (!ts.isIdentifier(member.name)) refuse("PTS0002", member.name, "The match's methods need plain names.");
            } else if (!ts.isConstructorDeclaration(member) && !ts.isSemicolonClassElement(member)) {
                refuse("PTS0001", member, ts.isIndexSignatureDeclaration(member) || isClass ? `${name}'s fields are named, so it can't have [key]. Give it a Map<K, V> field.`
                    : `${name} can only have methods and fields with plain names.`);
            }
        }
        const params: SimParam[] = [];
        for (const p of maker?.parameters ?? []) {
            if (!ts.isIdentifier(p.name) || p.dotDotDotToken) {
                refuse("PTS0002", p, `${name}'s constructor can only take plain parameters, like state: i32 or state: i32 = 0.`);
                continue;
            }
            const named = p.name, isField = !!ts.getModifiers(p)?.length, before = this.problems.length;
            if (isField && this.cantHoldPages(p, name)) {
                struct.broken = true;
                continue;
            }
            const type = this.typeOfParam(p, named), loose = type && this.mayLeaveOut(p, named, type);
            // (A constant is what `new Machine()` hands it, and what a field's start is made with)
            const constant = loose?.start && isConstant(this, loose.start), { given, ...without } = loose ?? {} as SimParam;
            const param = constant ? without : loose;
            if (!param || holdsPart(param.type) || param.type.k === "physicsComp") {
                struct.broken = true;
                if (this.problems.length === before) refuse("PTS0001", named, `${named.text} needs a type the match can hold, like : f32 or : Vec3.`);
                continue;
            }
            params.push(param);
            if (!isField) continue;
            kept.add(named.text);
            add(named, p, () => param.type);
        }
        if (maker) {
            // (What lowers a method reads its name, its parameters and its body, which a constructor has the last two of)
            plain.maker = {
                name: "constructor", node: maker as unknown as ts.MethodDeclaration, owner: cls, kind: "helper", isStatic: false, event: null, eventOf: null,
                verified: false, withOwnership: false, isAsync: false, params, sender: null, returns: group ? VOID : { k: "struct", of: struct },
                doc: docOf(maker), purr: this.functions.of(`${name}_constructor${group ? "_run" : ""}`, `${name}.constructor`), after: [], before: [], isAbstract: false, ...group ? { inits: plain } : { makes: struct },
            };
        }
        if (!group && !struct.fields.length && !struct.broken) refuse("PTS0001", node.name!, `${name} has no fields. What the match keeps needs one, like state = 0.`);
    }

    /** The type of a parameter: as it's written, or its default's. null after saying which the match can't hold. */
    private typeOfParam(p: ts.ParameterDeclaration, at: ts.Identifier): PType | null {
        return p.type ? this.typeOfNode(p.type, at) : p.initializer ? this.typeOfType(this.checker.getBaseTypeOfLiteralType(this.checker.getTypeAtLocation(p.initializer)), at) : null;
    }

    /**
     * A parameter that a call may leave out, `by?: i32`, `by: i32 = 1`, and any other as it is. null after saying what
     * can't be told apart: null from a value left out, where one is the default and the other is null.
     */
    private mayLeaveOut(p: ts.ParameterDeclaration, at: ts.Identifier, type: PType): SimParam | null {
        const name = at.text, start = p.initializer;
        if (!p.questionToken && !start) return { name, node: p, type };
        const written = start && nothing(start), named = p.type && noneIn(this.checker.getTypeFromTypeNode(p.type));
        if (!start || written) {
            const may = written === "null" ? type : this.mayBeLeftOut(type, at);
            return may && { name, node: p, type: may, loose: true };
        }
        if (named === "null" || named === "either") {
            this.problems.push(problemAt("PTS0002", p, `${name} can't be optional and null too. Write ${name}: ${p.type!.getText()} = null.`));
            return null;
        }
        const of = valueOf(type), given = this.mayBeLeftOut(of, at);
        return given && { name, node: p, type: of, loose: true, start, given };
    }

    /** Whether an entity has a part of `other` beside one of `cls` (defineEntity). */
    private besideOn(cls: SimClass, other: SimClass): boolean {
        const has = (e: SimEntity, of: SimClass) => e.slots.some(s => s.kind === "simulated" && s.cls === of);
        return this.entities.some(e => has(e, cls) && has(e, other));
    }

    private readonly outsiders = new Map<ts.Node, SimClass>();

    /** The function outside the classes `node` as a static method of its file, of the constant object or of the class it's in. */
    outsideMethod(node: ts.FunctionDeclaration | ts.MethodDeclaration): SimMethod | undefined {
        const inside = ts.isMethodDeclaration(node) && ts.isObjectLiteralExpression(node.parent) ? ts.findAncestor(node, ts.isVariableDeclaration)! : ts.isMethodDeclaration(node) ? node.parent : node.getSourceFile();
        let cls = this.outsiders.get(inside);
        if (!cls) {
            const file = node.getSourceFile(), named = ts.isSourceFile(inside) ? undefined : (inside as ts.VariableDeclaration | ts.ClassDeclaration).name;
            const name = named && ts.isIdentifier(named) ? named.text : file.fileName.replace(/^.*[\\/]/, "").replace(/\.\w+$/, "").replace(/\W/g, "_");
            this.outsiders.set(inside, cls = { name, kind: "plain", node: inside as ts.ClassDeclaration, file, doc: "", fields: [], statics: [], behaviorTrees: [], locals: [],
                                               pageTyped: new Map(), methods: [], staticsName: `${name}Statics`, base: null, isAbstract: false, isModule: true });
        }
        const found = cls.methods.find(m => m.node === node as ts.Node);
        if (found) return found;
        const before = this.signatureFrom;
        this.method(cls, node as ts.MethodDeclaration);
        this.signatureFrom = before;
        return cls.methods.find(m => m.node === node as ts.Node);
    }

    /** The files of the functions outside the classes that the match has. */
    outsideFiles(): readonly ts.SourceFile[] {
        return [...this.outsiders.values()].map(c => c.file);
    }

    private readonly plainRead = new Set<SimClass>();

    /** A plain class with its methods, and those above it with theirs. Read as the code first asks: one that only the page calls may take or give anything. */
    plainMethods(plain: SimPlain): SimClass {
        const { cls } = plain;
        if (this.plainRead.has(cls)) return cls;
        this.plainRead.add(cls);
        if (plain.above) this.plainMethods(plain.above);
        const before = this.signatureFrom;
        const node = cls.node as Declared, faces = ts.isInterfaceDeclaration(node) ? [...this.families.faces(node)].filter(f => this.families.of(f) !== this.families.of(node)) : [];
        for (const member of [node, ...faces].flatMap(n => [...n.members as Iterable<ts.ClassElement | ts.TypeElement>])) {
            // (a getter is a method that takes nothing)
            if ((ts.isMethodDeclaration(member) || ts.isGetAccessor(member) || ts.isMethodSignature(member)) && ts.isIdentifier(member.name)) this.method(cls, member as ts.MethodDeclaration);
        }
        this.signatureFrom = before;
        return cls;
    }

    /** What the plain class or the family's interface `node` declares is, once the match's code has it. */
    plainAtNode(node: ts.Node): SimPlain | undefined {
        const struct = this.structs.get(node as Declared);
        return struct?.family ? struct.family.members.get(node) : struct?.plain;
    }

    /** The class of a family `x instanceof Hunt` names, and the kinds that are of it. */
    familyOf(name: ts.Node): { readonly plain: SimPlain; readonly kinds: readonly number[] } | undefined {
        const node = ts.isIdentifier(name) || ts.isPropertyAccessExpression(name) ? this.gamesNode(this.checker.getSymbolAtLocation(name)) : undefined;
        const group = node && ts.isClassDeclaration(node) ? this.families.of(node) : undefined;
        if (!group) return undefined;
        if (!this.structs.has(node as ts.ClassDeclaration)) this.plainOf(node as ts.ClassDeclaration, name);
        const plain = this.plainAtNode(node!);
        return plain && { plain, kinds: this.families.kindsUnder(node!, group) };
    }

    /** The plain class a value's name is, for its static methods: one the match's code has, or that gives one of itself (`Machine.idle()`). */
    plainAt(symbol: ts.Symbol | undefined, method: string): SimClass | undefined {
        const node = this.structNode(symbol);
        if (!node || !ts.isClassDeclaration(node)) return undefined;
        if (!this.structs.has(node)) {
            const gives = this.families.chain(node).flatMap(c => [...c.members]).find((m): m is ts.MethodDeclaration => ts.isMethodDeclaration(m) && m.name.getText() === method);
            const type = gives && this.checker.getSignatureFromDeclaration(gives)?.getReturnType();
            const given = type && this.structNode(this.checker.getNonNullableType(type).getSymbol());
            if (!gives || !given || given !== node && (!this.families.of(node) || this.families.of(given) !== this.families.of(node))) return undefined;
            this.plainOf(node, gives);
        }
        const plain = this.plainAtNode(node);
        return plain && this.plainMethods(plain);
    }

    /** The plain class `new Machine(...)` makes one of, or undefined for what is no plain class of the game's. */
    plainMade(node: ts.NewExpression): SimPlain | undefined {
        const made = this.structNode(this.checker.getSymbolAtLocation(node.expression));
        if (!made || !ts.isClassDeclaration(made)) return undefined;
        if (!this.structs.has(made)) this.plainOf(made, node);
        return this.plainAtNode(made);
    }

    private readonly plainAsked = new Map<ts.Node, boolean>();

    /** Whether the match can have the class `node` as a plain one: its own already, or one with nothing to refuse. Says nothing. */
    canBePlain(node: ts.Node): node is Declared {
        if (!ts.isClassDeclaration(node) && !(ts.isInterfaceDeclaration(node) && this.families.of(node))) return false;
        if (!this.structNode(node.name && this.checker.getSymbolAtLocation(node.name))) return false;
        if (this.structs.has(node)) return true;
        let can = this.plainAsked.get(node);
        if (can === undefined) this.plainAsked.set(node, can = this.tried(() => !this.plainOf(node, node).of.broken));
        return can;
    }

    /** What `ask` gives, with what it declared for the match and said forgotten, but where it `keeps`. */
    tried<T>(ask: () => T, keeps: (got: T) => boolean = () => false): T {
        const structs = this.structs.size, enums = this.enums.size, followed = this.followed.size, said = this.problems.length;
        const { physics, physicsOrigin, usesAnimator } = this, got = ask();
        if (keeps(got) && this.problems.length === said) return got;
        this.structs.back(structs);
        this.enums.back(enums);
        this.followed.back(followed);
        this.problems.length = said;
        Object.assign(this, { physics, physicsOrigin, usesAnimator });
        return got;
    }

    /** Whether `node` is a place that keeps a value: a variable, a field, an element. */
    isPlace(node: ts.Expression): boolean {
        while (ts.isParenthesizedExpression(node) || ts.isNonNullExpression(node)) node = node.expression;
        return ts.isIdentifier(node) || ts.isPropertyAccessExpression(node) || ts.isElementAccessExpression(node);
    }

    /** The method of a plain class's a name after a dot is: of one the match's code has. An abstract one's or an interface's too. */
    plainMethod(name: ts.Node): SimMethod | undefined {
        const runs = this.plainRuns(name);
        return runs && (this.plainMethodOf(runs.declared, runs.within) ?? (runs.cases[0] && this.plainMethodOf(runs.cases[0].body)));
    }

    /** The method a declaration in a plain class is. */
    plainMethodOf(node: ts.Node, within = node.parent): SimMethod | undefined {
        const plain = this.plainAtNode(within);
        return plain && this.plainMethods(plain).methods.find(m => m.node === node);
    }

    /** What a name after a dot runs of a plain class's the match's code has. */
    plainRuns(name: ts.Node): Runs | undefined {
        const runs = this.families.runs(name);
        return runs && this.structs.get(runs.within as Declared)?.plain ? runs : undefined;
    }

    /** Whether a call of the plain class's method `name` changes the object it's called on: any body it may run. */
    plainCallChanges(name: ts.Node): boolean {
        return !!this.plainRuns(name)?.cases.some(c => this.plainChanges(c.body));
    }

    /**
     * What `n` changes, as TypeScript has it: the place an assignment or `++` writes, the container a method of its own
     * changes, or the object of a plain class one of its methods does.
     */
    changed(n: ts.Node, methods: (name: string) => boolean, plainly = (method: ts.Node) => this.plainChanges(method)): ts.Expression | null {
        if (ts.isBinaryExpression(n)) {
            const op = n.operatorToken.kind;
            return op >= ts.SyntaxKind.FirstAssignment && op <= ts.SyntaxKind.LastAssignment ? n.left : null;
        }
        if (ts.isPrefixUnaryExpression(n) || ts.isPostfixUnaryExpression(n)) {
            return n.operator === ts.SyntaxKind.PlusPlusToken || n.operator === ts.SyntaxKind.MinusMinusToken ? n.operand : null;
        }
        if (!ts.isCallExpression(n) || !ts.isPropertyAccessExpression(n.expression)) return null;
        const plain = this.plainRuns(n.expression.name);
        // (One of the match's objects may have a method called pop or clear: that is its own, and no list's)
        return (plain ? plain.cases.some(c => plainly(c.body)) : methods(n.expression.name.text) && !this.isVector(n.expression.expression) && !this.isReference(n.expression.expression)) ? n.expression.expression : null;
    }

    /** Whether TypeScript has `node` as a vector or a rotation, whose methods all give another: a Vec3's add() isn't a Set's. */
    private isVector(node: ts.Expression): boolean {
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(node));
        return ["Vec2", "Vec3", "Quat"].includes(ownName(this.checker, type.getSymbol()) ?? "");
    }

    private readonly names = new Map<ts.Symbol, NamedPlace | null>();

    /**
     * What a variable names that is in another place too, and no new one: `this.bag[0]` of `const slot = this.bag[0]!`, the list
     * of `for (const slot of this.bag)`. Null for one with a value of its own, and for what is no variable.
     */
    named(e: ts.Node): NamedPlace | null {
        const symbol = ts.isIdentifier(e) ? this.checker.getSymbolAtLocation(e) : undefined, made = symbol?.valueDeclaration;
        if (!symbol || !made || !(ts.isVariableDeclaration(made) || ts.isBindingElement(made))) return null;
        let found = this.names.get(symbol);
        if (found === undefined) this.names.set(symbol, found = this.namedBy(made));
        return found;
    }

    private namedBy(made: ts.VariableDeclaration | ts.BindingElement): NamedPlace | null {
        if (!ts.isIdentifier(made.name)) return null;
        // (A type that only a method's own variables have is read here, before the first of them is)
        const type = this.checker.getTypeAtLocation(made.name);
        if (!this.isKept(type) && !(this.typeQuietly(made.name, type) && this.isKept(type))) return null;
        // for (const [id, slot] of this.byId)
        const whole = ts.isBindingElement(made) ? made.parent.parent : made;
        if (!ts.isVariableDeclaration(whole)) return null;
        const loop = whole.parent.parent;
        const from = ts.isForOfStatement(loop) ? loop.expression : whole.initializer;
        if (from && this.outside.root(from) && !this.outside.isChanged(from)) return null; // (Nothing changes a constant, so a copy of one is as good)
        if (ts.isForOfStatement(loop)) {
            const pairs = mapCopied(loop.expression), copied = pairs && this.isMap(pairs.target) ? pairs.target : this.copiedList(loop.expression);
            return copied ? { of: copied, each: true, copied: true } : { of: loop.expression, each: true };
        }
        if (whole !== made) return null;
        const gets = this.getsOf(made);
        if (gets) return gets;
        const first = made.initializer && orNothing(made.initializer), of = first ? this.placePicked(first) ?? this.heldAt(first) : null;
        return of && { of, each: false };
    }

    /** ...which it is, of `e` that is known to (getsOf). */
    pickAt(e: ts.Expression): ts.Expression {
        return this.placePicked(e) ?? bare(e);
    }

    /** The place of the object that `e` picks of a list's own: `[...this.ps].sort(...)[0]!`. Null for any other. */
    private placePicked(e: ts.Expression): ts.Expression | null {
        const list = listPicked(e);
        return list && this.holdsList(list) ? placeIn(list, bare(e)) : null;
    }

    /** Whether TypeScript says `e` is a Map (or ReadonlyMap). */
    isMap(e: ts.Expression): boolean {
        return /^(Readonly)?Map$/.test(this.checker.getNonNullableType(this.checker.getTypeAtLocation(e)).getSymbol()?.getName() ?? "");
    }

    private holdsList(e: ts.Expression): boolean {
        return this.checker.isArrayType(this.checker.getNonNullableType(this.checker.getTypeAtLocation(e))) && !!this.heldAt(e);
    }

    /** What the `let` that `made` is names where each that it's given is one of the same list's objects, or nothing. */
    private getsOf(made: ts.VariableDeclaration): NamedPlace | null {
        if (ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const || !ts.isIdentifier(made.name)) return null;
        const name = this.checker.getSymbolAtLocation(made.name)!, gets: ts.Expression[] = made.initializer ? [made.initializer] : [], first = gets.length;
        let other = false, root: ts.Node = made;
        while (!ts.isBlock(root) && !ts.isCaseBlock(root) && !ts.isFunctionLike(root) && !ts.isSourceFile(root)) root = root.parent;
        const isIt = (n: ts.Node): boolean => ts.isIdentifier(n) && n.text === name.name && (ts.isShorthandPropertyAssignment(n.parent) ? this.checker.getShorthandAssignmentValueSymbol(n.parent) : this.checker.getSymbolAtLocation(n)) === name;
        const visit = (n: ts.Node): void => {
            if (ts.isBinaryExpression(n) && n.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && n.operatorToken.kind <= ts.SyntaxKind.LastAssignment) {
                const to = bare(n.left), has = (at: ts.Node): boolean => isIt(at) || !!ts.forEachChild(at, has);
                if (isIt(to) && (n.operatorToken.kind === ts.SyntaxKind.EqualsToken || n.operatorToken.kind === ts.SyntaxKind.QuestionQuestionEqualsToken)) gets.push(n.right);
                else if (isIt(to) || (ts.isArrayLiteralExpression(to) || ts.isObjectLiteralExpression(to)) && has(to)) other = true; // [best, next] = [next, best]
            }
            if (!other) ts.forEachChild(n, visit);
        };
        visit(root);
        if (other || gets.length === first) return null;
        this.names.set(name, null); // (One that it's given may be given it)
        let list: ts.Expression | null = null;
        for (const e of gets) for (const of of this.listsFor(e, name) ?? [null]) {
            if (!of || list && written(of) !== written(list)) return null;
            list ??= of;
        }
        return list && this.holdsList(list) && this.isOneList(list) ? { of: placeIn(list, made.name), each: false, gets } : null;
    }

    /** The lists that the variable `name` has one of when it's given `e`: none for `null`, and for what it has itself. Null where it may have another. */
    private listsFor(e: ts.Expression, name: ts.Symbol): readonly ts.Expression[] | null {
        e = bare(orNothing(e));
        if (isNothing(e)) return [];
        const sides = ts.isConditionalExpression(e) ? [e.whenTrue, e.whenFalse] : ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.QuestionQuestionToken ? [e.left, e.right] : null;
        if (sides) {
            const simple = (side: ts.Expression): boolean => isNothing(side) || ts.isIdentifier(bare(side)), of = sides.map(side => simple(side) ? this.listsFor(side, name) : null);
            return of.includes(null) ? null : of.flat() as ts.Expression[];
        }
        if (ts.isIdentifier(e)) {
            if (this.checker.getSymbolAtLocation(e) === name) return [];
            const named = this.named(e), of = named && bare(named.of);
            return !of ? null : named.each ? this.checker.isArrayType(this.checker.getNonNullableType(this.checker.getTypeAtLocation(of))) ? [of] : null : this.listsFor(of, name);
        }
        if (pickedBy(e)) return [(e as ts.ElementAccessExpression).expression];
        const list = listPicked(e);
        if (list) return [list];
        return this.heldAt(e) !== e ? null : ts.isElementAccessExpression(e) ? e.questionDotToken ? null : [e.expression]
            : ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "find" ? [e.expression.expression] : null;
    }

    /** Whether `e` is one list wherever a method says it: `this.ps`, and `bag.slots` of a const. */
    private isOneList(e: ts.Expression): boolean {
        e = bare(e);
        if (ts.isPropertyAccessExpression(e)) return !e.questionDotToken && this.isOneList(e.expression);
        const made = ts.isIdentifier(e) ? this.checker.getSymbolAtLocation(e)?.valueDeclaration : undefined;
        return e.kind === ts.SyntaxKind.ThisKeyword || !!made && (ts.isClassDeclaration(made) || ts.isParameter(made) || (ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const) !== 0);
    }

    /** The list that `[...this.bag]` copies or `this.bag.filter(...)` picks from, where a place keeps it. */
    private copiedList(e: ts.Expression): ts.Expression | null {
        const of = pickOf(e)?.of;
        return of && this.holdsList(of) ? of : null;
    }

    /** The place that keeps the object `e` gives: a variable, a field, an element, a list's `find(...)` or a Map's `get(...)`. Null for a new object, and one of several places'. */
    heldAt(e: ts.Expression): ts.Expression | null {
        while (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) e = e.expression;
        if (ts.isIdentifier(e)) {
            const made = this.checker.getSymbolAtLocation(e)?.valueDeclaration;
            return made && (ts.isVariableDeclaration(made) || ts.isBindingElement(made) || ts.isParameter(made)) ? e : null;
        }
        if (ts.isPropertyAccessExpression(e)) {
            const field = this.checker.getSymbolAtLocation(e.name), made = field?.valueDeclaration;
            return field && made && field.flags & ts.SymbolFlags.Property && isGames(made) ? e : null;
        }
        const on = ts.isElementAccessExpression(e) ? e.expression
            : ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && e.arguments.length === 1 ? e.expression.expression : null;
        if (!on) return null;
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(on)), list = this.checker.isArrayType(type);
        const name = ts.isCallExpression(e) ? (e.expression as ts.PropertyAccessExpression).name.text : null;
        return name === null ? list ? e : null : name === "find" && list || name === "get" && /^(Readonly)?Map$/.test(type.getSymbol()?.getName() ?? "") ? e : null;
    }

    /** Whether the field `name` of `cls` is there and refused, which is said where it's declared and at none of its uses. */
    refusedField(cls: SimClass, name: string): boolean {
        for (let at: SimClass | undefined | null = cls; at; at = at.base) {
            const made = at.node.members.flatMap((m): readonly ts.Node[] => ts.isPropertyDeclaration(m) ? m.name.getText() === name ? [m] : []
                : ts.isConstructorDeclaration(m) ? m.parameters.filter(p => ts.getModifiers(p)?.length && p.name.getText() === name) : [])[0];
            if (!made) continue;
            const file = made.getSourceFile(), line = (at: number) => file.getLineAndCharacterOfPosition(at).line + 1;
            return this.problems.some(p => p.file === file.fileName && p.line >= line(made.getStart(file)) && p.line <= line(made.end));
        }
        return false;
    }

    /** Whether a value of `type` is an object that TypeScript puts in two places as one: a struct, a plain class's, a list, a Map, a Set. */
    isKept(type: ts.Type): boolean {
        type = this.checker.getNonNullableType(type);
        return this.checker.isArrayType(type) || /^(Readonly)?(Map|Set)$/.test(type.getSymbol()?.getName() ?? "") || !!this.structOfType(type);
    }

    /** Whether `e`, in a plain class's method, is the object it's called on or something in it. */
    ownPlace(e: ts.Expression): boolean {
        for (;;) {
            const named = this.named(e), from = named && sourcesOf(named.of);
            if (from) return from.some(one => this.ownPlace(one)); // for (const p of [this.a, this.b]) p.hp = 1;
            if (named) e = named.of;
            else if (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e)) e = e.expression;
            else if (e.kind === ts.SyntaxKind.ThisKeyword || e.kind === ts.SyntaxKind.SuperKeyword) return true;
            else if (ts.isPropertyAccessExpression(e) || ts.isElementAccessExpression(e)) {
                e = e.expression;
                if (this.isReference(e)) return false; // this.owner.hp = 1 is the owner's
            } else if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && ["get", "find", "values"].includes(e.expression.name.text)) e = e.expression.expression;
            else return false;
        }
    }

    /** Whether an object of the struct `whole` is one of `part`, or has one in it. */
    holds(whole: SimStruct, part: SimStruct, seen = new Set<SimStruct>()): boolean {
        if (whole === part) return true;
        if (seen.has(whole)) return false;
        seen.add(whole);
        const within = (type: PType): boolean => type.k === "struct" ? this.holds(type.of, part, seen)
            : type.k === "list" || type.k === "maybe" ? within(type.of) : type.k === "map" && within(type.value);
        return whole.fields.some(f => within(f.type));
    }

    private readonly plainChanging = new Map<ts.Node, boolean>();

    /** Whether a plain class's method changes the object it's called on, itself or through those it calls on it. */
    plainChanges(method: ts.Node): boolean {
        const known = this.plainChanging.get(method);
        if (known !== undefined) return known;
        const seen = new Set<ts.Node>([method]);
        let changes = false;
        const visit = (n: ts.Node): void => {
            if (changes) return;
            const plain = ts.isCallExpression(n) && ts.isPropertyAccessExpression(n.expression) ? this.plainRuns(n.expression.name) : undefined;
            if (plain) {
                // One it calls on itself is looked in too
                if (this.ownPlace((n as ts.CallExpression & { expression: ts.PropertyAccessExpression }).expression.expression)) {
                    for (const { body } of plain.cases) {
                        if (seen.has(body)) continue;
                        seen.add(body);
                        visit(body.body!);
                    }
                }
            } else {
                const place = this.changed(n, name => CONTAINER_CHANGES.has(name));
                if (place && this.ownPlace(place)) changes = true;
            }
            n.forEachChild(visit);
        };
        const body = (method as ts.MethodDeclaration).body;
        if (body) visit(body);
        this.plainChanging.set(method, changes);
        return changes;
    }

    /**
     * Refuses each struct that holds itself with no list, Map or Set between (`type Link = { next: Link }`), which
     * would have no end: asked once every struct a type's reading named is whole.
     */
    private structLoops(): void {
        for (const struct of new Set(this.structs.values())) {
            if (this.structsAsked.has(struct)) continue;
            this.structsAsked.add(struct);
            const reaches = (type: PType, seen: SimStruct[]): boolean => type.k === "struct" && (type.of === struct
                || !seen.includes(type.of) && type.of.fields.some(f => reaches(valueOf(f.type), [...seen, type.of])));
            const itself = struct.fields.find(f => reaches(valueOf(f.type), [])), of = itself && valueOf(itself.type);
            if (!itself || of?.k !== "struct") continue;
            struct.broken = true;
            this.problems.push(problemAt("PTS0001", ts.isPropertySignature(itself.node) || ts.isPropertyDeclaration(itself.node) ? itself.node.name : itself.node, `${struct.name} can't hold ${articled(struct.name)}` +
                `${of.of !== struct ? ` (through ${of.of.name})` : ""}: the match keeps a whole one in the field, not a name for one that is elsewhere, so it would have no end. ` +
                `Keep them all in a list, and the place there of the one this is about: ${itself.name}: i32 = -1. Or hold a list of them, ${struct.name}[].`));
        }
    }

    /** Whether TypeScript has `node` as an entity (a class's, a handle, a wheel, an agent, an obstacle, a link): what is written through it changes no variable that names it. */
    isReference(node: ts.Expression): boolean {
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(node));
        const own = ownName(this.checker, type.aliasSymbol ?? type.getSymbol());
        if (["Simulated", "EntityHandle", "EntityInstance", "Physics3D.WheelCollider"].includes(own ?? "") || navNamed(own)) return true;
        const cls = this.classOf(type.getSymbol());
        return !!cls && typeOfClass(cls).k === "entity";
    }

    /** The struct TypeScript's type `type` is, where the game's code already named it as one. */
    structOfType(type: ts.Type): SimStruct | undefined {
        type = this.checker.getNonNullableType(type);
        if (type.isUnion()) { // Idle | Hunt, of one family
            const of = new Set(type.types.map(t => this.structOfType(t)));
            return of.size === 1 ? [...of][0] : undefined;
        }
        const node = this.structNode(nameOf(type));
        return node ? this.structs.get(node) : undefined;
    }

    /** The struct `node` is or has: a variable that took its type from a copy (`const mine = { ...slot }`) has slot's, by a type with no name. */
    structAt(node: ts.Node): SimStruct | undefined {
        while (ts.isParenthesizedExpression(node) || ts.isNonNullExpression(node)) node = node.expression;
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(node)), struct = this.structOfType(type);
        if (struct || !ts.isIdentifier(node)) return struct;
        const made = type.getSymbol()?.declarations?.[0];
        return made && ts.isObjectLiteralExpression(made) ? this.structSpread(made) : undefined;
    }

    /** The struct that `{ ...slot, count: 1 }` is another of, where no place says its type: slot's, that has every field it names. */
    structSpread(node: ts.ObjectLiteralExpression): SimStruct | undefined {
        for (const p of node.properties) {
            const struct = ts.isSpreadAssignment(p) ? this.structAt(p.expression) : undefined;
            if (struct && (!struct.family || node.properties.length === 1) && onlyHas(node, struct.fields)) return struct;
        }
        return undefined;
    }

    /**
     * The struct of the family the classes named by `types` (a union's) are of: undefined where one is no plain class, null
     * after saying that they are of no one family, as `name` where the union has a name.
     */
    private oneFamily(types: readonly ts.TypeNode[], at: ts.Node, name?: string): PType | null | undefined {
        const nodes = types.map(t => ts.isTypeReferenceNode(t) ? this.structNode(this.checker.getSymbolAtLocation(t.typeName)) : undefined);
        if (!nodes.length || !nodes.every((n): n is ts.ClassDeclaration => !!n && ts.isClassDeclaration(n))) return undefined;
        const group = this.families.of(nodes[0]);
        if (group && nodes.every(n => this.families.of(n) === group)) return this.structs.has(group.root) ? { k: "struct", of: this.structs.get(group.root)! } : this.plainOf(group.root, at);
        const [first, second] = nodes.map(n => n.name!.text), base = name ?? "State";
        this.problems.push(problemAt("PTS0001", at, `The match keeps ${types.map(t => t.getText()).join(", ").replace(/, ([^,]*)$/, " and $1")} as one value once they have a base class. ` +
            `Declare one with what they share, abstract class ${base} { ... }, and write class ${first} extends ${base}` +
            `${second ? `, class ${second} extends ${base}` : ""}.`));
        return null;
    }

    /**
     * The struct an object literal is, by the type TypeScript expects where it is written (a parameter's, a field's,
     * `as Cell`): undefined where that is no struct.
     */
    structExpected(type: ts.Type | undefined, at: ts.Node): PType | null | undefined {
        if (!type) return undefined;
        type = this.checker.getNonNullableType(type);
        return this.structOf(nameOf(type), at);
    }

    /** Resolve through the member symbol so imports and namespace aliases keep the declaration's name. */
    enumMember(node: ts.Expression): { code: string; type: PType } | undefined {
        if (!ts.isPropertyAccessExpression(node)) return undefined;
        const symbol = this.checker.getSymbolAtLocation(node.name);
        if (!symbol || !(symbol.flags & ts.SymbolFlags.EnumMember)) return undefined;
        const type = this.enumOf(symbol);
        if (type?.k === "enum") return { code: `${purrType(type)}.${purrWord(symbol.name)}`, type };
        return undefined;
    }

    /** The number or the text that an enum's member (`Walk.Run`) is. */
    enumValue(node: ts.Expression): number | string | undefined {
        if (!ts.isPropertyAccessExpression(node)) return undefined;
        const symbol = this.checker.getSymbolAtLocation(node.name), member = symbol?.declarations?.find(ts.isEnumMember);
        return member && this.enumOf(symbol) && this.checker.getConstantValue(member);
    }

    /** The number an enum's member (`Walk.Run`) is. */
    enumNumber(node: ts.Expression): number | undefined {
        const value = this.enumValue(node);
        return typeof value === "number" ? value : undefined;
    }

    private readonly entitiesBy = new Map<SimClass, SimEntity[]>();

    /** The entities that have `cls` itself, and not just a class under it, among their parts: `new` and `spawn` of it make the one, where it's one (Code.wholeOf). */
    entitiesOf(cls: SimClass): readonly SimEntity[] {
        if (!this.entitiesBy.size) {
            for (const ent of this.entities) for (const slot of ent.slots) {
                if (slot.kind === "simulated") this.entitiesBy.set(slot.cls, [...this.entitiesBy.get(slot.cls) ?? [], ent]);
            }
        }
        return this.entitiesBy.get(cls) ?? [];
    }

    /** The defined entity of a variable symbol's declaration. */
    entityOf(symbol: ts.Symbol | undefined): SimEntity | undefined {
        if (!symbol) return undefined;
        if (symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        for (const d of symbol.declarations ?? []) {
            const ent = ts.isVariableDeclaration(d) ? this.byEntityNode.get(d) : undefined;
            if (ent) return ent;
        }
        return undefined;
    }

    /** The defined AnimatorController of a variable symbol's declaration. */
    animatorControllerOf(symbol: ts.Symbol | undefined): SimAnimatorController | undefined {
        if (!symbol) return undefined;
        if (symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        for (const d of symbol.declarations ?? []) {
            const ctrl = ts.isVariableDeclaration(d) ? this.byAnimatorControllerNode.get(d) : undefined;
            if (ctrl) return ctrl;
        }
        return undefined;
    }

    /** An entity of `ent` plays a controller: its classes' names are the controller's. */
    animatorPlays(ctrl: SimAnimatorController, ent: SimEntity): void {
        const classes = this.animatorPlayers.get(ctrl.purrName) ?? new Set<string>();
        for (const name of animatedClasses(ent)) classes.add(name);
        this.animatorPlayers.set(ctrl.purrName, classes);
    }

    /** The controllers the entities play, those spawned with another than their definition's as well. */
    playedAnimators(): ReadonlyMap<string, ReadonlySet<string>> {
        for (const ent of this.entities) {
            for (const slot of ent.slots) {
                let plays = slot.kind === "animator" ? slot.options.get("controller") : undefined;
                while (plays && ts.isParenthesizedExpression(plays)) plays = plays.expression;
                const ctrl = plays && this.animatorControllerOf(this.checker.getSymbolAtLocation(plays));
                if (ctrl) this.animatorPlays(ctrl, ent);
            }
        }
        return this.animatorPlayers;
    }

    /** What applies root motion: the controllers named beside an applyRootMotion that isn't `false`, and whether a line sets it for any. */
    private rootMotion: { any: boolean; readonly of: Set<ts.Node> } | null = null;

    private movesByRoot(controller: ts.VariableDeclaration): boolean {
        if (!this.rootMotion) {
            const found: { any: boolean; readonly of: Set<ts.Node> } = this.rootMotion = { any: false, of: new Set<ts.Node>() };
            const off = (e: ts.Expression) => e.kind === ts.SyntaxKind.FalseKeyword;
            const named = (p: ts.ObjectLiteralElementLike, name: string) => !!p.name && ts.isIdentifier(p.name) && p.name.text === name;
            const scan = (node: ts.Node): void => {
                if (ts.isObjectLiteralExpression(node)) {
                    const asks = node.properties.find(p => named(p, "applyRootMotion"));
                    if (asks && !(ts.isPropertyAssignment(asks) && off(asks.initializer))) {
                        const plays = node.properties.find(p => named(p, "controller"));
                        let symbol = plays && ts.isPropertyAssignment(plays) ? this.checker.getSymbolAtLocation(plays.initializer)
                            : plays && ts.isShorthandPropertyAssignment(plays) ? this.checker.getShorthandAssignmentValueSymbol(plays) : undefined;
                        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
                        for (const d of symbol?.declarations ?? []) found.of.add(d);
                        found.any ||= !symbol;
                    }
                } else if (ts.isBinaryExpression(node) && node.operatorToken.kind === ts.SyntaxKind.EqualsToken
                    && ts.isPropertyAccessExpression(node.left) && node.left.name.text === "applyRootMotion" && !off(node.right)) {
                    found.any = true;
                }
                node.forEachChild(scan);
            };
            for (const file of this.files) scan(file);
        }
        return this.rootMotion.any || this.rootMotion.of.has(controller);
    }

    private findAnimatorController(file: ts.SourceFile, node: ts.Node): void {
        if (!ts.isVariableStatement(node)) return;
        for (const decl of node.declarationList.declarations) {
            if (!decl.initializer || !ts.isIdentifier(decl.name)) continue;
            let init: ts.Expression = decl.initializer;
            while (ts.isParenthesizedExpression(init)) init = init.expression;
            if (!ts.isCallExpression(init) || !ts.isPropertyAccessExpression(init.expression)) continue;
            if (init.expression.name.text !== "define") continue;
            const owner = ownName(this.checker, this.checker.getSymbolAtLocation(init.expression.expression));
            if (owner !== "AnimatorController") continue;
            this.usesAnimator = true;
            // Two modules can each have a `rig`
            const word = sanitizeIdent(decl.name.text);
            let id = word;
            for (let n = 2; this.animatorControllers.some(c => c.purrName === `K_${id}`); n++) id = `${word}_${n}`;
            const ctrl = parseAnimatorController(
                file,
                decl,
                decl.name.text,
                id,
                init,
                expr => this.classOf(this.checker.getSymbolAtLocation(expr)),
                this.problems,
                this.movesByRoot(decl),
            );
            if (ctrl) {
                this.animatorControllers.push(ctrl);
                this.byAnimatorControllerNode.set(decl, ctrl);
            }
        }
    }

    private readonly bodies = new Map<SimClass, { readonly dim: PhysicsDim | null; readonly some: boolean }>();
    private spawnedAlone: Set<SimClass> | null = null;

    /** The bodies of `cls`'s objects, those of the classes under it too: `some` where other objects of it have none. */
    private bodiesOf(cls: SimClass): { readonly dim: PhysicsDim | null; readonly some: boolean } {
        const known = this.bodies.get(cls);
        if (known) return known;
        const under = (c: SimClass | null): boolean => !!c && (c === cls || under(c.base));
        const on = this.entities.filter(ent => ent.slots.some(s => s.kind === "simulated" && under(s.cls)));
        const dim = on.find(ent => ent.hasBody && ent.physics)?.physics ?? null;
        const found = { dim, some: dim !== null && (on.some(ent => !ent.hasBody) || [...this.alone()].some(under)) };
        this.bodies.set(cls, found);
        return found;
    }

    /** The classes the game spawns by themselves, `Spin.spawn()` or `new Spin()` of one that no entity has: an entity with a Transform and no body. */
    private alone(): Set<SimClass> {
        if (this.spawnedAlone) return this.spawnedAlone;
        const alone = this.spawnedAlone = new Set<SimClass>();
        const visit = (node: ts.Node): void => {
            const made = ts.isCallExpression(node) && ts.isPropertyAccessExpression(node.expression) && node.expression.name.text === "spawn" ? node.expression.expression
                : ts.isNewExpression(node) ? node.expression : undefined;
            const cls = made && this.classOf(this.checker.getSymbolAtLocation(made));
            if (cls && !this.entitiesOf(cls).length) alone.add(cls);
            node.forEachChild(visit);
        };
        for (const file of this.files) visit(file);
        return alone;
    }

    /** The dimension of the physics body that objects of `cls` have, of it or of a class under it: null where none has one. */
    bodyDimFor(cls: SimClass): PhysicsDim | null {
        return this.bodiesOf(cls).dim;
    }

    /** Whether some objects of `cls` have a body and others don't, so that only each object says where its place is. */
    bodyOnSome(cls: SimClass): boolean {
        return this.bodiesOf(cls).some;
    }

    /** Whether an entity can't be under another as one of `cls`: every one has a body, or one that `cls` itself is on does. */
    noParentFor(cls: SimClass): boolean {
        const { dim, some } = this.bodiesOf(cls);
        return dim !== null && (!some || this.entities.some(ent => ent.hasBody && ent.slots.some(s => s.kind === "simulated" && s.cls === cls)));
    }

    /** The physics that `node` uses. `names`: what the file calls them. An import alone uses none. */
    private scanPhysics(node: ts.Node, names: Set<string>): void {
        if (ts.isImportDeclaration(node)) {
            const named = node.importClause?.namedBindings;
            if (named && ts.isNamedImports(named)) for (const one of named.elements) if (one.propertyName && PHYSICS_NAMES.includes(one.propertyName.text)) names.add(one.name.text);
            return;
        }
        if (ts.isIdentifier(node) && names.has(node.text)) {
            const own = ownName(this.checker, this.checker.getSymbolAtLocation(node));
            if (own === "Physics3D" || own === "PurrMeshCollider") this.usePhysics(3, node);
            else if (own === "Physics2D") this.usePhysics(2, node);
        }
        node.forEachChild(child => this.scanPhysics(child, names));
    }

    /** What the simulated files name of a Body that isn't its Body component's: a component the body must have to say it. */
    private scanBodies(node: ts.Node): void {
        const ofBody = (name: ts.Node, member: ts.Symbol | undefined): "filter" | "settings" | null => {
            const at = member?.declarations?.[0];
            const owner = at?.parent && (ts.isClassDeclaration(at.parent) || ts.isInterfaceDeclaration(at.parent)) ? at.parent.name?.text : undefined;
            if (owner !== "Body" && owner !== "BodyOptions" || !ownName(this.checker, member)) return null;
            const target = physicsComponentSpec(3, "Body")!.fields[name.getText()]?.target;
            return target === "filter" || target === "settings" ? target : null;
        };
        if (ts.isPropertyAccessExpression(node)) {
            const target = ofBody(node.name, this.checker.getSymbolAtLocation(node.name));
            if (target === "settings") this.usesBodySettings = true;
            if (target === "filter") {
                this.usesLayers = true;
                const at = node.parent;
                if (ts.isBinaryExpression(at) && at.left === node && at.operatorToken.kind >= ts.SyntaxKind.FirstAssignment
                    && at.operatorToken.kind <= ts.SyntaxKind.LastAssignment
                    || ts.isPrefixUnaryExpression(at) || ts.isPostfixUnaryExpression(at)) this.setsLayers = true;
            }
        } else if ((ts.isPropertyAssignment(node) || ts.isShorthandPropertyAssignment(node)) && ts.isObjectLiteralExpression(node.parent)) {
            const type = this.checker.getContextualType(node.parent);
            const target = type && ofBody(node.name, this.checker.getPropertyOfType(this.checker.getNonNullableType(type), node.name.getText()));
            if (target === "filter") {
                this.usesLayers = true;
                // Unit.spawn({ body: { layer: 2 } }), where new Physics3D.Body({ layer: 2 }) is the definition's own
                if (!ts.isNewExpression(node.parent.parent)) this.setsLayers = true;
            }
        }
        node.forEachChild(child => this.scanBodies(child));
    }

    /** Keep the direct local pose fast path when no simulated method can parent an entity. */
    private scanMatchFeatures(): void {
        const visit = (node: ts.Node): void => {
            if (this.parenting) return;
            if (ts.isCallExpression(node) && ts.isPropertyAccessExpression(node.expression)) {
                const name = node.expression.name.text;
                const arg = node.arguments[0];
                if (name === "setParent" || (name === "spawn" && arg && ts.isObjectLiteralExpression(arg)
                    && arg.properties.some(p => p.name && ts.isIdentifier(p.name) && p.name.text === "parent"))) {
                    this.parenting = true;
                }
            }
            node.forEachChild(visit);
        };
        for (const cls of this.all) {
            if (cls.kind !== "simulated") continue;
            for (const field of cls.fields) if (field.node.initializer) visit(field.node.initializer);
            for (const m of cls.methods) {
                if (m.kind === "view" || m.kind === "local" || m.kind === "viewCall" || !m.node.body) continue;
                visit(m.node.body);
            }
        }
    }

    private findEntity(file: ts.SourceFile, node: ts.Node): void {
        if (!ts.isVariableStatement(node)) {
            node.forEachChild(child => this.findNestedEntity(child));
            return;
        }
        const isConst = (node.declarationList.flags & ts.NodeFlags.Const) !== 0;
        for (const decl of node.declarationList.declarations) {
            if (!decl.initializer) continue;
            let init: ts.Expression = decl.initializer;
            while (ts.isParenthesizedExpression(init)) init = init.expression;
            const isDefine = ts.isCallExpression(init)
                && ownName(this.checker, this.checker.getSymbolAtLocation(init.expression)) === "defineEntity";
            if (!isDefine) {
                this.findNestedEntity(decl.initializer);
                continue;
            }
            if (!isConst) {
                this.problems.push(problemAt("PTS0004", decl.name,
                    "Declare defineEntity at the top level: export const Crate = defineEntity({ ... })"));
                continue;
            }
            if (!ts.isIdentifier(decl.name)) {
                this.problems.push(problemAt("PTS0008", decl.name,
                    "Give defineEntity a plain name: export const Crate = defineEntity({ ... })"));
                continue;
            }
            const name = decl.name.text;
            const call = init as ts.CallExpression;
            if (call.arguments.length !== 1 || !ts.isObjectLiteralExpression(call.arguments[0]!)) {
                this.problems.push(problemAt("PTS0002", call,
                    `defineEntity needs an object literal: ${name} = defineEntity({ body: new Physics3D.Body(), ... })`));
                continue;
            }
            const obj = call.arguments[0] as ts.ObjectLiteralExpression;
            const slots: SimEntitySlot[] = [];
            const seenClasses = new Set<SimClass>();
            let entityDim: PhysicsDim | null = null;
            let hasBody = false;
            for (const prop of obj.properties) {
                if (!ts.isPropertyAssignment(prop) && !ts.isShorthandPropertyAssignment(prop)) {
                    this.problems.push(problemAt("PTS0002", prop,
                        `Name each component in ${name}, like body: new Physics3D.Body() or crate: CrateState`));
                    continue;
                }
                if (!ts.isIdentifier(prop.name)) {
                    this.problems.push(problemAt("PTS0002", prop.name, "A defineEntity component needs a plain name"));
                    continue;
                }
                const key = prop.name.text;
                if (["position", "rotation", "localPosition", "localRotation", "localScale", "parent", "setParent", "angle", "owner", "isOwner", "alive", "local", "send", "giveOwnership", "removeOwnership", "snap", "destroy"].includes(key)) {
                    this.problems.push(problemAt("PTS0008", prop.name,
                        `"${key}" is reserved. Rename this component in ${name}.`));
                    continue;
                }
                let val: ts.Expression = ts.isPropertyAssignment(prop) ? prop.initializer : prop.name;
                while (ts.isParenthesizedExpression(val)) val = val.expression;
                const cls = ts.isIdentifier(val) ? this.classOf(this.checker.getSymbolAtLocation(val)) : undefined;
                if (cls) {
                    if (cls.kind !== "simulated") {
                        this.problems.push(problemAt("PTS0004", val,
                            `${cls.name} is an ${cls.kind}. defineEntity only takes Simulated classes and physics components.`));
                        continue;
                    }
                    if (cls.isAbstract) {
                        this.problems.push(problemAt("PTS0008", val,
                            `${cls.name} is abstract. Use a concrete subclass in defineEntity.`));
                        continue;
                    }
                    if (seenClasses.has(cls)) {
                        this.problems.push(problemAt("PTS0008", val,
                            `${cls.name} is listed twice in ${name}. Remove one.`));
                        continue;
                    }
                    seenClasses.add(cls);
                    slots.push({ key, kind: "simulated", cls, node: prop });
                    continue;
                }
                if (ts.isNewExpression(val)) {
                    const own = ownName(this.checker, this.checker.getSymbolAtLocation(val.expression));
                    if (own === "PurrAnimator") {
                        this.usesAnimator = true;
                        const options = new Map<string, ts.Expression>();
                        const args = val.arguments ?? [];
                        if (args.length > 1) {
                            this.problems.push(problemAt("PTS0002", val, "new PurrAnimator(...) takes at most one options object"));
                            continue;
                        }
                        if (args.length === 1) {
                            let arg = args[0]!;
                            while (ts.isParenthesizedExpression(arg)) arg = arg.expression;
                            if (!ts.isObjectLiteralExpression(arg)) {
                                this.problems.push(problemAt("PTS0002", arg, "new PurrAnimator({ ... }) takes an object literal of options"));
                                continue;
                            }
                            for (const p of arg.properties) {
                                if ((!ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) || !ts.isIdentifier(p.name)) {
                                    this.problems.push(problemAt("PTS0002", p, "options of PurrAnimator must be plain named properties"));
                                    continue;
                                }
                                options.set(p.name.text, ts.isPropertyAssignment(p) ? p.initializer : p.name);
                            }
                        }
                        slots.push({ key, kind: "animator", options, node: prop });
                        continue;
                    }
                    const nav = navNamed(own);
                    if (nav) {
                        const options = new Map<string, ts.Expression>();
                        const args = val.arguments ?? [];
                        if (navSlot(slots, nav)) {
                            this.problems.push(problemAt("PTS0008", val, `${name} can only have one ${own}. ${nav === "link" ? "For more, give it a list of them in code: Navigation.setLinks(this, [{ endPoint: ... }, { endPoint: ... }])." : "Remove one."}`));
                            continue;
                        }
                        if (args.length > 1) {
                            this.problems.push(problemAt("PTS0002", val, `new ${own}(...) takes at most one options object`));
                            continue;
                        }
                        if (args.length === 1 && !this.optionsOf(args[0]!, own!, options)) continue;
                        this.useNav(nav, val);
                        slots.push({ key, kind: nav, options, node: prop });
                        continue;
                    }
                    const spec = physicsComponentFromOwn(own);
                    if (spec) {
                        this.usePhysics(spec.dim, val);
                        if (entityDim === null) entityDim = spec.dim;
                        if (spec.tsName === "Body" || spec.tsName === "CharacterController") {
                            if (hasBody) {
                                this.problems.push(problemAt("PTS0008", val,
                                    `${name} can only have one physics Body or CharacterController. Remove one.`));
                                continue;
                            }
                            hasBody = true;
                        }
                        const options = new Map<string, ts.Expression>();
                        const args = val.arguments ?? [];
                        if (args.length > 1) {
                            this.problems.push(problemAt("PTS0002", val,
                                `new Physics${spec.dim}D.${spec.tsName}(...) takes at most one options object`));
                            continue;
                        }
                        if (args.length === 1 && !this.optionsOf(args[0]!, `Physics${spec.dim}D.${spec.tsName}`, options)) continue;
                        slots.push({
                            key, kind: "physics", dim: spec.dim, tsName: spec.tsName,
                            purr: spec.purr, schemaName: spec.schemaName, options, node: prop,
                        });
                        continue;
                    }
                }
                this.problems.push(problemAt("PTS0004", val,
                    `${name}.${key} must be a Simulated class or a physics component, like new Physics3D.Body(...)`));
            }
            this.parted(name, obj, slots);
            this.walks(name, slots);
            const entity: SimEntity = {
                name, node: decl, statement: node, file, doc: docOf(node),
                slots, physics: entityDim, hasBody,
            };
            this.entities.push(entity);
            this.byEntityNode.set(decl, entity);
        }
    }

    /** Refuses an agent whose object isn't its to move: a dynamic body's, which the physics step moves, or a 2D one's. And an obstacle or a link in 2D, or an obstacle that cuts away its own agent's ground. */
    private walks(name: string, slots: readonly SimEntitySlot[]): void {
        const agent = navSlot(slots, "agent"), obstacle = navSlot(slots, "obstacle"), link = navSlot(slots, "link");
        const body = slots.find((s): s is PhysicsSlot => s.kind === "physics" && s.tsName === "Body");
        const problem = agent && body && this.agentsBody(name, agent.options, body, body.options);
        if (problem) this.problems.push(problemAt("PTS0004", agent.node, problem));
        if (slots.some(s => s.kind === "physics" && s.dim === 2)) {
            if (obstacle) this.problems.push(problemAt("PTS0004", obstacle.node, `A PurrNavMeshObstacle is in the way on ground in 3D, and ${name} is in 2D. Remove it.`));
            if (link) this.problems.push(problemAt("PTS0004", link.node, `A PurrNavMeshLink leads over ground in 3D, and ${name} is in 2D. Remove it.`));
        }
        const itself = agent && obstacle && this.inItsOwnWay(name, agent, agent.options, obstacle, obstacle.options);
        if (itself) this.problems.push(problemAt("PTS0004", obstacle.node, itself));
    }

    /** What's wrong where an entity's agent and its obstacle are both on, and that carves, by what defineEntity or a spawn gives the two; null for nothing. (One without a hole is in everyone's way but its own agent's.) */
    inItsOwnWay(name: string, agent: NavSlot, walks: ReadonlyMap<string, ts.Expression>, obstacle: NavSlot, blocks: ReadonlyMap<string, ts.Expression>): string | null {
        const on = (said: ts.Expression | undefined, unsaid = true) => said ? this.checker.typeToString(this.checker.getTypeAtLocation(said)) === "true" : unsaid;
        if (!on(walks.get("enabled")) || !on(blocks.get("enabled")) || !on(blocks.get("carving"), false)) return null;
        return `${name}'s ${agent.key} and ${obstacle.key} are both on as it's spawned, and ${obstacle.key} carves, so it would cut away the ground it stands on. Give ${obstacle.key} enabled: false, ` +
            `and turn it on where you turn ${agent.key} off.`;
    }

    /** What's wrong with the agent of an entity with a `body`, by what defineEntity or a spawn gives the two; null for nothing. */
    agentsBody(name: string, agent: ReadonlyMap<string, ts.Expression>, body: PhysicsSlot, options: ReadonlyMap<string, ts.Expression>): string | null {
        if (body.dim === 2) {
            return `A PurrNavMeshAgent walks ground in 3D, and ${name}'s ${body.key} is a Physics2D.Body. In a 2D game, ask Navigation.findPath for the way and move the body along it.`;
        }
        const type = options.get("type"), moves = agent.get("updatePosition");
        if (moves && moves.kind !== ts.SyntaxKind.TrueKeyword) return null;
        if (type && this.constantText(type) !== "dynamic") return null;
        return `${name}'s ${body.key} is a dynamic Body, which the physics moves, so its PurrNavMeshAgent can't move it too. Give the Body type: "kinematic", ` +
            "or give the agent updatePosition: false and move the body by its desiredVelocity.";
    }

    /**
     * A physics component's options, as `new Physics3D.BoxCollider({ size, friction: 1 })` writes them, or with a constant
     * of them put in (`{ ...WHEEL, center }`): each by its name, a later one in an earlier one's place.
     */
    private optionsOf(given: ts.Expression, what: string, into: Map<string, ts.Expression>): boolean {
        const object = this.constantObject(given);
        if (!object) {
            this.problems.push(problemAt("PTS0002", given, `new ${what}({ ... }) takes an object literal of options, or a const of them from the top of a file`));
            return false;
        }
        for (const p of object.properties) {
            if (ts.isSpreadAssignment(p)) {
                const from = this.constantObject(p.expression);
                if (!from) {
                    this.problems.push(problemAt("PTS0002", p, `Options of ${what} can only be spread from a constant object, like ` +
                        "const WHEEL = { radius: 0.4 }; at the top of a file. Write them here instead."));
                    continue;
                }
                this.optionsOf(from, what, into);
                continue;
            }
            if ((!ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) || !ts.isIdentifier(p.name)) {
                this.problems.push(problemAt("PTS0002", p, `options of ${what} must be plain named properties`));
                continue;
            }
            into.set(p.name.text, ts.isPropertyAssignment(p) ? p.initializer : p.name);
        }
        return true;
    }

    /** The object literal `node` is, or that the const it names was given: undefined for anything else. */
    constantObject(node: ts.Expression): ts.ObjectLiteralExpression | undefined {
        while (ts.isParenthesizedExpression(node) || ts.isAsExpression(node) || ts.isSatisfiesExpression(node)) node = node.expression;
        if (ts.isObjectLiteralExpression(node)) return node;
        if (!ts.isIdentifier(node)) return undefined;
        let symbol = this.checker.getSymbolAtLocation(node);
        if (symbol && ts.isShorthandPropertyAssignment(node.parent)) symbol = this.checker.getShorthandAssignmentValueSymbol(node.parent);
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        const declared = symbol?.valueDeclaration;
        return declared && ts.isVariableDeclaration(declared) && declared.initializer
            && (ts.getCombinedNodeFlags(declared) & ts.NodeFlags.Const) !== 0 ? this.constantObject(declared.initializer) : undefined;
    }

    /** The options `node` writes out, there, by a const or in a `new PurrNavMeshLink`, into `into`. False where one isn't by its name. */
    constantOptions(node: ts.Expression, into: Map<string, ts.Expression>): boolean {
        while (ts.isParenthesizedExpression(node) || ts.isAsExpression(node) || ts.isSatisfiesExpression(node)) node = node.expression;
        if (ts.isNewExpression(node) && navNamed(ownName(this.checker, this.checker.getSymbolAtLocation(node.expression)))) {
            return !node.arguments?.length || this.constantOptions(node.arguments[0]!, into);
        }
        return this.constantObject(node)?.properties.every(p => {
            if (ts.isSpreadAssignment(p)) return this.constantOptions(p.expression, into);
            if (!ts.isPropertyAssignment(p) || !ts.isIdentifier(p.name)) return false;
            into.set(p.name.text, p.initializer);
            return true;
        }) ?? false;
    }

    /** Marks the colliders of an entity that are parts of it, and refuses wheels where they could hold nothing up. */
    private parted(name: string, obj: ts.ObjectLiteralExpression, slots: SimEntitySlot[]): void {
        // An entity has one component of a kind: the first collider of each is on it, and the others are its parts
        const here = new Set(slots.some(s => s.kind === "physics" && s.tsName === "CharacterController") ? ["Capsule"] : []);
        slots.forEach((slot, i) => {
            if (slot.kind !== "physics" || slot.tsName === "Body" || slot.tsName === "CharacterController" || slot.tsName === "Car") return;
            const tiles = slot.tsName === "TilemapCollider";
            const named = tiles && this.namesPart(slot.key, obj); // ...a part of the entity, as all its boxes are then
            const kind = tiles ? "Box" : slot.purr; // Boxes, the first of them on the entity
            if (!isWheel(slot) && !named && !here.has(kind)) {
                here.add(kind);
                return;
            }
            if (tiles && !named) return;
            const kept = `${tiles ? slot.purr : `Purr${slot.purr}`}_${slot.key}`;
            slots[i] = { ...slot, part: { kept: isWheel(slot) || named || this.namesPart(slot.key, obj) ? kept : null } };
            if (!/^[a-zA-Z_][a-zA-Z_0-9]*$/.test(slot.key)) {
                this.problems.push(problemAt("PTS0006", slot.node, `Rename ${slot.key} using ASCII letters, digits and underscores, like frontLeft`));
            }
        });
        // A tilemap no code names is one collider of several boxes, by the entity itself where that has no other of its own
        const own = slots.filter(s => s.kind === "physics" && s.tsName !== "Body" && s.tsName !== "Car" && !s.part);
        slots.forEach((slot, i) => {
            if (slot.kind === "physics" && slot.tsName === "TilemapCollider" && !slot.part && own.length > 1) slots[i] = { ...slot, part: { kept: null } };
        });
        const wheels = slots.filter(isWheel);
        const body = slots.find((s): s is PhysicsSlot => s.kind === "physics" && s.tsName === "Body");
        const [car, second] = slots.filter(s => s.kind === "physics" && s.tsName === "Car");
        if (second) this.problems.push(problemAt("PTS0008", second.node, `${name} has two Physics3D.Car: ${car!.key} and ${second.key}. Remove one.`));
        if (car && !body) {
            this.problems.push(problemAt("PTS0004", car.node, `A Physics3D.Car drives a Body, and ${name} has none. Add body: new Physics3D.Body({ mass: 1500 }) to ${name}.`));
            return;
        }
        if (car && !wheels.length) {
            this.problems.push(problemAt("PTS0004", car.node, `A Physics3D.Car drives its wheels, and ${name} has none. Add them, like ` +
                "frontLeft: new Physics3D.WheelCollider({ center: new Vec3(0.8, -0.1, 1.3) })."));
        }
        if (!wheels.length) return;
        const controller = slots.find(s => s.kind === "physics" && s.tsName === "CharacterController");
        if (!body) {
            this.problems.push(problemAt("PTS0004", wheels[0]!.node, controller
                ? `A wheel holds up a Body, and ${name}.${controller.key} is a CharacterController, which moves by itself. Use body: new Physics3D.Body({ mass: 1500 }) ` +
                    `in its place, or remove ${wheels.map(w => w.key).join(", ")}.`
                : `A wheel holds up a Body, and ${name} has none. Add body: new Physics3D.Body({ mass: 1500 }) to ${name}.`));
            return;
        }
        const type = body.options.get("type");
        if (type && this.constantText(type) === "static") {
            this.problems.push(problemAt("PTS0004", type, `A static body never moves, so ${name}'s wheels (${wheels.map(w => w.key).join(", ")}) would do nothing. ` +
                'Use type: "dynamic", or remove the wheels.'));
        }
    }

    /** The text `node` is, or that the const it names was given. */
    constantText(node: ts.Expression): string | undefined {
        while (ts.isParenthesizedExpression(node) || ts.isAsExpression(node) || ts.isSatisfiesExpression(node)) node = node.expression;
        if (ts.isStringLiteralLike(node)) return node.text;
        const type = this.checker.getTypeAtLocation(node);
        return type.isStringLiteral() ? type.value : undefined;
    }

    /** Whether the game's code asks or changes what a TilemapCollider's cells are, so each it names is a map of the Tiles package. */
    get digs(): boolean {
        return this.digging ??= this.sources.some(file => {
            if (!/\.\s*(?:isSolid|setSolid)\b/.test(file.text)) return false;
            const visit = (node: ts.Node): boolean => ts.isPropertyAccessExpression(node) && (node.name.text === "isSolid" || node.name.text === "setSolid")
                && ownName(this.checker, this.checker.getNonNullableType(this.checker.getTypeAtLocation(node.expression)).getSymbol()) === "Physics2D.TilemapCollider"
                || (ts.forEachChild(node, visit) ?? false);
            return visit(file);
        });
    }

    private digging: boolean | undefined;

    /** Whether the project's code reaches a collider by its name (`crate.lid`, a parameter, a spawn's option), past `definition`. */
    private namesPart(key: string, definition: ts.Node): boolean {
        const word = new RegExp(`(?<![\\w$])${key.replace(/\$/g, "\\$&")}(?![\\w$])`);
        const visit = (node: ts.Node): boolean => {
            if (node === definition) return false;
            if (ts.isPropertyAccessExpression(node) && node.name.text === key) return true;
            if (ts.isElementAccessExpression(node) && ts.isStringLiteralLike(node.argumentExpression) && node.argumentExpression.text === key) return true;
            if ((ts.isPropertyAssignment(node) || ts.isShorthandPropertyAssignment(node)) && node.name.getText() === key
                && ts.isCallExpression(node.parent.parent)) return true;
            if (ts.isBindingElement(node) && (node.propertyName ?? node.name).getText() === key) return true;
            if (ts.isParameter(node) && node.name.getText() === key) return true;
            return ts.forEachChild(node, visit) ?? false;
        };
        return this.sources.some(file => word.test(file.text) && visit(file));
    }

    /**
     * The component that keeps the collider a parameter asks for by its name, where that's a second one of its kind on
     * its entity; undefined for the one on the entity itself, which is asked for by its type. null after saying why not.
     */
    private extraPart(p: ts.ParameterDeclaration, tsName: string): string | null | undefined {
        const name = p.name.getText();
        const named = this.entities.flatMap(ent => ent.slots.filter((s): s is PhysicsSlot => s.kind === "physics" && s.key === name && s.tsName === tsName)
            .map(slot => ({ ent, slot })));
        const extra = named.find(n => n.slot.part), own = named.find(n => !n.slot.part);
        if (!extra) return undefined;
        if (own) {
            this.problems.push(problemAt("PTS0004", p, `${name} is ${extra.ent.name}'s second ${tsName} and ${own.ent.name}'s first, and a method is handed one or the ` +
                `other. Rename it in one of them.`));
            return null;
        }
        return extra.slot.part!.kept ?? undefined;
    }

    /** Refuses a method's wheels that no entity it runs for has, with those there are. */
    private wheelsAsked(cls: SimClass, isStatic: boolean, name: string, params: readonly SimParam[]): void {
        const asked = params.filter(p => p.type.k === "wheel" && p.component);
        if (!asked.length) return;
        const under = (c: SimClass, of: SimClass): boolean => c === of || (c.base ? under(c.base, of) : false);
        const classes = [...isStatic ? [] : [cls], ...params.flatMap(p => p.component === "simulated" && p.type.k === "entity" && p.type.of ? [p.type.of] : [])];
        const entities = this.entities.filter(ent => classes.every(c => ent.slots.some(s => s.kind === "simulated" && under(s.cls, c))));
        for (const p of asked) {
            if (entities.some(ent => ent.slots.some(s => isWheel(s) && s.key === p.name))) continue;
            const like = `${p.name}: new Physics3D.WheelCollider({ center: new Vec3(...), radius: 0.4 })`;
            if (!entities.length) {
                this.problems.push(problemAt("PTS0004", p.node, classes.length
                    ? `${name} asks for the wheel ${p.name}, and no defineEntity has ${classes.map(c => c.name).join(" and ")}. Put it in one with its wheels: ` +
                        `defineEntity({ ${classes.map(c => `${c.name[0]!.toLowerCase()}${c.name.slice(1)}: ${c.name}`).join(", ")}, body: new Physics3D.Body(), ${like} })`
                    : `${name} asks for the wheel ${p.name}, and no defineEntity has one. Add ${like} to an entity with a Body.`));
                continue;
            }
            const has = entities.filter(ent => wheelsOf(ent).length)
                .map(ent => `${ent.name}'s wheels are ${wheelsOf(ent).map(w => w.key).join(", ")}`).join("; ");
            const names = entities.map(e => e.name).join(" and ");
            const other = entities.flatMap(ent => ent.slots.filter(s => s.key === p.name).map(s => ({ ent, s })))[0];
            const wrong = other
                ? `${other.ent.name}.${p.name} is ${other.s.kind === "simulated" ? `the class ${other.s.cls.name}` : other.s.kind === "animator" ? "a PurrAnimator"
                    : isNavSlot(other.s) ? `a ${NAV_PARTS[other.s.kind].name}`
                    : `a Physics${other.s.dim}D.${other.s.tsName}`}, not a wheel.`
                : `${names} ${entities.length > 1 ? "have" : "has"} no wheel named ${p.name}.`;
            this.problems.push(problemAt("PTS0004", p.node, has ? `${wrong} ${has}. Name the parameter as one of them.`
                : `${wrong} ${names} ${entities.length > 1 ? "have" : "has"} no wheels. Add ${other ? like.replace(p.name, "frontLeft") : like} to defineEntity.`));
        }
    }

    private findNestedEntity(node: ts.Node): void {
        if (ts.isCallExpression(node)
            && ownName(this.checker, this.checker.getSymbolAtLocation(node.expression)) === "defineEntity") {
            this.problems.push(problemAt("PTS0002", node,
                "Move defineEntity to the top level: const Name = defineEntity({ ... })"));
            return;
        }
        node.forEachChild(child => this.findNestedEntity(child));
    }

    /**
     * `@after(...)` and `@before(...)`: each a method of the match (`Wolf.prototype.move`), a class's @simulate methods
     * (`Sheep`), or every other @simulate method (`Stages.Tick`), as the Purr names of the systems or handlers.
     */
    private order(): void {
        for (const { method, marks } of this.orders) {
            for (const mark of marks) {
                const into = mark.name === "after" ? method.after : method.before;
                const written = `@${mark.name}`;
                if (!mark.args.length) {
                    this.problems.push(problemAt("PTS0004", mark.node, `${written} needs a target: ${written}(Wolf.prototype.move), ${written}(Sheep) or ${written}(Stages.Tick)`));
                }
                for (const given of mark.args) {
                    const add = (names: readonly string[]) => {
                        for (const n of names) if (!into.includes(n)) into.push(n);
                    };
                    // () => Ball.prototype.first: what the arrow gives, which may be its own class or one declared below
                    let arg = given;
                    while (ts.isParenthesizedExpression(arg)) arg = arg.expression;
                    const arrow = ts.isArrowFunction(arg);
                    if (ts.isArrowFunction(arg)) {
                        if (arg.parameters.length || ts.isBlock(arg.body)) {
                            this.problems.push(problemAt("PTS0004", given, `${written} needs an arrow that returns the method: ${written}(() => Ball.prototype.first)`));
                            continue;
                        }
                        arg = arg.body;
                        while (ts.isParenthesizedExpression(arg)) arg = arg.expression;
                    }
                    const stage = this.stageOf(arg);
                    if (stage) {
                        if (method.kind !== "simulate") {
                            this.problems.push(problemAt("PTS0004", arg, `Order ${method.name} against another handler for the same event, e.g. ${written}(Other.prototype.method).`));
                            continue;
                        }
                        if (stage === "Physics") {
                            if (!this.physics) {
                                this.problems.push(problemAt("PTS0004", arg,
                                    `${written}(Stages.Physics) needs Physics3D or Physics2D, and this game uses neither`));
                                continue;
                            }
                            add([`${PACKAGE}PhysicsStages.Step`]);
                            continue;
                        }
                        if (stage === "Animation") {
                            if (!this.entities.some(ent => ent.slots.some(s => s.kind === "animator"))) {
                                this.problems.push(problemAt("PTS0004", arg,
                                    `${written}(Stages.Animation) needs an entity with a PurrAnimator, and this game has none`));
                                continue;
                            }
                            add(["Animator.AnimatorStages.Step"]);
                            continue;
                        }
                        // The first or the last of the ticks, which side of a step it's on being purrc's to say
                        const place = mark.name === "after" ? "Last" : "First";
                        if (method.tick && method.tick !== place) {
                            this.problems.push(problemAt("PTS0051", mark.node, `${method.name} can't run both before and after every other tick. Remove @before(Stages.Tick) or @after(Stages.Tick).`));
                        }
                        method.tick = place;
                        continue;
                    }
                    const target = this.orderTarget(arg);
                    if (target && "methods" in target) {
                        if (target.kind !== "simulated" || method.kind !== "simulate") {
                            this.problems.push(problemAt("PTS0004", arg, target.kind !== "simulated"
                                ? `${target.name} isn't a simulated class. Give ${written} a simulated class, a method or Stages.Tick.`
                                : `Order ${method.name} against a handler, e.g. ${written}(${target.name}.prototype.other).`));
                            continue;
                        }
                        if (target === method.owner) {
                            const other = target.methods.find(m => m.kind === "simulate" && m !== method);
                            const fix = other
                                ? `Name one method: ${written}(() => ${target.name}.${other.isStatic ? "" : "prototype."}${other.name})`
                                : `Remove ${written} or name a different simulated class.`;
                            this.problems.push(problemAt("PTS0004", given, `${target.name} can't be ordered against itself. ${fix}`));
                            continue;
                        }
                        if (!arrow && this.notYet(target, given)) {
                            this.problems.push(problemAt("PTS0004", given, `${target.name} is declared later in the file. Use an arrow: ${written}(() => ${target.name})`));
                            continue;
                        }
                        const theirs = target.methods.filter(m => m.kind === "simulate");
                        if (!theirs.length) {
                            this.problems.push(problemAt("PTS0004", arg, `${target.name} has no @simulate methods to order against`));
                            continue;
                        }
                        add(theirs.map(m => m.purr));
                        continue;
                    }
                    if (target) {
                        const what = method.kind === "simulate" ? "a @simulate method" : `an @on(${method.event}) method`;
                        const same = target.kind === method.kind && (method.kind === "simulate" || target.event === method.event);
                        const named = `${target.owner.name}.${target.isStatic ? "" : "prototype."}${target.name}`;
                        if (target === method) {
                            this.problems.push(problemAt("PTS0004", given, `${method.name} can't be ordered against itself`));
                        } else if (!arrow && this.notYet(target.owner, given)) {
                            // TypeScript can't name a class in its own decorators, or one declared below: an arrow can
                            this.problems.push(problemAt("PTS0004", given, `${target.owner.name} isn't declared yet here. Use an arrow: ${written}(() => ${named})`));
                        } else if (!same) {
                            this.problems.push(problemAt("PTS0004", arg, `${method.name} is ${what}, but ${target.owner.name}.${target.name} isn't. ${written} needs two of the same kind.`));
                        } else {
                            add([target.purr]);
                        }
                        continue;
                    }
                    this.problems.push(problemAt("PTS0004", arg, `${written} cannot target ${arg.getText()}. Use a simulated method, class or stage.`));
                }
            }
        }
        // Overrides read above their classes' bases, so what one replaces has its order already
        for (const [method, replaced] of this.replaces) {
            if (this.orders.some(o => o.method === method)) continue;
            method.after.push(...replaced.after);
            method.before.push(...replaced.before);
            if (replaced.tick) method.tick = replaced.tick;
        }
    }

    /** Whether `cls` isn't declared yet where `at` is: its own class, or one below it in the file. */
    private notYet(cls: SimClass, at: ts.Node): boolean {
        return cls.file === at.getSourceFile() && cls.node.end > at.getStart();
    }

    /** `Stages.Tick`'s Tick. */
    private stageOf(arg: ts.Expression): string | undefined {
        const own = ownName(this.checker, this.checker.getSymbolAtLocation(arg));
        return own?.startsWith("Stages.") ? own.slice("Stages.".length) : undefined;
    }

    /** What `@after(...)` names: a simulated class, or one of its marked methods. */
    private orderTarget(arg: ts.Expression): SimClass | SimMethod | undefined {
        const symbol = this.checker.getSymbolAtLocation(arg);
        const cls = this.classOf(symbol);
        if (cls) return cls;
        if (!ts.isPropertyAccessExpression(arg) || !symbol) return undefined;
        for (const d of symbol.declarations ?? []) {
            if (!ts.isMethodDeclaration(d)) continue;
            const owner = ts.isClassDeclaration(d.parent) ? this.byNode.get(d.parent) : undefined;
            const method = owner?.methods.find(m => m.node === d);
            if (method) return method;
        }
        return undefined;
    }

    /** The simulated class of a class symbol's declaration. */
    classOf(symbol: ts.Symbol | undefined): SimClass | undefined {
        if (!symbol) return undefined;
        if (symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        for (const d of symbol.declarations ?? []) {
            const cls = ts.isClassDeclaration(d) ? this.byNode.get(d) ?? this.sharedEvent(d, symbol) : undefined;
            if (cls) return cls;
        }
        return undefined;
    }

    /** An event of the project's .purr files, as the class purr.generated.d.ts has of it: none of the game's own classes. */
    private sharedEvent(node: ts.ClassDeclaration, symbol: ts.Symbol): SimClass | undefined {
        const name = this.shared.name(this.checker, symbol), fields = this.shared.events.get(name);
        if (!fields) return undefined;
        let cls = this.sharedEvents.get(name);
        if (cls) return cls;
        const written = new Map(node.members.filter(ts.isPropertyDeclaration).map(m => [m.name.getText(), m]));
        cls = {
            name, kind: "event", node, file: node.getSourceFile(), doc: "", statics: [], behaviorTrees: [], locals: [], pageTyped: new Map(), methods: [],
            staticsName: "", base: null, isAbstract: false,
            fields: fields.map(([field, type]) => ({ name: field, purr: purrWord(field), type, node: written.get(field)!, doc: "", isStatic: false, correction: undefined })),
        };
        this.sharedEvents.set(name, cls);
        return cls;
    }
    private readonly sharedEvents = new Map<string, SimClass>();

    private compiled(decorator: ts.Decorator): boolean {
        const name = this.markOf(decorator);
        return name === "native" || name === "worker";
    }

    /** The decorator's name where it's one of the framework's. */
    private markOf(decorator: ts.Decorator): string | undefined {
        return markOf(this.checker, decorator);
    }

    /** The match runs nothing of a class that isn't simulated, so what is marked in one would be lost without a word. */
    private unread(node: ts.ClassLikeDeclaration): void {
        for (const member of node.members) {
            const marks = ts.canHaveDecorators(member) ? (ts.getDecorators(member) ?? []).filter(d => this.markOf(d) && !this.compiled(d)) : [];
            const mark = marks[0], names = marks.map(d => this.markOf(d));
            if (!mark || names.includes("command") && names.includes("local") && node.name && ts.isSourceFile(node.parent)) continue; // (scanLocalCommands)
            const name = this.markOf(mark)!, its = member.name?.getText() ?? "it";
            this.problems.push(problemAt("PTS0004", mark, `${node.name?.text ?? "This class"} doesn't extend Simulated, so @${name} does nothing here. ` +
                `Move ${its} to a class that does.`));
        }
    }

    private find(file: ts.SourceFile, node: ts.Node): void {
        if (!ts.isClassDeclaration(node)) {
            // A simulated class inside a function or a block isn't one the match can have
            node.forEachChild(child => this.findNested(child));
            return;
        }
        node.members.forEach(member => member.forEachChild(child => this.findNested(child)));
        const extended = this.baseOf(node);
        if (!extended) this.unread(node);
        if (!extended && !node.members.some(m => ts.isMethodDeclaration(m) && ts.getDecorators(m)?.some(d =>
            this.compiled(d)))) return;
        const base = extended?.root ?? "Simulated";
        if (!node.name) {
            this.problems.push(problemAt("PTS0008", node, `Give this class a name: class Runner extends ${extended?.written ?? base}`));
            return;
        }
        if (node.typeParameters?.length) {
            this.problems.push(problemAt("PTS0008", node.name, `Remove the type parameters from ${node.name.text}. Simulated classes can't be generic.`));
            return;
        }
        const name = node.name.text;
        const cls: SimClass = {
            name, kind: BASES[base], node, file, doc: docOf(node), ...(!extended ? { nativeOnly: true } : {}),
            fields: [], statics: [], behaviorTrees: [], locals: [], again: [], pageTyped: new Map(), methods: [], filters: [], staticsName: `${name}Statics`,
            base: null, isAbstract: (ts.getCombinedModifierFlags(node) & ts.ModifierFlags.Abstract) !== 0,
        };
        this.all.push(cls);
        this.byNode.set(node, cls);
        if (extended?.above) this.above.set(cls, extended.above);
    }

    /** The class each class under another extends, once every class is found. */
    private link(): void {
        for (const [cls, node] of this.above) {
            const base = this.byNode.get(node);
            if (base) {
                cls.base = base;
                continue;
            }
            this.problems.push(problemAt("PTS0008", cls.node.name ?? cls.node, `${cls.name} extends ${node.name?.text ?? "a class"}, which the build can't find. ` +
                "Declare it at the top level of a file that tsconfig.json includes."));
            this.all.splice(this.all.indexOf(cls), 1);
            this.byNode.delete(cls.node);
        }
    }

    private findNested(node: ts.Node): void {
        if (ts.isClassDeclaration(node) || ts.isClassExpression(node)) {
            const base = this.baseOf(node);
            if (base) {
                this.problems.push(problemAt("PTS0008", node.name ?? node, `Move this class to the top level of its file. Classes that extend ${base.written} can't be nested.`));
                return;
            }
            this.unread(node);
        }
        node.forEachChild(child => this.findNested(child));
    }

    /**
     * What a class extends: Simulated, Input or MatchEvent (`root`), directly or through another simulated class
     * (`above`, its declaration). Undefined for a class of the page's; an input or an event under another is refused.
     */
    private baseOf(node: ts.ClassLikeDeclaration):
        { root: keyof typeof BASES; above: ts.ClassDeclaration | null; written: string } | undefined {
        const heritage = node.heritageClauses?.find(h => h.token === ts.SyntaxKind.ExtendsKeyword)?.types[0];
        if (!heritage) return undefined;
        const symbol = this.checker.getSymbolAtLocation(heritage.expression);
        const own = ownName(this.checker, symbol);
        const written = heritage.expression.getText();
        if (own === "Simulated" || own === "Input" || own === "MatchEvent") return { root: own, above: null, written };
        // A class that extends another class: simulated where one of those above it extends Simulated
        const type = this.checker.getTypeAtLocation(heritage.expression);
        let root: keyof typeof BASES | undefined;
        for (let at = type.getConstructSignatures()[0]?.getReturnType(); at;) {
            const name = ownName(this.checker, at.getSymbol());
            if (name === "Simulated" || name === "MatchEvent" || name === "Input") {
                root = name;
                break;
            }
            at = this.checker.getBaseTypes(at as ts.InterfaceType)[0];
            if (!at || !(at.flags & ts.TypeFlags.Object)) break;
        }
        if (!root) return undefined;
        if (root !== "Simulated") {
            const what = root === "Input" ? "an input" : "an event";
            this.problems.push(problemAt("PTS0008", heritage, `${written} is ${what}. Extend ${root} directly and declare its fields here.`));
            return undefined;
        }
        const aliased = symbol && symbol.flags & ts.SymbolFlags.Alias ? this.checker.getAliasedSymbol(symbol) : symbol;
        const declaration = aliased?.declarations?.find(ts.isClassDeclaration);
        if (!declaration) {
            this.problems.push(problemAt("PTS0008", heritage, `${node.name?.text ?? "This class"} extends ${written}, which isn't a top-level class. Extend the simulated class by its name.`));
            return undefined;
        }
        return { root, above: declaration, written };
    }

    private read(cls: SimClass): void {
        if (cls.kind === "event") {
            this.readEvent(cls);
            return;
        }
        if (cls.nativeOnly) {
            for (const member of cls.node.members) {
                if (ts.isMethodDeclaration(member) && ts.getDecorators(member)?.some(d =>
                    this.compiled(d))) this.method(cls, member);
            }
            return;
        }
        // Read fields before methods so `@onChanged("field")` finds fields declared below the handler.
        for (const member of cls.node.members) {
            if (ts.isPropertyDeclaration(member)) this.field(cls, member);
        }
        // (...and those that a constructor's parameters are)
        for (const member of cls.node.members) if (ts.isConstructorDeclaration(member)) this.constructorOf(cls, member);
        for (const member of cls.node.members) {
            if (ts.isPropertyDeclaration(member) || ts.isConstructorDeclaration(member)) continue;
            if (ts.isMethodDeclaration(member)) this.method(cls, member);
            else if (ts.isGetAccessor(member) || ts.isSetAccessor(member)) {
                // (Any other is read as a method: accessors.ts)
                const mark = ts.getDecorators(member)?.[0];
                this.problems.push(problemAt("PTS0002", mark?.expression ?? member, `A ${ts.isGetAccessor(member) ? "getter" : "setter"} can't have ${mark?.getText().replace(/\(.*/s, "") ?? "this"}. Use a method.`));
            } else if (ts.isClassStaticBlockDeclaration(member)) {
                this.problems.push(problemAt("PTS0002", member, "Simulated classes can't have static blocks. Use a static @on(Events.Started) method."));
            } else if (!ts.isSemicolonClassElement(member) && !ts.isIndexSignatureDeclaration(member)) {
                this.problems.push(problemAt("PTS0002", member, "This member isn't supported in a simulated class"));
            }
        }
    }

    /** A simulated class's constructor: the match runs it as it makes one (making.ts). */
    private constructorOf(cls: SimClass, node: ts.ConstructorDeclaration): void {
        if (!node.body) return; // An overload's signature
        if (cls.kind === "input") {
            this.problems.push(problemAt("PTS0008", node, "An input can't have a constructor. Set its fields where they're declared."));
            return;
        }
        const params: SimParam[] = [], kept: { param: SimParam; field: SimField; owner: SimClass }[] = [];
        for (const p of node.parameters) {
            if (!ts.isIdentifier(p.name)) {
                this.problems.push(problemAt("PTS0002", p, `A constructor can't take ${p.name.getText()}. Write options: ${p.type?.getText() ?? "Options"}.`));
                continue;
            }
            if (p.dotDotDotToken) {
                this.problems.push(problemAt("PTS0002", p, `A constructor can't take ...${p.name.text}. Take a list: ${p.name.text}: ${p.type && listed(p.type) ? p.type.getText() : "i32[]"}.`));
                continue;
            }
            if (!p.type && !p.initializer) {
                this.problems.push(problemAt("PTS0001", p.name, `${p.name.text} needs a type, like ${p.name.text}: f32.`));
                continue;
            }
            const given = this.checker.getTypeAtLocation(p);
            if (this.pageTypes.has(given)) {
                if (ts.getModifiers(p)?.length) this.isPages(cls, p, p.name.text);
                const holds = this.pageTypes.holds(given);
                this.problems.push(problemAt("PTS0001", p.name, `A constructor can't take ${p.name.text}, it's this machine's. ${instead(holds, `Use it in ${madeIn(holds, cls.name)}.`)}`));
                continue;
            }
            const type = this.typeOfParam(p, p.name), param = type && this.mayLeaveOut(p, p.name, type);
            if (!param) continue;
            const why = ENTITYS_OWN.has(type.k) ? "Ask for it in an @on(Events.Spawned) method." : NOT_MADE_WITH.has(type.k) ? "Pass the values it needs." : null;
            if (why) {
                this.problems.push(problemAt("PTS0001", p.name, `A constructor can't take ${spoken(type)}. ${why}`));
                continue;
            }
            params.push(param);
            if (!ts.getModifiers(p)?.length) continue;
            const field = this.fieldOfParam(cls, p, p.name, param.type);
            if (field) kept.push({ param, ...field });
        }
        cls.methods.push({
            // (What lowers a method reads its name, its parameters and its body, which a constructor has the last two of)
            name: "constructor", node: node as unknown as ts.MethodDeclaration, owner: cls, kind: "helper", isStatic: false, event: null, eventOf: null, verified: false,
            withOwnership: false, isAsync: false, params, sender: null, returns: VOID, doc: docOf(node), purr: this.functions.method(cls, "constructor", false),
            after: [], before: [], isAbstract: false,
            begins: { written: node, starts: [], kept, keptFirst: false, ...params.length < node.parameters.length ? { refused: true as const } : {} },
        });
    }

    /** Whether the field `node` of `name`, which the match has whole, is refused for its type: one of the page's objects. */
    private cantHoldPages(node: ts.PropertyDeclaration | ts.PropertySignature | ts.ParameterDeclaration, name: string): boolean {
        const type = this.checker.getTypeAtLocation(node);
        if (!this.pageTypes.has(type)) return false;
        this.problems.push(problemAt("PTS0001", node.name, `The match can't hold ${node.name.getText()}, it's this machine's. ${instead(this.pageTypes.holds(type), `Remove it from ${name}.`)}`));
        return true;
    }

    /** Whether the field `node` is this machine's by its type, as if it had `@local`: one of the page's objects. */
    private isPages(cls: SimClass, node: ts.PropertyDeclaration | ts.ParameterDeclaration, name: string): boolean {
        const type = this.checker.getTypeAtLocation(node);
        if (!this.pageTypes.has(type)) return false;
        cls.locals.push(name);
        cls.pageTyped.set(name, this.pageTypes.holds(type));
        return true;
    }

    /** The field a constructor's parameter is, `constructor(private speed: f32)`: a new one of `cls`, or one above it that it declares again. */
    private fieldOfParam(cls: SimClass, p: ts.ParameterDeclaration, at: ts.Identifier, type: PType): { readonly field: SimField; readonly owner: SimClass } | null {
        const name = at.text;
        for (let owner = cls.base; owner; owner = owner.base) {
            const field = owner.fields.find(f => f.name === name);
            if (field && sameType(field.type, type)) return { field, owner };
            if (!field && !owner.statics.some(f => f.name === name) && !owner.locals.includes(name)) continue;
            this.problems.push(problemAt("PTS0008", at, field ? twoTypes(name, type, field.type, owner.name)
                : `${owner.name} already has ${name}. Rename one.`));
            return null;
        }
        if (this.cantKeep(at, name, type)) return null;
        const field: SimField = { name, purr: purrWord(name), node: p, type, doc: docOf(p), isStatic: false, correction: undefined };
        cls.fields.push(field);
        return { field, owner: cls };
    }

    /** An event's class holds its fields, which it carries, and nothing else. */
    private readEvent(cls: SimClass): void {
        for (const member of cls.node.members) {
            if (ts.isPropertyDeclaration(member) && !(ts.getCombinedModifierFlags(member) & ts.ModifierFlags.Static)
                && !ts.getDecorators(member)?.length) {
                this.field(cls, member);
                if (cls.fields.at(-1)?.node === member && cls.fields.at(-1)!.type.k === "event") {
                    this.problems.push(problemAt("PTS0001", member, "An event can't hold another event. Copy the values it needs."));
                }
            } else if (!ts.isSemicolonClassElement(member)) {
                this.problems.push(problemAt("PTS0008", member, `Event ${cls.name} can only have fields. Handle it in an @on(${cls.name}) method of a simulated class.`));
            }
        }
    }

    private decorators(node: ts.HasDecorators): Mark[] {
        const out: Mark[] = [];
        for (const d of ts.getDecorators(node) ?? []) {
            const { callee, call } = decoratorOf(d);
            const name = ownName(this.checker, this.checker.getSymbolAtLocation(callee));
            if (!name && ts.isIdentifier(callee) && callee.text === "dontPredict") {
                this.problems.push(problemAt("PTS0004", d, "@dontPredict is now @dontExtrapolate. Rename it here and in the import."));
                continue;
            }
            if (!name) {
                this.problems.push(problemAt("PTS0004", d, "Unknown decorator. A simulated class can use @simulate, @shouldPredict, @on, @onChanged, @command, @withOwnership, @secret, @view, " +
                    "@viewCall, @local, @position, @rotation, @matchResult, @verified, @after, @before and @worker; an input's fields @absolute, @dontExtrapolate, @accumulate and @precision."));
                continue;
            }
            out.push({ name, node: d, called: !!call, args: call ? call.arguments : [] });
        }
        return out;
    }

    private field(cls: SimClass, node: ts.PropertyDeclaration): void {
        if (!ts.isIdentifier(node.name)) {
            this.problems.push(problemAt("PTS0002", node.name, "A simulated field needs a plain name"));
            return;
        }
        const name = node.name.text;
        const isStatic = !!ts.getCombinedModifierFlags(node) && (ts.getCombinedModifierFlags(node) & ts.ModifierFlags.Static) !== 0;
        const marks = this.decorators(node);
        const had = fieldAbove(cls, name);
        if (had && (isStatic || marks.some(m => m.name !== "local") || had.isLocal !== marks.some(m => m.name === "local") || !had.isLocal && !had.field)) {
            this.problems.push(problemAt("PTS0008", node.name, `${had.owner.name} already declares ${name}. Rename it in ${cls.name}.`));
            return;
        }
        if (had?.field) {
            const { field, owner } = had, { worked: _, ...held } = field, own = !node.type ? field.type : node.questionToken ? this.mayBeLeftOut(this.fieldType(node), node.name) : this.fieldType(node);
            if (own && isNarrower(own, field.type)) cls.again!.push({ field: { ...held, node }, owner });
            else if (own) this.problems.push(problemAt("PTS0008", node.name, twoTypes(name, own, field.type, owner.name)));
            return;
        }
        const pose = marks.find(m => m.name === "position" || m.name === "rotation");
        if (pose && (marks.length !== 1 || pose.called || cls.kind === "input")) {
            this.problems.push(problemAt("PTS0004", pose.node, `Use @${pose.name} alone, without parentheses, on a simulated field`));
            return;
        }
        // What a late player's guessed input does with the field
        const guesses = marks.filter(m => GUESSES.has(m.name));
        let guess: SimField["guess"];
        if (guesses.length > 0) {
            const first = guesses[0]!;
            if (cls.kind !== "input") {
                this.problems.push(problemAt("PTS0004", first.node, `@${first.name} goes on an input's fields: it says ` +
                    `${first.name === "accumulate" ? "that each sim.setInput adds to one until a tick takes it" : "what a late player's guessed input does with one"}. Remove it from ${name}.`));
                return;
            }
            if (first.called) {
                this.problems.push(problemAt("PTS0004", first.node, `@${first.name} takes nothing. Write @${first.name} ${name} without parentheses.`));
                return;
            }
            if (guesses.length > 1) {
                this.problems.push(problemAt("PTS0004", guesses[1]!.node, guesses[1]!.name === first.name
                    ? `${name} already has @${first.name}. Remove this one.`
                    : `${name} can't have both @${first.name} and @${guesses[1]!.name}: a guess ${GUESSES.get(first.name)!.does} and ${GUESSES.get(guesses[1]!.name)!.does}. Keep one.`));
                return;
            }
            guess = GUESSES.get(first.name)!.purr;
        }
        const fine = marks.find(m => m.name === "precision");
        let precision: number | undefined;
        if (fine) {
            const step = fine.args[0] && ts.isNumericLiteral(fine.args[0]) ? Number(fine.args[0].text.replace(/_/g, "")) : NaN;
            const why = cls.kind !== "input" ? `@precision goes on an input's TrackedTransform: it says how finely one is sent. Remove it from ${name}.`
                : marks.filter(m => m.name === "precision").length > 1 ? `${name} already has @precision. Keep one.`
                : fine.args.length !== 1 || !(step >= 0.0001 && step <= 0.1)
                    ? "@precision takes one number, from 0.0001 to 0.1 metres: @precision(0.001) is a millimetre."
                : null;
            if (why) {
                this.problems.push(problemAt("PTS0004", fine.node, why));
                return;
            }
            precision = step;
        }
        const result = marks.find(m => m.name === "matchResult");
        if (result) {
            const why = cls.kind === "input" ? `An input is one player's, and the result is the match's. Move ${name} to a class that extends Simulated.`
                : marks.length !== 1 || result.called ? "Use @matchResult alone, without parentheses, on a static field."
                : !isStatic ? `Every ${cls.name} has its own ${name}, and a match has one result. Make it static: @matchResult static ${name}.`
                : null;
            if (why) {
                this.problems.push(problemAt("PTS0016", result.node, why));
                return;
            }
        }
        if (marks.some(m => m.name === "local")) {
            if (isStatic || cls.kind === "input") {
                this.problems.push(problemAt("PTS0004", node, isStatic ? "A static field can't be @local. Use a variable outside the class." : "An input's fields can't be @local"));
                return;
            }
            cls.locals.push(name);
            return;
        }
        for (const m of marks) {
            if (m === pose || m === result || m === fine || guesses.includes(m)) continue;
            this.problems.push(problemAt("PTS0004", m.node, `@${m.name} only works on methods. Remove it from this field.`));
        }
        if (isStatic && cls.kind === "input") {
            this.problems.push(problemAt("PTS0001", node, "An input can't have static fields. Each player has their own input."));
            return;
        }
        if (!isStatic && (cls.kind === "simulated" ? !marks.length && this.isPages(cls, node, name) : this.cantHoldPages(node, cls.name))) return;
        if (!pose && this.isOwnTyped(node, "BehaviorTree")) {
            if (!isStatic || !(ts.getCombinedModifierFlags(node) & ts.ModifierFlags.Readonly)) {
                this.problems.push(problemAt("PTS0004", node.name, `Make ${name} \`static readonly\`. A BehaviorTree<T> is built once, when the match starts.`));
                return;
            }
            this.pendingBehaviorTrees.push({ cls, node, name });
            return;
        }
        const written = this.fieldType(node), type = node.questionToken ? this.mayBeLeftOut(written, node.name) : written;
        if (!type || this.cantKeep(node.name, name, type)) return;
        const instead = cls.kind === "input" && valueOf(type).k === "text" && this.enumFor(this.checker.getNonNullableType(this.checker.getTypeAtLocation(node.name)), name);
        if (instead) {
            this.problems.push(problemAt("PTS0001", node.name, `An input can't hold a string. Use ${instead}.`));
            return;
        }
        if (cls.kind === "input" && ["text", "list", "map", "set", "linkSettings"].includes(valueOf(type).k)) {
            this.problems.push(problemAt("PTS0001", node.name, `An input can't hold ${spoken(type)}. Use numbers, booleans or Vec2, or send it with a @command.`));
            return;
        }
        if (cls.kind === "input" && valueOf(type).k === "struct" && holdsText(type, this.shared.fields)) {
            this.problems.push(problemAt("PTS0001", node.name, `An input can't hold ${spoken(type)}, which has a string, list, Map or Set in it. ` +
                "Use a struct of numbers, booleans and vectors, or send it with a @command."));
            return;
        }
        if (fine && !(type.k === "struct" && type.of.own && type.of.name === "TrackedTransform")) {
            this.problems.push(problemAt("PTS0004", fine.node, `@precision needs a TrackedTransform, and ${name} is ${spoken(type)}. Change its type or remove the decorator.`));
            return;
        }
        if (guess === "Accumulate" && !ADDS_UP.has(type.k)) {
            this.problems.push(problemAt("PTS0004", guesses[0]!.node, `@accumulate adds up numbers, booleans and vectors, and ${name} is ${spoken(type)}. ` +
                "Change its type, or remove the decorator: every tick has the last one set."));
            return;
        }
        const correction = pose?.name === "position" ? "Position" : pose ? "Rotation" : undefined;
        if (pose && type.k !== "float" && (correction === "Position"
            ? type.k !== "vec2" && type.k !== "vec3" : type.k !== "quat")) {
            const allowed = correction === "Position" ? "a number, Vec2 or Vec3" : "a Quat or a number in radians";
            this.problems.push(problemAt("PTS0004", pose.node, `@${pose.name} needs ${allowed}. Change ${name}'s type or remove the decorator.`));
            return;
        }
        const field: SimField = { name, purr: purrWord(name), node, type, doc: docOf(node), isStatic, correction, guess, precision, result: !!result };
        if (result) {
            const why = this.whyNoResult(cls, field);
            if (why) {
                this.problems.push(problemAt("PTS0016", node.name, why));
                return;
            }
            this.matchResult = field;
            this.matchResultOf = cls;
        }
        (isStatic ? cls.statics : cls.fields).push(field);
    }

    /** Whether the field `name` can't be of `type`, after saying at `at` what to write instead. */
    private cantKeep(at: ts.Node, name: string, type: PType): boolean {
        const part = holdsPart(type);
        const why = type.k === "event" || type.k === "input" ? `${spoken(type)} can't be a field. Handle events with @on and take inputs as a @simulate parameter.`
            : part === "wheel" ? `${name} can't keep a wheel: it's a part of its car. Ask for it by its name where you use it, ` +
                "like drive(frontLeft: Physics3D.WheelCollider), or keep the car and use car.frontLeft."
            : part ? `${name} can't keep ${articled(part)}: it's its entity's. Ask for this entity's where you use it, like ${NAV_PARTS[part].like}, ` +
                "or keep the other entity's own class and call a method of it."
            : type.k === "linkData" ? `${name} can't keep an OffMeshLinkData: it's the agent's link as it is in this tick. Keep what you need of it, like to = Vec3.zero for its endPos.`
            : type.k === "obstacleSettings" ? `${name} can't keep an obstacle's settings. Write them where you call Navigation.setObstacle, and keep what differs, like radius: f32 = 1.`
            : type.k === "rayHit" ? `${name} can't keep ${spoken(type)}: it's what this tick found. Keep what you need of it, ` +
                `like ${type.wheel ? "slip: f32 = 0" : "distance: f32 = 0"} or ${name}Point = ${type.dim === 3 ? "Vec3" : "Vec2"}.zero.`
            : null;
        if (why) this.problems.push(problemAt("PTS0001", at, why));
        return !!why;
    }

    /** Why a static marked @matchResult can be no result, with what to write instead; null where it can. */
    private whyNoResult(cls: SimClass, field: SimField): string | null {
        const { name, type } = field;
        if (type.k !== "struct" && !(type.k === "shared" && !this.shared.components.has(type.name))) {
            return `@matchResult needs a type of your own, and ${name} is ${spoken(type)}. Put it in one: type ${cls.name}Result = { ${name}: ` +
                `${field.node.type?.getText() ?? this.checker.typeToString(this.checker.getBaseTypeOfLiteralType(this.checker.getTypeAtLocation(field.node.name)))} }, then @matchResult static result: ${cls.name}Result.`;
        }
        const object = this.objectIn(type, new Set());
        if (object) {
            return `${object.at} is an object of the match (${spoken(object.type).replace(/^an? /, "")}), which is gone when the match is over. ` +
                "Store its player (PlayerID), a number or a name instead.";
        }
        if (!this.matchResult) return null;
        const at = this.matchResult.node;
        const file = at.getSourceFile();
        return `A match has one result, and ${this.matchResultOf!.name}.${this.matchResult.name} is it (${file.fileName.split(/[\\/]/).at(-1)} line ` +
            `${file.getLineAndCharacterOfPosition(at.name.getStart(file)).line + 1}). Put both in one type and mark a static of that type.`;
    }

    /** The first field in a result that holds an entity, and what it holds. */
    private objectIn(type: PType, seen: Set<SimStruct | string>, at = ""): { at: string; type: PType } | null {
        switch (type.k) {
        case "entity": case "defined": case "wheel": case "agent": case "obstacle": case "link": return { at, type };
        case "list": case "set": case "maybe": return this.objectIn(type.of, seen, at);
        case "map": return this.objectIn(type.key, seen, at) ?? this.objectIn(type.value, seen, at);
        case "struct":
            if (seen.has(type.of)) return null;
            seen.add(type.of);
            for (const f of type.of.fields) {
                const found = this.objectIn(f.type, seen, `${type.of.name}.${f.name}`);
                if (found) return found;
            }
            return null;
        case "shared":
            if (seen.has(type.name)) return null;
            seen.add(type.name);
            for (const [field, of] of this.shared.fields) {
                const found = field.startsWith(`${type.name}.`) ? this.objectIn(of, seen, field) : null;
                if (found) return found;
            }
            return null;
        default: return null;
        }
    }

    /** Once every method is lowered: a result nothing sets would be its default in every match. */
    resultUnset(): Problem | null {
        const result = this.matchResult;
        if (!result || this.matchResultSet) return null;
        const of = result.type.k === "struct" ? result.type.of.fields[0]?.name : undefined;
        return problemAt("PTS0016", result.node.name, `No simulated code sets ${result.name}, so every match would end with the same result. Set it before the match ` +
            `finishes, in a @simulate or @on method: ${this.matchResultOf!.name}.${result.name}${of ? `.${of}` : ""} = ...`);
    }

    /** The type of a field: its annotation, or its initializer's. */
    private fieldType(node: ts.PropertyDeclaration): PType | null {
        if (node.type) return this.typeOfNode(node.type, node.name);
        if (!node.initializer) {
            this.problems.push(problemAt("PTS0001", node.name, `${node.name.getText()} needs a type, like : f32 or : Vec3, or an initializer`));
            return null;
        }
        const container = this.containerFromInit(node.initializer, node.name);
        if (container !== undefined) return container;
        return this.typeOfType(this.checker.getTypeAtLocation(node.initializer), node.name);
    }

    /** ...null, with no word, for anything else and where the match has no such type. */
    containerQuietly(init: ts.Expression): PType | null {
        const before = this.problems.length;
        return this.tried(() => {
            const got = this.containerFromInit(init, init, false);
            return got && this.problems.length === before ? got : null;
        }, got => !!got);
    }

    /** `new Map([["low", 1]])`, `new Set(["a", "b"])`: the type that what they start with gives. Undefined for an empty one and a copy. */
    private filledWith(e: ts.NewExpression, text: string): PType | null | undefined {
        const [of, more] = e.arguments ?? [], list = of && !more ? bare(of) : undefined;
        if (!/^(?:Map|Set)$/.test(text) || !list || !ts.isArrayLiteralExpression(list) || !list.elements.length || list.elements.some(ts.isSpreadElement)) return undefined;
        const pairs = pairsOf(e), keys = pairs ? pairs.map(([key]) => key) : list.elements;
        if (text === "Map" && !pairs) return undefined;
        const [one, held] = this.checker.getTypeArguments(this.checker.getTypeAtLocation(e) as ts.TypeReference).map(t => this.checker.getBaseTypeOfLiteralType(t));
        const key = one && keys.every(k => Number.isInteger(this.outside.value(k))) && one.flags & ts.TypeFlags.Number ? INT : one ? this.typeOfType(one, e) : null;
        return text === "Set" ? this.setOf(key, e) : this.mapOf(key, held ? this.typeOfType(held, e) : null, e);
    }

    /** Reads explicit type arguments on `new Map<K, V>()` / `new Set<T>()` so `i32` is preserved instead of erasing to `number`. */
    containerFromInit(init: ts.Expression, at: ts.Node, requireTypeArgs = true): PType | null | undefined {
        let e = init;
        while (ts.isParenthesizedExpression(e)) e = e.expression;
        if (!ts.isNewExpression(e) || !ts.isIdentifier(e.expression)) return undefined;
        const text = e.expression.text;
        const filled = e.typeArguments ? undefined : this.filledWith(e, text);
        if (filled !== undefined) return filled;
        if (text === "Map") {
            const ta = e.typeArguments;
            if (!ta || ta.length !== 2) {
                if (!requireTypeArgs) return undefined;
                this.problems.push(problemAt("PTS0001", at, `Add this Map's types: new Map<PlayerID, i32>() or ${at.getText()}: Map<string, i32> = new Map()`));
                return null;
            }
            return this.mapOf(this.typeOfNode(ta[0]!, ta[0]!), this.typeOfNode(ta[1]!, ta[1]!), e);
        }
        if (text === "Set") {
            const ta = e.typeArguments;
            if (!ta || ta.length !== 1) {
                if (!requireTypeArgs) return undefined;
                this.problems.push(problemAt("PTS0001", at, `Add this Set's type: new Set<i32>() or ${at.getText()}: Set<i32> = new Set()`));
                return null;
            }
            return this.setOf(this.typeOfNode(ta[0]!, ta[0]!), e);
        }
        return undefined;
    }

    /** `type` of what may have no value, `none` there: null after saying that the match always has one. */
    private orNone(type: PType | null, none: None, at: ts.Node): PType | null {
        const may = type && orNone(type, none);
        if (type && !may) this.alwaysThere(type, none, at);
        return may;
    }

    /** ...of a field or a parameter that may be left out, `aim?: Vec3`. */
    private mayBeLeftOut(type: PType | null, at: ts.Node): PType | null {
        const may = type && leftOut(type);
        if (type && !may) this.alwaysThere(type, "undefined", at);
        return may;
    }

    private alwaysThere(type: PType, none: None, at: ts.Node): void {
        this.problems.push(problemAt("PTS0001", at, `${spoken(type).replace(/^a/, "A")} is never ${none === "undefined" ? "undefined" : "null"} here. Use a boolean, like ready = false.`));
    }

    /** A type as written. null after saying why the match can't hold it. */
    typeOfNode(node: ts.TypeNode, at: ts.Node): PType | null {
        if (node.kind === ts.SyntaxKind.NumberKeyword) return FLOAT;
        if (node.kind === ts.SyntaxKind.BooleanKeyword) return BOOL;
        if (node.kind === ts.SyntaxKind.VoidKeyword) return VOID;
        if (node.kind === ts.SyntaxKind.StringKeyword) return TEXT;
        if (node.kind === ts.SyntaxKind.AnyKeyword || node.kind === ts.SyntaxKind.UnknownKeyword) {
            const { message, as } = this.anys.said(node);
            this.problems.push({ ...problemAt("PTS0001", node, message), ...as ? { fix: { from: node.getText(), to: as } } : {} });
            return null;
        }
        if (ts.isParenthesizedTypeNode(node)) return this.typeOfNode(node.type, at);
        const element = listed(node); // (That code only reads a list changes nothing in the match)
        if (element) return this.listOf(this.typeOfNode(element, at), node, at);
        if (ts.isUnionTypeNode(node)) {
            // What may have no value: Runner | null, Vec3 | undefined
            const none = noneWritten(node.types);
            const rest = node.types.filter(t => !isNull(t) && t.kind !== ts.SyntaxKind.UndefinedKeyword);
            const family = rest.length > 1 ? this.oneFamily(rest, node) : undefined;
            const picked = family === undefined && rest.length > 1 ? this.pickedOf(this.checker.getTypeAtLocation(node), node) : undefined;
            if (picked !== undefined) return picked;
            if (rest.length === 1 || family !== undefined) {
                const one = family !== undefined ? family : this.typeOfNode(rest[0]!, at);
                return none ? this.orNone(one, none, node) : one;
            }
        }
        const written = ts.isTypeReferenceNode(node) ? node.typeName : ts.isImportTypeNode(node) && !node.isTypeOf ? node.qualifier : undefined;
        if (written) { // (A name, or import("@purrnet/cheetah").i32)
            const { typeArguments } = node as ts.TypeReferenceNode | ts.ImportTypeNode, symbol = this.checker.getSymbolAtLocation(written);
            const shared = this.shared.types.get(this.shared.name(this.checker, symbol));
            if (shared) return shared;
            const own = ownName(this.checker, symbol), named = ownEnumNamed(own), nav = navNamed(own);
            if (named) return named;
            if (nav) {
                this.useNav(nav, node);
                return NAV[nav];
            }
            switch (own) {
            case "f32": return FLOAT;
            case "i32": return INT;
            case "Vec2": return VEC2;
            case "Vec3": return VEC3;
            case "Int3": return INT3;
            case "Quat": return QUAT;
            case "PlayerID": case "Sender": return PLAYER;
            case "Devices": return { k: "devices" };
            case "BodyType": return BODY_TYPE;
            case "Geometry.Mesh": return GEO_MESH;
            case "Geometry.Bounds": return GEO_BOUNDS;
            case "Navigation.NavMesh": return NAV_MESH;
            case "Navigation.Path": return NAV_PATH;
            case "Navigation.Hit": return NAV_HIT;
            case "Navigation.NearestPoint": return NAV_NEAREST;
            case "Navigation.GroundPoint": return NAV_GROUND;
            case "PurrNavMeshObstacleOptions": return OBSTACLE_SETTINGS;
            case "PurrNavMeshLinkOptions": return LINK_SETTINGS;
            case "OffMeshLinkData": return LINK_DATA;
            case "Chunk": case "Chunks.Loading": case "Chunks.Unloading": return CHUNK;
            case "Audience": return AUDIENCE;
            case "VisibilityGroup": return VISIBILITY_GROUP;
            case "PurrAnimator": this.usesAnimator = true; return ANIMATOR;
            case "AnimatorStateInfo": this.usesAnimator = true; return ANIM_STATE_INFO;
            case "AnimatorTransitionInfo": this.usesAnimator = true; return ANIM_TRANSITION_INFO;
            case "PlayerCamera": return PLAYER_CAMERA;
            case "Simulated": case "Entity": case "EntityHandle": case "EntityTarget": return { k: "entity", of: null };
            case "Physics3D.RayHit": this.usePhysics(3, node); return { k: "rayHit", dim: 3 };
            case "Physics2D.RayHit": this.usePhysics(2, node); return { k: "rayHit", dim: 2 };
            case "Physics3D.WheelHit": this.usePhysics(3, node); return { k: "rayHit", dim: 3, wheel: true };
            case "Physics3D.WheelCollider": this.usePhysics(3, node); return WHEEL;
            }
            if (own?.startsWith("Events.")) return { k: "event", name: own.slice("Events.".length), of: null };
            if (own?.startsWith("Physics3D.")) {
                const rest = own.slice("Physics3D.".length);
                if (rest in PHYSICS3D_EVENTS) {
                    this.usePhysics(3, node);
                    return { k: "event", name: rest, of: null, physics: 3 };
                }
                if (rest === "CarDrive") {
                    this.usePhysics(3, node);
                    return CAR_DRIVE;
                }
                const spec = physicsComponentFromOwn(own);
                if (spec) {
                    this.usePhysics(3, node);
                    return { k: "physicsComp", dim: 3, name: spec.tsName, purr: spec.purr };
                }
            }
            if (own?.startsWith("Physics2D.")) {
                const rest = own.slice("Physics2D.".length);
                if (rest in PHYSICS2D_EVENTS) {
                    this.usePhysics(2, node);
                    return { k: "event", name: rest, of: null, physics: 2 };
                }
                const spec = physicsComponentFromOwn(own);
                if (spec) {
                    this.usePhysics(2, node);
                    return { k: "physicsComp", dim: 2, name: spec.tsName, purr: spec.purr };
                }
            }
            const cls = this.classOf(symbol);
            if (cls) return typeOfClass(cls);
            const enumeration = this.enumOf(symbol);
            if (enumeration) return enumeration;
            const alias = this.aliased(symbol, node, at);
            if (alias !== undefined) return alias;
            const struct = this.structOf(symbol, node);
            if (struct !== undefined) return struct;
            if (ts.isIdentifier(written)) {
                const tn = written.text;
                if (tn === "Readonly" && typeArguments?.length === 1) {
                    const of = this.typeOfNode(typeArguments[0]!, at);
                    if (!of || of.k === "struct" || of.k === "list") return of;
                }
                if (tn === "Map" || tn === "ReadonlyMap") {
                    const ta = typeArguments;
                    if (!ta || ta.length !== 2) {
                        this.problems.push(problemAt("PTS0001", node, `${tn} needs key and value types, like ${tn}<PlayerID, i32>`));
                        return null;
                    }
                    return this.mapOf(this.typeOfNode(ta[0]!, ta[0]!), this.typeOfNode(ta[1]!, ta[1]!), node);
                }
                if (tn === "Set" || tn === "ReadonlySet") {
                    const ta = typeArguments;
                    if (!ta || ta.length !== 1) {
                        this.problems.push(problemAt("PTS0001", node, `${tn} needs an element type, like ${tn}<i32>`));
                        return null;
                    }
                    return this.setOf(this.typeOfNode(ta[0]!, ta[0]!), node);
                }
            }
        }
        if (ts.isTypeLiteralNode(node)) {
            this.problems.push(problemAt("PTS0001", node, whyNameless(this.checker, node)));
            return null;
        }
        const type = this.checker.getTypeAtLocation(node), picked = this.pickedOf(type, at); // "idle", keyof typeof SPEEDS, (typeof KINDS)[number]
        if (picked !== undefined) return picked;
        this.refuseType(node.getText(), at, type);
        return null;
    }

    /** The type written at `node`, or `type` as an expression there has it. Null, with no word, where the match has none. */
    typeQuietly(node: ts.Node, type?: ts.Type): PType | null {
        const before = this.problems.length, asked = this.tried(() => {
            const got = type ? this.typeOfType(this.checker.getBaseTypeOfLiteralType(type), node) : this.typeOfNode(node as ts.TypeNode, node);
            return this.problems.length === before ? got : null;
        }, got => !!got);
        return asked;
    }

    /** A type TypeScript worked out (a field's initializer's). */
    typeOfType(type: ts.Type, at: ts.Node): PType | null {
        const none = type.isUnion() ? noneIn(type) : null;
        if (none) return this.orNone(this.typeOfType(this.checker.getNonNullableType(type), at), none, at);
        const shared = this.shared.typeOf(this.checker, type);
        if (shared) return shared;
        // A numeric member is also a NumberLiteral. Preserve its enum before widening to number.
        if (type.flags & ts.TypeFlags.EnumLike) {
            const enumeration = this.enumOf(type.getSymbol());
            if (enumeration) return enumeration;
        }
        if (type.flags & (ts.TypeFlags.Number | ts.TypeFlags.NumberLiteral)) return FLOAT;
        if (type.flags & (ts.TypeFlags.Boolean | ts.TypeFlags.BooleanLiteral)) return BOOL;
        if (type.flags & ts.TypeFlags.StringLike) return TEXT;
        if (this.checker.isArrayType(type)) {
            const element = this.checker.getTypeArguments(type as ts.TypeReference)[0];
            if (!element || element.flags & (ts.TypeFlags.Never | ts.TypeFlags.Any)) {
                this.problems.push(problemAt("PTS0001", at, `Add a type to this empty list: ${at.getText()}: i32[] = []`));
                return null;
            }
            return this.listOf(this.typeOfType(this.checker.getBaseTypeOfLiteralType(element), at), at, at);
        }
        const own = ownName(this.checker, type.getSymbol() ?? type.aliasSymbol);
        if (own === "Vec2") return VEC2;
        if (own === "Vec3") return VEC3;
        if (own === "Int3") return INT3;
        if (own === "Quat") return QUAT;
        if (own === "PlayerID" || own === "Sender") return PLAYER; // (= noPlayer)
        if (own === "BodyType") return BODY_TYPE;
        if (own === "Physics3D.CarDrive") return CAR_DRIVE;
        if (own === "Geometry.Mesh") return GEO_MESH;
        if (own === "Geometry.Bounds") return GEO_BOUNDS;
        if (own === "Navigation.NavMesh") return NAV_MESH;
        const named = ownEnumNamed(own);
        if (named) return named;
        if (own === "Navigation.Path") return NAV_PATH;
        if (own === "Navigation.Hit") return NAV_HIT;
        if (own === "Navigation.NearestPoint") return NAV_NEAREST;
        if (own === "Navigation.GroundPoint") return NAV_GROUND;
        if (own === "PurrNavMeshObstacleOptions") return OBSTACLE_SETTINGS;
        if (own === "PurrNavMeshLinkOptions") return LINK_SETTINGS;
        if (own === "OffMeshLinkData") return LINK_DATA;
        const nav = navNamed(own);
        if (nav) return NAV[nav];
        if (own === "Chunk") return CHUNK;
        if (own === "Audience") return AUDIENCE;
        if (own === "VisibilityGroup") return VISIBILITY_GROUP;
        const cls = this.classOf(type.getSymbol());
        if (cls) return typeOfClass(cls);
        if (type.flags & (ts.TypeFlags.Null | ts.TypeFlags.Undefined)) {
            const said = type.flags & ts.TypeFlags.Null ? "null" : "undefined";
            this.problems.push(problemAt("PTS0001", at, `${at.getText()} needs a type, like ${at.getText()}: Runner | ${said} = ${said}.`));
            return null;
        }
        const picked = type.isUnion() && this.pickedOf(type, at);
        if (picked) return picked;
        if (type.isUnion()) { // What a method with no type gives: an Idle or a Hunt
            const of = new Set(type.types.map(t => this.families.of(this.gamesNode(t.getSymbol()))));
            const group = of.size === 1 ? [...of][0] : undefined;
            if (group) return this.structOf(this.checker.getSymbolAtLocation(group.root.name!), at) ?? null;
        }
        const struct = this.structOf(nameOf(type), at);
        if (struct !== undefined) return struct;
        if (type.flags & ts.TypeFlags.Object && (type as ts.ObjectType).objectFlags & ts.ObjectFlags.ObjectLiteral) {
            this.problems.push(problemAt("PTS0001", at, whyNameless(this.checker, type.getSymbol()?.declarations?.[0] ?? at)));
            return null;
        }
        if (type.flags & ts.TypeFlags.Any && (at.parent as ts.NamedDeclaration).name === at) {
            this.problems.push(problemAt("PTS0001", at, `${at.getText()} has the type any. Give it one.`));
            return null;
        }
        this.refuseType(type.flags & ts.TypeFlags.StringLike ? "string"
            : this.checker.typeToString(this.checker.getBaseTypeOfLiteralType(type)), at, type);
        return null;
    }

    /** The settings of an obstacle, a link or a list of links that TypeScript asks for by `type`; null for any other. */
    settingsAsked(type: ts.Type | undefined): PType | null {
        if (!type) return null;
        type = this.checker.getNonNullableType(type);
        if (this.checker.isArrayType(type)) {
            const of = this.settingsAsked(this.checker.getTypeArguments(type as ts.TypeReference)[0]);
            return of?.k === "linkSettings" ? { k: "list", of } : null;
        }
        const own = ownName(this.checker, type.getSymbol());
        return own === "PurrNavMeshObstacleOptions" ? OBSTACLE_SETTINGS : own === "PurrNavMeshLinkOptions" ? LINK_SETTINGS : null;
    }

    /** A list of `element`: of a value, or of lists. */
    listOf(element: PType | null, node: ts.Node, at: ts.Node): PType | null {
        if (!element) return null;
        if (element.k === "map" || element.k === "set" || element.k === "event" || element.k === "input" || element.k === "devices"
            || element.k === "void" || element.k === "physicsComp" || element.k === "obstacleSettings" || element.k === "maybe") {
            this.problems.push(problemAt("PTS0001", node, element.k === "maybe" ? noneInside("A list", element) : `Lists can't hold ${spoken(element)}. Store values or entity references.`));
            return null;
        }
        void at;
        return { k: "list", of: element };
    }

    private isKey(type: PType): boolean {
        return isEnum(type) || ["int", "text", "player", "entity", "defined"].includes(type.k) || (type.k === "shared" && this.shared.enums.has(type.name));
    }

    /** A Map<K, V>: K is an i32, enum, string, PlayerID or entity. V is a value or list. */
    mapOf(key: PType | null, value: PType | null, node: ts.Node): PType | null {
        if (!key || !value) return null;
        if (value.k === "maybe") {
            this.problems.push(problemAt("PTS0001", node, noneInside("A Map", value)));
            return null;
        }
        if (!this.isKey(key)) {
            this.problems.push(problemAt("PTS0001", node, `A Map key can't be ${spoken(key)}. Use i32, an enum, string, PlayerID or an entity.`));
            return null;
        }
        if (value.k === "map" || value.k === "set" || value.k === "event" || value.k === "input" || value.k === "devices"
            || value.k === "void" || value.k === "physicsComp") {
            this.problems.push(problemAt("PTS0001", node, `A Map value can't be ${spoken(value)}. Use a number, boolean, string, vector, PlayerID, entity or list.`));
            return null;
        }
        return { k: "map", key, value };
    }

    /** A Set<K>: K is an i32, enum, string, PlayerID or entity. */
    setOf(key: PType | null, node: ts.Node): PType | null {
        if (!key) return null;
        if (!this.isKey(key)) {
            this.problems.push(problemAt("PTS0001", node, `A Set can't hold ${spoken(key)}. Use i32, an enum, string, PlayerID or an entity.`));
            return null;
        }
        return { k: "set", of: key };
    }

    private refuseType(written: string, at: ts.Node, type: ts.Type): void {
        const body = bodyOf(this.checker.getNonNullableType(type));
        if (!body && this.checker.getNonNullableType(type).isUnion()) {
            this.problems.push(problemAt("PTS0001", at, `The match can't hold ${written.replace(/\s+/g, " ")}. Pick one type.`));
            return;
        }
        const made = type.getSymbol()?.declarations?.[0];
        if (made && (!type.aliasSymbol || written.startsWith("{")) && (ts.isMappedTypeNode(made) || ts.isTypeLiteralNode(made)) && isGames(made)) {
            this.problems.push(problemAt("PTS0001", at, whyNameless(this.checker, made)));
            return;
        }
        const fix = /^Record</.test(written) ? "Use Map<K, V>." : body ? `Use ${body}.`
            : "Use f32, i32, boolean, string, Vec2, Vec3, Quat, PlayerID, an entity reference (Runner | null), a list, Map or Set.";
        this.problems.push(problemAt("PTS0001", at, `${written} isn't supported in simulated code. ${fix}`));
    }

    /** Where the problems of what an unmarked method takes and returns begin, once it's read that far. */
    private signatureFrom: number | null = null;

    private method(cls: SimClass, node: ts.MethodDeclaration): void {
        this.signatureFrom = null;
        const asked = this.isAsked(cls, node);
        if (asked) this.readMethod(cls, node);
        // (A @shouldPredict method is one that code may call too, which reads no mark)
        this.readMethod(cls, node, asked);
        if (this.signatureFrom === null || this.problems.length === this.signatureFrom) return;
        // The page's own helper may take an element or be generic. It's an error where simulated code calls it (Helpers)
        const signature = this.problems.splice(this.signatureFrom);
        const at = cls.methods.findIndex(m => m.node === node);
        const flags = ts.getCombinedModifierFlags(node), name = (node.name as ts.Identifier).text;
        const read = at >= 0 ? cls.methods.splice(at, 1)[0]! : {
            name, node, owner: cls, kind: "helper" as const, isStatic: !!cls.isModule || (flags & ts.ModifierFlags.Static) !== 0, event: null, eventOf: null,
            verified: false, withOwnership: false, isAsync: (flags & ts.ModifierFlags.Async) !== 0, params: [], sender: null, returns: VOID,
            doc: docOf(node), purr: this.functionOf(cls, node, name, (flags & ts.ModifierFlags.Static) !== 0), after: [], before: [], isAbstract: (flags & ts.ModifierFlags.Abstract) !== 0,
        };
        cls.methods.push({ ...read, signature });
    }

    /** A method's name in Purr. (Two files may have one name, and a class may have a file's) */
    private functionOf(cls: SimClass, node: ts.MethodDeclaration, name: string, isStatic: boolean): string {
        return cls.isModule ? this.functions.of(`${cls.name}_${name}`, `${cls.file.fileName}:${node.pos}`) : this.functions.method(cls, name, isStatic);
    }

    /** Whether `node` is a `@shouldPredict` method, by its own mark or by that of the one it overrides. */
    private isAsked(cls: SimClass, node: ts.MethodDeclaration): boolean {
        if (cls.kind !== "simulated") return false;
        if (ts.getDecorators(node)?.some(d => this.markOf(d) === "shouldPredict")) return true;
        if (!ts.isIdentifier(node.name) || ts.getCombinedModifierFlags(node) & ts.ModifierFlags.Static) return false;
        for (let at = cls.base; at; at = at.base) {
            const above = at.methods.find(m => m.name === (node.name as ts.Identifier).text);
            if (above) return !above.isStatic && !!filterOf(above);
        }
        return false;
    }

    /** `unmarked`: a `@shouldPredict` method, read as the one that code calls. */
    private readMethod(cls: SimClass, node: ts.MethodDeclaration, unmarked = false): void {
        if (!ts.isIdentifier(node.name)) {
            this.problems.push(problemAt("PTS0002", node.name, "A simulated method needs a plain name"));
            return;
        }
        const name = node.name.text;
        const flags = ts.getCombinedModifierFlags(node);
        const isStatic = !!cls.isModule || (flags & ts.ModifierFlags.Static) !== 0;
        const isAsync = (flags & ts.ModifierFlags.Async) !== 0;
        if ((cls.kind === "simulated" || cls.kind === "plain") && (unmarked || !ts.getDecorators(node)?.length) && (node.asteriskToken || node.typeParameters?.length)) this.signatureFrom = this.problems.length;
        if (node.asteriskToken) {
            if (!unmarked && this.isAsked(cls, node)) {
                this.problems.push(problemAt("PTS0004", node.name, `A @shouldPredict method can't be a generator: it's asked at once. Remove the * from ${name}.`));
                return;
            }
            this.problems.push(problemAt("PTS0002", node.name, `${name} can't be a generator. Use an async method with await Match.wait(seconds).`));
            return;
        }
        if (node.typeParameters?.length) {
            this.problems.push(problemAt("PTS0002", node.name, `Remove the type parameters from ${name}. Simulated methods can't be generic.`));
            return;
        }
        const isAbstract = (flags & ts.ModifierFlags.Abstract) !== 0 || ts.isMethodSignature(node as ts.Node); // (an interface's)
        if (!node.body && !isAbstract) return; // An overload's signature
        if (this.localCommands.has(node)) return;
        const written = unmarked ? [] : this.decorators(node);
        if (isAbstract && written.length) {
            this.problems.push(problemAt("PTS0004", written[0]!.node, `Remove the decorator from abstract ${name}. ` + (written[0]!.name === "shouldPredict"
                ? "Mark the methods that implement it in subclasses." : "Implement it in subclasses and call it from a decorated method.")));
            return;
        }
        // @after(...) and @before(...) say where it runs, beside its one mark
        const orders = written.filter(m => m.name === "after" || m.name === "before");
        const dev = written.find(m => m.name === "dev");
        if (dev && (!written.some(m => m.name === "command") || dev.args.length)) {
            this.problems.push(problemAt("PTS0004", dev.node, "Use @dev on a @command method."));
            return;
        }
        const secret = written.find(m => m.name === "secret");
        if (secret && !written.some(m => m.name === "command")) {
            this.problems.push(problemAt("PTS0004", secret.node, `@secret only works on a @command: @command @secret ${name}(...). To keep a component from players, use Visibility.setComponent.`));
            return;
        }
        const marks = written.filter(m => !orders.includes(m) && m !== dev && m !== secret);
        let kind: MethodKind = "helper";
        let event: string | null = null;
        if (cls.kind === "input") {
            if (name === "sample" && !isStatic && !marks.length) kind = "sample";
            else {
                this.problems.push(problemAt("PTS0002", node.name, `An input can only have sample(devices: Devices). Remove ${name}.`));
                return;
            }
        }
        // @on(...) @local or @onChanged(...) @local, in either order, is one mark: this machine's, as it hears the
        // event; @verified with them hears it once the server confirmed its tick. @command @withOwnership is an owner-only command.
        const verifiedMark = marks.find(m => m.name === "verified");
        let verified = !!verifiedMark;
        const eventMark = marks.find(m => m.name === "on" || m.name === "onChanged");
        const heardHere = marks.length === (verified ? 3 : 2) && !!eventMark
            && marks.some(m => m.name === "local");
        const ownershipMark = marks.find(m => m.name === "withOwnership");
        const withOwnership = !!ownershipMark;
        const ownedCommand = marks.length === 2 && marks.some(m => m.name === "command") && withOwnership;
        if (verifiedMark && marks.some(m => m.name === "viewCall")) {
            this.problems.push(problemAt("PTS0004", verifiedMark.node, `A @viewCall that waits for the server is written @viewCall({ verified: true }) ${name}(...). Remove @verified.`));
            return;
        }
        if (verifiedMark && !heardHere) {
            const heard = marks.find(m => m.name === "on")?.args[0]?.getText() ?? "Hit";
            this.problems.push(problemAt("PTS0004", verifiedMark.node, `Use @verified with @local and @on(${heard}) or @onChanged("field").`));
            return;
        }
        if (ownershipMark && !ownedCommand) {
            this.problems.push(problemAt("PTS0004", ownershipMark.node, `@withOwnership only works on an instance @command: @command @withOwnership ${name}(...)`));
            return;
        }
        if (marks.length > 1 && !heardHere && !ownedCommand) {
            this.problems.push(problemAt("PTS0004", marks[1]!.node, `${name} has two roles. Keep either @${marks[0]!.name} or @${marks[1]!.name}.`));
            return;
        }
        const mark = heardHere ? eventMark
            : ownedCommand ? marks.find(m => m.name === "command") : marks[0];
        let eventOf: SimClass | null = null;
        let eventPhysics: PhysicsDim | undefined;
        let eventChunk = false;
        let changedField: SimMethod["changedField"];
        let priority: SimMethod["priority"] = "normal";
        if (mark) {
            switch (mark.name) {
            case "simulate": kind = "simulate"; break;
            case "shouldPredict": kind = "shouldPredict"; break;
            case "command": kind = "command"; break;
            case "view": kind = "view"; break;
            case "viewCall": {
                // @viewCall, or @viewCall({ verified: true }): the option View(...) takes
                kind = "viewCall";
                const options = mark.args[0];
                if (mark.called) {
                    const property = mark.args.length === 1 && ts.isObjectLiteralExpression(options!) && options.properties.length === 1
                        ? options.properties[0]! : null;
                    const value = property && ts.isPropertyAssignment(property) && ts.isIdentifier(property.name)
                        && property.name.text === "verified" ? property.initializer : null;
                    if (!value || (value.kind !== ts.SyntaxKind.TrueKeyword && value.kind !== ts.SyntaxKind.FalseKeyword)) {
                        this.problems.push(problemAt("PTS0004", mark.node, "@viewCall's options must be { verified: true } or { verified: false }. Without options, write @viewCall."));
                        return;
                    }
                    verified = value.kind === ts.SyntaxKind.TrueKeyword;
                }
                break;
            }
            case "native":
                kind = "native";
                if (!isStatic || isAsync || mark.called) {
                    this.problems.push(problemAt("PTS0004", mark.node, "Use @native on a synchronous static method, e.g. @native static scale(xs: Float32Array)."));
                    return;
                }
                break;
            case "worker": {
                // @worker, or @worker({ priority: "background" }): the priority of its calls that say none
                kind = "worker";
                if (mark.called) {
                    const options = mark.args[0];
                    const property = mark.args.length === 1 && ts.isObjectLiteralExpression(options!) && options.properties.length === 1
                        ? options.properties[0]! : null;
                    const value = property && ts.isPropertyAssignment(property) && ts.isIdentifier(property.name)
                        && property.name.text === "priority" ? property.initializer : null;
                    const said = value && (ts.isStringLiteral(value) || ts.isNoSubstitutionTemplateLiteral(value)) ? value.text : null;
                    if (said !== "normal" && said !== "urgent" && said !== "background") {
                        // At the word, where TypeScript says the same of a wrong one: the lowering's is the one said
                        this.problems.push(problemAt("PTS0004", value ? property!.name! : mark.node, "@worker's options must be { priority: \"normal\" }, " +
                            "{ priority: \"urgent\" } or { priority: \"background\" }. Without options, write @worker."));
                        return;
                    }
                    priority = said;
                }
                break;
            }
            case "onChanged": {
                kind = heardHere ? "local" : "on";
                const arg = mark.args[0];
                if (!arg || mark.args.length !== 1 || (!ts.isStringLiteral(arg) && !ts.isNoSubstitutionTemplateLiteral(arg))) {
                    this.problems.push(problemAt("PTS0004", mark.node,
                        `@onChanged needs a field name as a string: @onChanged("heat")`));
                    return;
                }
                const fieldName = arg.text;
                let foundField: SimField | undefined;
                let fieldOwner: SimClass | undefined;
                if (isStatic) {
                    foundField = cls.statics.find(f => f.name === fieldName);
                    fieldOwner = foundField ? cls : undefined;
                }
                if (!foundField) {
                    for (let at: SimClass | null = cls; at; at = at.base) {
                        const hit = at.fields.find(f => f.name === fieldName);
                        if (hit) { foundField = hit; fieldOwner = at; break; }
                        if (at.locals.includes(fieldName)) {
                            this.problems.push(problemAt("PTS0004", arg, at.pageTyped.has(fieldName) ? `@onChanged can't watch ${fieldName}, it's this machine's. Watch a field of the match.`
                                : `@onChanged("${fieldName}") can't watch a @local field. Watch a simulated field.`));
                            return;
                        }
                    }
                }
                if (!foundField || !fieldOwner) {
                    const existsOtherSide = isStatic
                        ? cls.fields.some(f => f.name === fieldName)
                        : cls.statics.some(f => f.name === fieldName);
                    const isAccessor = cls.node.members.some(m => ["get", "set"].includes(wasWritten(m)?.as ?? "") && wasWritten(m)!.name === fieldName);
                    this.problems.push(problemAt("PTS0004", arg, isAccessor ? `@onChanged can't watch ${fieldName}, it has a getter. Watch a field the getter reads.` : existsOtherSide
                        ? `"${fieldName}" is ${isStatic ? "not static" : "static"}. Make this @onChanged method ${isStatic ? "non-static" : "static"} too.`
                        : `${cls.name} has no ${isStatic ? "static " : ""}field "${fieldName}" to watch`));
                    return;
                }
                const unwatchable = new Set(["text", "list", "map", "set", "struct", "geoMesh", "navMesh", "navPath", "linkSettings", "animator", "physicsComp", "event", "input", "devices", "void"]);
                if (unwatchable.has(foundField.type.k)) {
                    this.problems.push(problemAt("PTS0004", arg,
                        `@onChanged("${fieldName}") can't watch ${spoken(foundField.type)}. Use a number, boolean, vector, Quat, PlayerID, enum or entity field.`));
                    return;
                }
                const staticField = fieldOwner.statics.includes(foundField);
                event = `Changed<${staticField ? `${fieldOwner.staticsName}.${foundField.purr}` : `${fieldOwner.name}.${foundField.purr}`}>`;
                changedField = { owner: fieldOwner, field: foundField, isStatic: staticField, paramCount: 0 };
                break;
            }
            case "on": {
                kind = heardHere ? "local" : "on";
                const arg = mark.args[0];
                const symbol = arg ? this.checker.getSymbolAtLocation(arg) : undefined;
                const own = ownName(this.checker, symbol);
                event = own?.startsWith("Events.") ? own.slice("Events.".length) : null;
                if (own === "Chunks.Loading" || own === "Chunks.Unloading") {
                    event = own;
                    eventChunk = true;
                } else if (own?.startsWith("Physics3D.") && own.slice("Physics3D.".length) in PHYSICS3D_EVENTS) {
                    event = own.slice("Physics3D.".length);
                    eventPhysics = 3;
                    this.usePhysics(3, arg!);
                } else if (own?.startsWith("Physics2D.") && own.slice("Physics2D.".length) in PHYSICS2D_EVENTS) {
                    event = own.slice("Physics2D.".length);
                    eventPhysics = 2;
                    this.usePhysics(2, arg!);
                }
                const custom = this.classOf(symbol);
                if (custom?.kind === "event") {
                    event = custom.name;
                    eventOf = custom;
                } else if (!eventPhysics && !eventChunk && (!event || ![...EVENTS, ...SHOWN].includes(event))) {
                    this.problems.push(problemAt("PTS0004", mark.node, `@on needs an event: ${[...EVENTS, ...SHOWN].map(e => `Events.${e}`).join(", ")}, ` +
                        "a Physics3D or Physics2D event, or a class that extends MatchEvent."));
                    return;
                }
                if (kind === "on" && !eventPhysics && SHOWN.includes(event!)) {
                    this.problems.push(problemAt("PTS0004", mark.node, `Events.${event} only runs on this machine. Add @local: @on(Events.${event}) @local ${name}()`));
                    return;
                }
                if (kind === "local" && !eventOf && !eventPhysics && !HEARD.includes(event!)) {
                    this.problems.push(problemAt("PTS0004", mark.node, `Events.${event} runs only in the match. Remove @local.`));
                    return;
                }
                if (!eventOf && !isStatic && (event === "PlayerJoined" || event === "PlayerLeft")) {
                    this.problems.push(problemAt("PTS0004", node.name, `Events.${event} isn't tied to an entity. Make ${name} static.`));
                    return;
                }
                if (event === "Started" && !isStatic) {
                    this.problems.push(problemAt("PTS0004", node.name, `Events.Started runs before any entity exists. Make it static: @on(Events.Started) static ${name}()`));
                    return;
                }
                break;
            }
            case "local":
                this.problems.push(problemAt("PTS0004", mark.node, "Use @view to run every frame on this machine, or add an event: @on(Hit) @local flash(hit: Hit)"));
                return;
            default:
                this.problems.push(problemAt("PTS0004", mark.node, `@${mark.name} doesn't work on methods. Remove it.`));
                return;
            }
        }
        if (kind !== "view" && !/^[A-Za-z_][A-Za-z_0-9]*$/.test(name))
            this.problems.push(problemAt("PTS0006", node.name,
                `Rename ${name} using ASCII letters, digits and underscores`));
        // An override is the kind of what it replaces
        let replaced: SimMethod | undefined;
        // (a plain class's needs nothing of it: which of them runs is by the value's kind, where it's called)
        for (let at = cls.kind === "plain" ? null : cls.base; at && !replaced; at = at.base) replaced = at.methods.find(m => m.name === name);
        if (replaced && !unmarked) replaced = filterOf(replaced) ?? replaced;
        if (replaced) {
            const theirs = `${replaced.owner.name}.${name}`;
            if (isStatic || replaced.isStatic) {
                this.problems.push(problemAt("PTS0008", node.name, isStatic && replaced.isStatic
                    ? `${theirs} is already static. A static method can't be overridden, so rename ${cls.name}.${name}.`
                    : `${name} is ${isStatic ? "static" : "not static"}, but ${theirs} ${replaced.isStatic ? "is" : "isn't"}. Rename one.`));
                return;
            }
            if (isAbstract) {
                this.problems.push(problemAt("PTS0008", node.name, `${name} can't be abstract here because ${theirs} already has a body`));
                return;
            }
            if (replaced.kind === "command") {
                this.problems.push(problemAt("PTS0004", node.name, `${cls.name} can't override command ${theirs}. Have it call another method, and override that one.`));
                return;
            }
            const same = kind === replaced.kind && event === replaced.event && eventPhysics === replaced.eventPhysics
                && verified === replaced.verified;
            if (!marks.length) {
                kind = replaced.kind;
                event = replaced.event;
                eventOf = replaced.eventOf;
                eventPhysics = replaced.eventPhysics;
                changedField = replaced.changedField;
                verified = replaced.verified;
            } else if (!same && !(kind === "shouldPredict" && replaced.kind === "helper")) { // (A class may ask what its base only calls)
                this.problems.push(problemAt("PTS0004", marks[0]!.node, `Remove the decorator from ${name}. It overrides ${theirs}, which is already ${spokenKind(replaced)}.`));
                return;
            }
            if (isAsync !== replaced.isAsync) {
                this.problems.push(problemAt("PTS0004", node.name, `${name} must be ${replaced.isAsync ? "async" : "non-async"}, like ${theirs}`));
                return;
            }
        }
        if (withOwnership && isStatic) {
            this.problems.push(problemAt("PTS0004", ownershipMark!.node, `${name} is static, so it has no owner to check. Remove @withOwnership and take sender: Sender.`));
            return;
        }
        if (isAsync && (kind === "simulate" || kind === "command" || kind === "sample")) {
            this.problems.push(problemAt("PTS0004", node.name, kind === "simulate"
                ? "A @simulate method can't be async. Call an async helper method from it."
                : kind === "command"
                ? "A @command method can't be async. Call an async helper method from it."
                : "An input's sample can't be async"));
            return;
        }
        if (kind === "shouldPredict" && isAsync) {
            this.problems.push(problemAt("PTS0004", node.name, `A @shouldPredict method can't be async: it's asked at once. Remove async from ${name}.`));
            return;
        }
        if (kind === "viewCall" && isAsync) {
            this.problems.push(problemAt("PTS0004", node.name, `A @viewCall method can't be async: nothing waits for ${name}. Start the async work inside it, like void this.fade().`));
            return;
        }
        if (orders.length && kind !== "simulate" && kind !== "on") {
            this.problems.push(problemAt("PTS0004", orders[0]!.node, `@${orders[0]!.name} only works on @simulate methods and @on(...) methods that run in the match`));
            return;
        }
        if (kind === "worker" && (!isStatic || !isAsync)) {
            // The page awaits it, and it has no entity: only what it is passed
            this.problems.push(problemAt("PTS0013", node.name, `A @worker is a static async method, which the page awaits: ` +
                `@worker static async ${name}(...): Promise<f32[]>`));
            return;
        }
        if (kind === "view" && !isStatic) {
            // A view is the page's code: what it's given is the binding's (a model), never lowered
            const part = node.parameters.find(p => p.type && ts.isTypeReferenceNode(p.type)
                && physicsComponentFromOwn(ownName(this.checker, this.checker.getSymbolAtLocation(p.type.typeName))));
            if (part) {
                this.problems.push(problemAt("PTS0004", part, `${name} is handed the object's model, not a part of its entity. Make it static to ask for one: ` +
                    `@view static ${name}(${cls.name[0]!.toLowerCase()}${cls.name.slice(1)}: ${cls.name}, ${part.getText()})`));
                return;
            }
            cls.methods.push({ name, node, owner: cls, kind, isStatic, event, eventOf, verified, withOwnership: false, isAsync,
                               params: [], sender: null,
                               returns: VOID, doc: docOf(node), purr: this.functions.method(cls, name, isStatic), after: [], before: [],
                               isAbstract: false });
            return;
        }
        if (kind === "local" && !isStatic) {
            if (changedField) {
                if (node.parameters.length > 2) {
                    this.problems.push(problemAt("PTS0004", node.parameters[2]!,
                        `@onChanged("${changedField.field.name}") takes (), (newValue), or (oldValue, newValue)`));
                    return;
                }
                for (const p of node.parameters) {
                    if (p.type) {
                        const given = this.typeOfNode(p.type, p.name);
                        if (!given || !sameType(given, changedField.field.type)) {
                            this.problems.push(problemAt("PTS0004", p,
                                `${p.name.getText()} must have the same type as ${changedField.field.name}: ${spoken(changedField.field.type)}`));
                            return;
                        }
                    }
                }
                const paramCount = node.parameters.length as 0 | 1 | 2;
                changedField = { ...changedField, paramCount };
                cls.methods.push({
                    name, node, owner: cls, kind, isStatic, event, eventOf, changedField, verified, withOwnership: false, isAsync,
                    params: [], sender: null,
                    returns: VOID, doc: docOf(node), purr: this.functions.method(cls, name, isStatic), after: [], before: [],
                    isAbstract: false,
                });
                return;
            }
            // The page's code too, handed the event it hears
            const [first, ...rest] = node.parameters;
            const given = first?.type ? this.typeOfNode(first.type, first.name) : null;
            if (first && (!given || given.k !== "event" || given.name !== event)) {
                this.problems.push(problemAt("PTS0004", first, `An @on(${eventOf ? event : `Events.${event}`}) @local method can only take its event: ` +
                    `e: ${eventOf ? event : `Events.${event}`}`));
                return;
            }
            if (rest.length) {
                this.problems.push(problemAt("PTS0004", rest[0]!, "An @on(...) @local method can only take its event. Remove the other parameters."));
                return;
            }
            cls.methods.push({ name, node, owner: cls, kind, isStatic, event, eventOf, verified, withOwnership: false, isAsync,
                               params: [], sender: null,
                               returns: VOID, doc: docOf(node), purr: this.functions.method(cls, name, isStatic), after: [], before: [],
                               isAbstract: false });
            return;
        }
        const page = kind === "view" || kind === "local";
        const beforeParams = this.problems.length;
        if (kind === "helper") this.signatureFrom = beforeParams;
        const params: SimParam[] = [], refused: ts.ParameterDeclaration[] = [];
        let sender: SimParam | null = null;
        const seenComps = new Set<string>();
        const loosens = ["helper", "command", "worker", "viewCall"].includes(kind);
        const take = (p: ts.ParameterDeclaration, i: number): void => {
            if (!ts.isIdentifier(p.name)) {
                this.problems.push(problemAt("PTS0002", p.name, "Destructured parameters aren't supported. Use a plain name."));
                return;
            }
            if (!page && RESERVED.test(p.name.text)) {
                this.problems.push(problemAt("PTS0006", p.name, `Rename ${p.name.text}. Names that start with purr and a capital letter are reserved.`));
                return;
            }
            if (p.dotDotDotToken) {
                this.problems.push(problemAt("PTS0002", p, `${name} can't take ...${p.name.text}. Give it a list.`));
                return;
            }
            if (!p.type && !(p.initializer && loosens)) {
                this.problems.push(problemAt("PTS0001", p.name, `${p.name.text} needs a type`));
                return;
            }
            const isSender = !!p.type && ts.isTypeReferenceNode(p.type)
                && ownName(this.checker, this.checker.getSymbolAtLocation(p.type.typeName)) === "Sender";
            const array = kind === "native" ? p.type!.getText() : "";
            const type: PType | null = array === "Float32Array" ? { k: "list", of: FLOAT }
                : array === "Int32Array" ? { k: "list", of: INT } : this.typeOfParam(p, p.name);
            if (!type) return;
            if (page && changedField && params.some(x => x.component) && sameType(type, changedField.field.type)) {
                this.problems.push(problemAt("PTS0004", p, "Put the changed values before the component parameters."));
                return;
            }
            if (isSender) {
                if (kind === "shouldPredict") {
                    this.problems.push(problemAt("PTS0004", p, `Only a @command has a Sender. Use PlayerID for ${p.name.text}: the player whose machine asks.`));
                    return;
                }
                if (kind !== "command") {
                    this.problems.push(problemAt("PTS0004", p, `Only a @command can take a Sender. Add @command to ${name}, or use PlayerID for ${p.name.text}.`));
                    return;
                }
                if (i !== node.parameters.length - 1) {
                    this.problems.push(problemAt("PTS0004", p, `Move ${p.name.text} to the end. A command's sender is its last parameter.`));
                    return;
                }
                sender = { name: p.name.text, node: p, type };
                return;
            }
            if (kind === "native") {
                if (p.questionToken || p.initializer || !["float", "int", "bool"].includes(type.k)
                    && array !== "Float32Array" && array !== "Int32Array") {
                    this.problems.push(problemAt("PTS0004", p, "Pass a required number, i32, boolean, Float32Array or Int32Array to @native."));
                    return;
                }
                params.push({ name: p.name.text, node: p, type });
                return;
            }
            if (kind === "worker") {
                const why = notWorkerValue(type, this.shared);
                if (why) {
                    this.problems.push(problemAt("PTS0013", p, `A @worker can't take ${p.name.text}: it is ${why}`));
                    return;
                }
                if (p.name.text === "priority") {
                    // Purr's own word at a worker's call (priority:), which purrc refuses as a parameter's name
                    this.problems.push(problemAt("PTS0013", p.name, "Rename priority: the game keeps that word for a worker's priority. Use a name like order."));
                    return;
                }
                const worked = this.mayLeaveOut(p, p.name, type);
                if (worked) params.push(worked);
                return;
            }
            if (kind === "viewCall") {
                // What its event carries, as a View's: the call's values, a default where the call leaves one out
                const own = p.initializer && ownIn(this.checker, p.initializer, node);
                if (own) {
                    this.problems.push(problemAt("PTS0002", own, `This default can't use ${own.getText()}. Pass ${p.name.text} in the call.`));
                    return;
                }
                if (!CARRIED.includes(valueOf(type).k) || holdsPart(type)) {
                    this.problems.push(problemAt("PTS0001", p.name, `A @viewCall can't take ${p.name.text}: ${spoken(type)}. It takes numbers, booleans, strings, vectors, enums, ` +
                        `entities, players, structs and lists of them. Pass those, and read the rest inside ${name}.`));
                    return;
                }
                // (Its default is worked out by the line that calls it, and sent as any value)
                const sent = p.initializer ? { name: p.name.text, node: p, type, loose: true as const } : this.mayLeaveOut(p, p.name, type);
                if (sent) params.push(sent);
                return;
            }
            if (kind === "shouldPredict" && type.k === "player" && !p.questionToken && !p.initializer) {
                if (sender) this.problems.push(problemAt("PTS0004", p, `${name} takes two players. Keep one: the player whose machine asks.`));
                else sender = { name: p.name.text, node: p, type };
                return;
            }
            const takesComponents = page || kind === "simulate" || kind === "shouldPredict" || kind === "on" || kind === "command";
            if (!loosens && (p.questionToken || p.initializer)) {
                this.problems.push(problemAt("PTS0002", p, `Remove the ${p.initializer ? "default" : "?"} from ${p.name.text}. ${name} requires this parameter.`));
                return;
            }
            if (type.k === "wheel" && takesComponents) {
                params.push({ name: p.name.text, node: p, type, component: "physics", part: `PurrWheel_${p.name.text}` });
                return;
            }
            if (isNav(type) && takesComponents) {
                const nav = NAV_PARTS[type.k];
                if (seenComps.has(nav.component)) {
                    this.problems.push(problemAt("PTS0008", p, `${name} takes ${nav.name} twice. Remove one.`));
                    return;
                }
                seenComps.add(nav.component);
                params.push({ name: p.name.text, node: p, type, component: type.k });
                return;
            }
            if (type.k === "animator" && takesComponents) {
                if (seenComps.has("Animator.Animated")) {
                    this.problems.push(problemAt("PTS0008", p, `${name} takes PurrAnimator twice. Remove one.`));
                    return;
                }
                seenComps.add("Animator.Animated");
                this.usesAnimator = true;
                params.push({ name: p.name.text, node: p, type, component: "animator" });
                return;
            }
            if (type.k === "physicsComp" && takesComponents) {
                const part = this.extraPart(p, type.name);
                if (part === null) return;
                if (!part && type.name === "TilemapCollider") {
                    const keys = [...new Set(this.entities.flatMap(e => e.slots.filter(s => s.kind === "physics" && s.tsName === "TilemapCollider").map(s => s.key)))];
                    this.problems.push(problemAt("PTS0004", p, `No entity has a TilemapCollider called ${p.name.text}. A method asks for one by the name ` +
                        `defineEntity gives it: ${keys.length ? keys.join(", ") : "tiles: new Physics2D.TilemapCollider({ ... })"}.`));
                    return;
                }
                if (seenComps.has(part ?? type.purr)) {
                    this.problems.push(problemAt("PTS0008", p, `${name} takes ${spoken(type)} twice`));
                    return;
                }
                seenComps.add(part ?? type.purr);
                params.push({ name: p.name.text, node: p, type, component: "physics", ...(part ? { part } : {}) });
                return;
            }
            if (kind === "command" && p.questionToken && type.k === "entity" && type.of && this.besideOn(cls, type.of)) {
                this.problems.push(problemAt("PTS0002", p,
                    `The caller supplies ${p.name.text}. Write ${p.name.text}: ${type.of.name} and pass it to ${name}. For a part of this entity, put ${name} on ${type.of.name} and use this. ` +
                    `Only physics components, PurrAnimator, ${Object.values(NAV_PARTS).map(part => part.name).join(", ")} and a final sender?: Sender are injected into a @command.`));
                return;
            }
            if (type.k === "chunk" && kind === "on" && eventChunk && i === 0) {
                params.push({ name: p.name.text, node: p, type });
                return;
            }
            if (type.k === "event") {
                if ((kind !== "on" && kind !== "local") || i !== 0 || type.name !== event || type.physics !== eventPhysics) {
                    const written = type.of ? type.name : type.physics ? `Physics${type.physics}D.${type.name}` : `Events.${type.name}`;
                    this.problems.push(problemAt("PTS0004", p, `Use ${written} as the first parameter of @on(${written}).`));
                    return;
                }
                params.push({ name: p.name.text, node: p, type });
                return;
            }
            if (type.k === "input") {
                if (kind !== "simulate" && (kind !== "helper" || isAsync)) {
                    this.problems.push(problemAt("PTS0004", p, kind === "helper" ? `${name} can't take ${spoken(type)}. Pass the values it needs.`
                        : `Only @simulate can read owner input (${spoken(type)}).`));
                    return;
                }
                params.push({ name: p.name.text, node: p, type });
                return;
            }
            if (type.k === "devices") {
                if (kind !== "sample") {
                    this.problems.push(problemAt("PTS0004", p, "Only an input's sample(devices: Devices) can read devices"));
                    return;
                }
                params.push({ name: p.name.text, node: p, type });
                return;
            }
            if (type.k === "entity" && type.of && (page || kind === "simulate" || kind === "shouldPredict" || kind === "on")) {
                if (!isStatic && type.of === cls) {
                    this.problems.push(problemAt("PTS0004", p,
                        `Remove ${p.name.text}. ${name} is already a method of ${cls.name}, so use \`this\`.`));
                    return;
                }
                if (seenComps.has(type.of.name)) {
                    this.problems.push(problemAt("PTS0008", p, `${name} takes ${type.of.name} twice`));
                    return;
                }
                seenComps.add(type.of.name);
                params.push({ name: p.name.text, node: p, type, component: "simulated" });
                return;
            }
            if ((kind === "on" || kind === "local") && changedField) {
                const valueParamsCount = params.filter(x => !x.component).length;
                if (valueParamsCount >= 2) {
                    this.problems.push(problemAt("PTS0004", p,
                        `@onChanged("${changedField.field.name}") takes (), (newValue) or (oldValue, newValue), then optional components`));
                    return;
                }
                if (!sameType(type, changedField.field.type)) {
                    this.problems.push(problemAt("PTS0004", p,
                        `${p.name.text} must have the same type as ${changedField.field.name}: ${spoken(changedField.field.type)}`));
                    return;
                }
                params.push({ name: p.name.text, node: p, type });
                return;
            }
            if (type.k === "shared" && this.shared.components.has(type.name) && (page || kind === "simulate" || kind === "shouldPredict" || kind === "on")) {
                const system = name[0]!.toUpperCase() + name.slice(1), taken = `mut ${type.name} ${p.name.text}`;
                if (kind === "shouldPredict") {
                    this.problems.push(problemAt("PTS0004", p, `${name} can't take ${p.name.text}: ${type.name} is a component of a .purr file. ` +
                        `Write this one there: predict ${system}(${type.name} ${p.name.text}, PlayerID player) { ... }`));
                    return;
                }
                this.problems.push(problemAt("PTS0004", p, `${name} can't take ${p.name.text}: ${type.name} is a component of a .purr file, ` + (page
                    ? `which the page reads with sim.entities(${type.name}).`
                    : "which simulated TypeScript can't change. Write this in the .purr file: " +
                        `${kind === "on" ? `event(${eventOf ? `${event} e` : event}) ${system}` : `system ${system}`}(${taken}) { ... }`)));
                return;
            }
            if (page) {
                this.problems.push(problemAt("PTS0004", p,
                    `Use a simulated component for ${p.name.text} in static ${name}.`));
                return;
            }
            if (kind === "shouldPredict") {
                this.problems.push(problemAt("PTS0004", p, `@shouldPredict can't take ${p.name.text}: ${spoken(type)}. ` + (type.k === "maybe" && type.of.k === "player"
                    ? `Write ${p.name.text}: PlayerID, as there is always a player who asks.` : "Take the player, player: PlayerID, and read the rest from the match.")));
                params.push({ name: p.name.text, node: p, type }); // (What the method does with it can be said all the same)
                return;
            }
            if (kind === "simulate" || kind === "on" || kind === "sample") {
                const evtLabel = eventOf ? event : eventPhysics ? `Physics${eventPhysics}D.${event}` : `Events.${event}`;
                this.problems.push(problemAt("PTS0004", p, kind === "simulate"
                    ? `@simulate can't take ${p.name.text}: ${spoken(type)}. ` + (type.k === "list" && type.of.k === "entity" && type.of.of ? `Loop over ${type.of.of.name}.findAll() instead.` : "Use a component or player input, or remove the parameter.")
                    : kind === "on" ? `@on can't take ${p.name.text}: ${spoken(type)}. Use e: ${evtLabel} first or pass a component.`
                    : "sample can only take devices: Devices"));
                params.push({ name: p.name.text, node: p, type }); // (What the method does with it can be said all the same)
                return;
            }
            if (kind === "command") {
                const value = valueOf(type), settings = value.k === "list" ? value.of : value;
                if (settings.k === "obstacleSettings" || settings.k === "linkSettings") {
                    this.problems.push(problemAt("PTS0001", p.name, `A command can't take ${spoken(type)}. Pass what differs, like ` +
                        `${settings.k === "linkSettings" ? "to: Vec3, and write the link" : "radius: f32, and write the obstacle"} in ${name}.`));
                    return;
                }
                if (value.k === "map" || value.k === "set") {
                    this.problems.push(problemAt("PTS0001", p.name, `A command can't take ${spoken(type)}. Use values, strings or lists.`));
                    return;
                }
                if (value.k === "list" && value.of.k === "text") {
                    this.problems.push(problemAt("PTS0001", p.name, "A command can't take a list of strings. Pass one string instead."));
                    return;
                }
                const why = notCommandValue(type, false);
                if (why) {
                    this.problems.push(problemAt("PTS0001", p.name, `A command can't take ${p.name.text}: ${why}. A command's structs hold values, strings and ` +
                        "lists of values, and its lists hold values or structs of values."));
                    return;
                }
            }
            const part = kind === "helper" ? null : holdsPart(type);
            if (part) {
                this.problems.push(problemAt("PTS0004", p, part === "wheel"
                    ? `${name} can't take ${spoken(type)}. Ask for each wheel by its name, like frontLeft: Physics3D.WheelCollider.`
                    : `${name} can't take ${spoken(type)}. Ask for this entity's own, like ${part}: ${NAV_PARTS[part].name}.`));
                return;
            }
            const param = loosens ? this.mayLeaveOut(p, p.name, type) : { name: p.name.text, node: p, type };
            if (param) params.push(param);
        };
        node.parameters.forEach((p, i) => {
            const before = this.problems.length;
            take(p, i);
            if (this.problems.length !== before) refused.push(p);
        });
        this.wheelsAsked(cls, isStatic, name, params);
        if (this.problems.length !== beforeParams) {
            // Its body is read all the same: what has to change there too is better said now than after the parameter is right
            if (refused.length && (kind === "simulate" || kind === "shouldPredict" || kind === "on" || kind === "command" || kind === "helper")) {
                const type = node.type && this.typeQuietly(node.type), signature = node.type ? undefined : this.checker.getSignatureFromDeclaration(node);
                const gives = type ?? (!node.type && signature && this.checker.getReturnTypeOfSignature(signature).flags & ts.TypeFlags.Void ? VOID : null);
                if (gives) (kind === "shouldPredict" ? cls.filters! : cls.methods).push({
                    name, node, owner: cls, kind, isStatic, event, eventOf, ...(eventPhysics ? { eventPhysics } : {}), ...(eventChunk ? { eventChunk: true } : {}),
                    ...(changedField ? { changedField } : {}), verified, withOwnership, isAsync, params, refused, sender, returns: gives, doc: docOf(node),
                    purr: this.functionOf(cls, node, name, isStatic), after: [], before: [], isAbstract,
                });
            }
            return;
        }
        const hasCompParams = params.some(p => p.component !== undefined);
        if (kind === "simulate" && isStatic && params.some(p => p.type.k === "input") && !hasCompParams) {
            this.problems.push(problemAt("PTS0004", node.name,
                "Add a component like body: Physics3D.Body to pick the entity whose input to read."));
            return;
        }
        if (isStatic && !hasCompParams && (kind === "view" || kind === "shouldPredict" || changedField?.isStatic === false || eventPhysics !== undefined ||
            ["EarlySpawned", "Spawned", "Destroyed", ...SHOWN].includes(event!))) {
            this.problems.push(problemAt("PTS0004", node.name,
                `Static ${name} needs a component to select entities. Add a parameter like state: ${cls.name}.`));
            return;
        }
        if (kind === "on" && event === "Started" && hasCompParams) {
            this.problems.push(problemAt("PTS0004", node.name, "Started runs before entities exist. Use @on(Events.Spawned) for components."));
            return;
        }
        if (kind === "command" && !sender && !withOwnership) {
            this.problems.push(problemAt("PTS0004", node.name, isStatic
                ? `Add sender: Sender to static @command ${name}, so it knows who sent it`
                : `Add sender?: Sender to ${name} or use @withOwnership for owner-only commands.`));
            return;
        }
        if (kind === "shouldPredict") {
            if (!sender) {
                this.problems.push(problemAt("PTS0004", node.name, `${name} doesn't take the player whose machine asks. Write ${name}(${[...node.parameters.map(p => p.getText()), "player: PlayerID"].join(", ")}).`));
                return;
            }
            const signature = node.type ? undefined : this.checker.getSignatureFromDeclaration(node), type = signature && this.checker.getReturnTypeOfSignature(signature);
            if (node.type ? this.typeQuietly(node.type)?.k !== "bool" : !type || !isAll(type, ts.TypeFlags.BooleanLike)) {
                this.problems.push(problemAt("PTS0004", node.type ?? node.name, `A @shouldPredict method must return a boolean. Give true where the player's machine predicts it: ` +
                    `${name}(${node.parameters.map(p => p.getText()).join(", ")}): boolean`));
                return;
            }
        }
        let returns: PType = VOID;
        const addType = (): void => void this.problems.push(problemAt("PTS0001", node.name, `Add a return type: ${isAsync ? `async ${name}(...): Promise<f32>` : isGetter(node) ? `get ${name}(): f32` : `${name}(...): f32`}`));
        if (kind === "worker") {
            // What it made is what its Promise gives: a worker with nothing to give has no reason to be awaited
            const made = node.type && ts.isTypeReferenceNode(node.type) && ts.isIdentifier(node.type.typeName)
                && node.type.typeName.text === "Promise" && node.type.typeArguments?.length === 1 ? node.type.typeArguments[0]! : undefined;
            if (!made || made.kind === ts.SyntaxKind.VoidKeyword) {
                this.problems.push(problemAt("PTS0013", node.type ?? node.name, `A @worker returns what it made. Say its type: ` +
                    `static async ${name}(...): Promise<f32[]>`));
                return;
            }
            const type = this.typeOfNode(made, made);
            if (!type) return;
            const why = notWorkerValue(type, this.shared);
            if (why) {
                this.problems.push(problemAt("PTS0013", made, `A @worker can't return ${why}`));
                return;
            }
            returns = type;
        } else if (node.type) {
            // (One that only TypeScript has said is quiet where the match has none such)
            const typeOf = (type: ts.TypeNode): PType | null => {
                const got = isGiven(node.type!) ? this.typeQuietly(type) : this.typeOfNode(type, node.type!);
                if (!got && isGiven(node.type!)) addType();
                return got;
            };
            if (isAsync) {
                if (ts.isTypeReferenceNode(node.type) && ts.isIdentifier(node.type.typeName)
                    && node.type.typeName.text === "Promise" && node.type.typeArguments?.length === 1) {
                    returns = typeOf(node.type.typeArguments[0]!) ?? VOID;
                } else {
                    this.problems.push(problemAt("PTS0001", node.type, "An async method must return Promise<T>. Leave the type out to return nothing."));
                }
            } else {
                returns = typeOf(node.type) ?? VOID;
            }
        } else if (unmarked) {
            returns = BOOL; // (A @shouldPredict method's: another is refused there)
        } else if (kind === "helper" || kind === "native") {
            const signature = this.checker.getSignatureFromDeclaration(node);
            const type = signature && this.checker.getReturnTypeOfSignature(signature);
            const awaited = isAsync && type ? this.checker.getAwaitedType(type) : type;
            if (awaited && !(awaited.flags & ts.TypeFlags.Void)) {
                addType();
            }
        }
        if (kind === "viewCall" && !node.type) {
            const signature = this.checker.getSignatureFromDeclaration(node);
            const type = signature && this.checker.getReturnTypeOfSignature(signature);
            if (type && !(type.flags & ts.TypeFlags.Void)) {
                this.problems.push(problemAt("PTS0004", node.name, `A @viewCall method can't return a value: it runs after the tick. Remove the return value from ${name}.`));
            }
        }
        if (kind === "native" && !["float", "int", "bool", "void"].includes(returns.k)) {
            this.problems.push(problemAt("PTS0004", node.name, "Return a number, i32, boolean or void from @native."));
        }
        if (kind === "shouldPredict") returns = BOOL;
        else if (kind !== "helper" && kind !== "native" && kind !== "worker" && returns.k !== "void") {
            this.problems.push(problemAt("PTS0004", node.type ?? node.name, `A ${kind === "sample" ? "sample" : "@" + kind} method can't return a value`));
        }
        if (changedField) {
            const valueCount = params.filter(p => !p.component).length as 0 | 1 | 2;
            changedField = { ...changedField, paramCount: valueCount };
        }
        const method: SimMethod = {
            name, node, owner: cls, kind, isStatic, event, eventOf, ...(eventPhysics ? { eventPhysics } : {}),
            ...(eventChunk ? { eventChunk: true } : {}),
            ...(changedField ? { changedField } : {}),
            verified, withOwnership, dev: !!dev, secret: !!secret, isAsync, params, sender, returns, doc: docOf(node),
            purr: this.functionOf(cls, node, name, isStatic), after: [], before: [], isAbstract,
            ...(priority !== "normal" ? { priority } : {}),
        };
        (kind === "shouldPredict" ? cls.filters! : cls.methods).push(method);
        if (orders.length) this.orders.push({ method, marks: orders });
        if (replaced && (kind === "simulate" || kind === "on")) this.replaces.set(method, replaced);
    }

    private parseBehaviorTrees(): void {
        for (const item of this.pendingBehaviorTrees) {
            const { cls, node, name } = item;
            if (!node.initializer) {
                this.problems.push(problemAt("PTS0004", node.name, `${name} needs a BehaviorTree value, like BehaviorTree.selector(...)`));
                continue;
            }
            const leaves: SimMethod[] = [];
            const root = this.treeNode(node.initializer, cls, leaves);
            if (!root) continue;
            cls.behaviorTrees.push({ owner: cls, name, node, place: `purrTree_${name}`, run: this.functions.of(`${cls.name}_${name}_Run`, `${cls.name}.${name}.run`), root, leaves, runs: new Map() });
            this.formName(cls, name);
        }
    }

    /**
     * A tree's node and those under it; null after saying what's wrong. What's wrong with the tree's shape (a composite
     * with no child) is purrc's to say.
     */
    private treeNode(expr: ts.Expression, agent: SimClass, leaves: SimMethod[]): SimTreeNode | null {
        const no = (at: ts.Node, message: string) => {
            this.problems.push(problemAt("PTS0004", at, message));
            return null;
        };
        while (ts.isParenthesizedExpression(expr)) expr = expr.expression;
        if (ts.isArrowFunction(expr)) {
            if (expr.parameters.length !== 1 || !ts.isIdentifier(expr.parameters[0]!.name)) {
                return no(expr, "A BehaviorTree leaf takes one parameter: g => g.attack()");
            }
            const pname = expr.parameters[0]!.name.text;
            let body: ts.Expression | null = null;
            if (!ts.isBlock(expr.body)) {
                body = expr.body;
            } else if (expr.body.statements.length === 1 && ts.isReturnStatement(expr.body.statements[0]!) && expr.body.statements[0]!.expression) {
                body = expr.body.statements[0]!.expression;
            }
            if (body && ts.isCallExpression(body) && body.arguments.length === 0
                && ts.isPropertyAccessExpression(body.expression) && ts.isIdentifier(body.expression.expression)
                && body.expression.expression.text === pname) {
                const mname = body.expression.name.text;
                let method: SimMethod | undefined;
                for (let c: SimClass | null = agent; c && !method; c = c.base) method = c.methods.find(m => m.name === mname && !m.isStatic);
                if (method?.kind === "helper" && method.params.length === 0 && method.returns.k === "behaviorStatus") {
                    if (!leaves.includes(method)) leaves.push(method);
                    return { head: "", leaf: method, children: [], node: expr };
                }
            }
            return no(expr, `A BehaviorTree<${agent.name}> leaf must call a ${agent.name} method with no parameters that returns BehaviorStatus, like g => g.attack()`);
        }
        if (ts.isCallExpression(expr) && ts.isPropertyAccessExpression(expr.expression) && ts.isIdentifier(expr.expression.expression)
            && ownName(this.checker, this.checker.getSymbolAtLocation(expr.expression.expression)) === "BehaviorTree") {
            const op = expr.expression.name.text;
            if (op === "leaf" && expr.arguments.length === 1) return this.treeNode(expr.arguments[0]!, agent, leaves);
            const counts = op === "repeat" || op === "cooldown" || op === "wait";
            if (counts || op === "selector" || op === "sequence" || op === "inverter" || op === "succeeder") {
                let head = op[0]!.toUpperCase() + op.slice(1);
                let under: readonly ts.Expression[] = expr.arguments;
                if (counts) {
                    // A literal, or a const that is one: its type is the number
                    const count = under[0] && this.checker.getTypeAtLocation(under[0]);
                    if (!count?.isNumberLiteral() || !Number.isInteger(count.value)) {
                        return no(expr, `BehaviorTree.${op} takes a constant number of ${op === "repeat" ? "times" : "ticks"} first: a whole number, or a const that is one`);
                    }
                    head += ` (${count.value})`;
                    under = under.slice(1);
                }
                const children: SimTreeNode[] = [];
                for (const child of under) {
                    const made = this.treeNode(child, agent, leaves);
                    if (!made) return null;
                    children.push(made);
                }
                return { head, leaf: null, children, node: expr };
            }
        }
        return no(expr, "Expected a BehaviorTree node: selector, sequence, inverter, succeeder, repeat, cooldown, wait or g => g.method()");
    }

    /** A method with the name of a tree's Run, which is the class's in the match and would be written twice. */
    private formName(cls: SimClass, name: string): void {
        const clash = cls.methods.find(m => m.name === `${name}_Run`);
        if (clash) {
            this.problems.push(problemAt("PTS0004", clash.node.name, `${cls.name}.${clash.name} has the name of ${name}'s own function in the match. Rename one of them.`));
        }
    }

    /** A field of @purrnet/cheetah's `own` type, by its type or its value's. */
    private isOwnTyped(node: ts.PropertyDeclaration, own: string): boolean {
        if (node.type && ts.isTypeReferenceNode(node.type)
            && ownName(this.checker, this.checker.getSymbolAtLocation(node.type.typeName)) === own) return true;
        if (node.initializer) {
            const t = this.checker.getTypeAtLocation(node.initializer);
            if (ownName(this.checker, t.getSymbol() ?? t.aliasSymbol) === own) return true;
        }
        return false;
    }

}

/** What changes a list, a Map, a Set, a mesh or an audience in place, by the methods' names. */
export const CONTAINER_CHANGES = new Set(["push", "pop", "shift", "unshift", "splice", "sort", "reverse", "fill", "set", "add", "delete", "clear", "remove", "build",
    "addBox", "addGrid", "addSphere", "addCylinder", "append", "weld", "recalculateNormals", "recalculateTangents", "transform", "flipWinding"]);

/** What `[...this.bag]` or `this.bag.slice()` copies. */
export function copyOf(e: ts.Expression): ts.Expression | null {
    while (ts.isParenthesizedExpression(e) || ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) e = e.expression;
    const [first, more] = ts.isArrayLiteralExpression(e) ? e.elements : [];
    if (first) return !more && ts.isSpreadElement(first) ? first.expression : null;
    return ts.isCallExpression(e) && !e.arguments.length && ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "slice" ? e.expression.expression : null;
}

/** What to say where two classes of one object say other types of its field `name`. */
function twoTypes(name: string, here: PType, there: PType, owner: string): string {
    return `${name} is ${spoken(here)} here and ${spoken(there)} in ${owner}. Use one type.`;
}

/** The page has a struct as an object, which has these two names itself. */
function keptByJavaScript(name: string, field: string): string {
    return `Rename ${name}.${field}: a JavaScript object keeps the name ${field}. Use another, like ${field === "constructor" ? "maker" : "proto"}.`;
}

/** Why a list or a Map can't have places with no value in them, and what to write instead. */
function noneInside(what: string, type: PType & { k: "maybe" }): string {
    const said = spoken(type.of).replace(/^an? /, ""), of = said === "number" || said === "f32" ? "f32" : said;
    return `${what} can't hold ${type.none === "undefined" ? "undefined" : "null"}. Use a type with an optional field: type Slot = { value?: ${of} }.`;
}

/** What a reference to a game's class is: an entity of a simulated class, an input, an event. */
function typeOfClass(cls: SimClass): PType {
    return cls.kind === "input" ? { k: "input", of: cls }
        : cls.kind === "event" ? { k: "event", name: cls.name, of: cls }
        : { k: "entity", of: cls };
}

/**
 * Why a worker can't take or return a value of `type`, as the end of a sentence; null where it can. A worker has
 * copies of what it is passed and nothing of the match, and the page reads what it returns: plain values cross.
 */
function notWorkerValue(type: PType, shared: Shared, asked = new Set<SimStruct>()): string | null {
    switch (type.k) {
    case "float": case "int": case "bool": case "vec2": case "vec3": case "int3": case "quat": case "player": case "enum":
    case "text": case "navPathStatus": case "navAvoidance": case "navObstacleShape": case "behaviorStatus":
        return null;
    case "shared":
        return shared.components.has(type.name)
            ? `the component ${type.name}, which is the match's, and a worker has nothing of the match. Pass the values it needs of it.`
            : null;
    case "list": case "set": case "maybe": return notWorkerValue(type.of, shared, asked);
    case "map": return notWorkerValue(type.key, shared, asked) ?? notWorkerValue(type.value, shared, asked);
    case "struct": {
        if (asked.has(type.of)) return null; // A struct of itself (through a list) is asked once
        asked.add(type.of);
        for (const field of type.of.fields) {
            const why = notWorkerValue(field.type, shared, asked);
            if (why) return `${spoken(type)}, whose ${field.name} is ${why}`;
        }
        return null;
    }
    case "entity": case "defined":
        return `${spoken(type)}, which is the match's, and a worker has nothing of the match. Pass the values it needs of it.`;
    default:
        return `${spoken(type)}. A worker takes and returns numbers, booleans, strings, Vec2, Vec3, Int3, Quat, PlayerID, enums, ` +
            "structs, and lists, Maps and Sets of them.";
    }
}

/**
 * Why a command can't be sent `type`, as purr holds a command's values: no Map or Set anywhere in it, and nothing in
 * a list but values and structs of values. null for what it takes.
 */
function notCommandValue(type: PType, inList: boolean, asked = new Set<SimStruct>()): string | null {
    switch (type.k) {
    case "map": case "set": return `it has ${spoken(type)}`;
    case "text": return inList ? "it has a string in a list" : null;
    case "list": return inList ? "it has a list in a list" : notCommandValue(type.of, true, asked);
    case "maybe": return notCommandValue(type.of, inList, asked);
    case "struct": {
        if (asked.has(type.of)) return null;
        asked.add(type.of);
        for (const field of type.of.fields) {
            const why = notCommandValue(field.type, inList, asked);
            if (why) return `${why} (${type.of.said}.${field.name})`;
        }
        asked.delete(type.of);
        return null;
    }
    default: return null;
    }
}

/** What a method is, as its marks say it. */
function spokenKind(m: SimMethod): string {
    const on = m.eventOf ? m.event : `Events.${m.event}`;
    switch (m.kind) {
    case "worker": return "a @worker method";
    case "simulate": return "a @simulate method";
    case "shouldPredict": return "a @shouldPredict method";
    case "on": return `an @on(${on}) method`;
    case "local": return `an @on(${on}) @local${m.verified ? " @verified" : ""} method`;
    case "view": return "a @view method";
    case "viewCall": return `a @viewCall${m.verified ? "({ verified: true })" : ""} method`;
    case "command": return "a @command method";
    default: return "an undecorated method";
    }
}

/** What `node`, a default of `method`'s, uses that only the method has: `this`, or another parameter. */
function ownIn(checker: ts.TypeChecker, node: ts.Node, method: ts.SignatureDeclaration): ts.Node | undefined {
    if (node.kind === ts.SyntaxKind.ThisKeyword || node.kind === ts.SyntaxKind.SuperKeyword) return node;
    if (ts.isIdentifier(node) && checker.getSymbolAtLocation(node)?.valueDeclaration?.parent === method) return node;
    return ts.forEachChild(node, child => ownIn(checker, child, method));
}
