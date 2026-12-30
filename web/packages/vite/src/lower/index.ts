// The TypeScript front end: a project's simulated classes, read through TypeScript's own
// checker, lowered to one Purr file that purr builds. Each Purr line knows the TypeScript it came from, and what the
// lowering refuses is said at its TypeScript place. Also what the page's bundle keeps of each class (Binding).

import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import ts from "@typescript/typescript6";
import { NAV_PARTS, navNamed } from "./agents.js";
import { animatorAssets } from "./animator.js";
import { Shared, editorShared } from "../shared.js";
import { Classes, holdsSimulated, ownName } from "./classes.js";
import {
    Code, floatText, intText, madeOf, maker, purrText, SUPPORT, textOf, zeroOf, type Compile, type Context,
} from "./code.js";
import { LINK_PART, linkInfo } from "./links.js";
import {
    heardByEach, isNavKind, isNavSlot, navSlot, OWN_ENUMS, ownEnumNames, problemAt, purrLocal, purrType, purrTypeName, purrWord, sameType, schemaName, viewCallEvent, viewCallRoot,
    type NavKind, type Problem, type PType, type Shown, type SimClass, type SimEntity, type SimField, type SimMethod, type SimParam,
    type SimPlain, type SimStruct, type SimTreeNode,
} from "./model.js";
import { CARVING_OPTIONS } from "./obstacles.js";
import { loadsOf, opensRooms, type Load } from "./loads.js";
import { markPhysics, PACKAGE, TILE_OUTLINES, TILES } from "./physics.js";
import { Out, type Origin } from "./out.js";
import { packetsOf, type PacketBinding } from "./packets.js";
import { Tree, type Dispatch, type Picked, type Region, type Variant } from "./tree.js";
import { Helpers, MATCH_CLOCKS } from "./helpers.js";
import { Sharing } from "./sharing.js";
import { isWheel, WHEEL_CHANGES, WHEEL_COMPONENT } from "./wheels.js";

// These Match getters throw as soon as the page reads them, even without a call.
/**
 * The camera the page draws with, on this machine: the page writes it every frame (`@purrnet/cheetah`'s
 * Simulation.frame, its type found by this name) and an input's Sample that reads `devices.camera` or
 * `devices.screen` takes it. Local: never sent, rolled back or hashed; what Sample works out with it is the input.
 */
const PAGE_CAMERA = [
    "/// The camera the page draws with: clip space to the world by columns, where it is, the way it looks, the screen's size",
    "local singleton PurrPageCamera",
    "{",
    "    float4 toWorld0;",
    "    float4 toWorld1;",
    "    float4 toWorld2;",
    "    float4 toWorld3;",
    "    float3 position;",
    "    float3 forward;",
    "    float2 screen;",
    "}",
];

export { originAt, type Origin } from "./out.js";
export type { Problem } from "./model.js";
export { holdsSimulated, SIMULATED_TEXT } from "./classes.js";
export { bindPacket, holdsPacket, packagedPackets, PACKET_TEXT, type PacketBinding, type PacketShape } from "./packets.js";

/** The game's settings (Purr's `settings`): the title always, the rest where the project says them. */
export interface Settings {
    readonly title: string;
    /** Ticks a second (60 when left out). */
    readonly tickRate?: number;
    /** Players a match takes (16 when left out). */
    readonly maxPlayers?: number;
    /** Seconds a silent player stays in the match (5 when left out). */
    readonly timeout?: number;
    /** How players join a Consensus match under way ("checked" when left out). */
    readonly lateJoiners?: "checked" | "always-checked" | "never-checked";
    /** With "checked", the seconds that may take (20 when left out). */
    readonly lateJoinLimit?: number;
    /** Lag-compensation collider history window in seconds (`0` disables history). */
    readonly maxRewind?: number;
    /** How clients keep up ("rollback" when left out). */
    readonly prediction?: "rollback" | "delay" | "owned";
    /** How far from their player's entities clients predict, in world units (everything when left out). */
    readonly predictionRange?: number;
    /** Whether players hear each other's inputs before their ticks (true when left out). */
    readonly earlyInputs?: boolean;
    /** Hand the match over to another peer when the host leaves. */
    readonly hostMigration?: boolean;
    /** Whether an entity's owner is given to its children too (true when left out). */
    readonly propagateOwnership?: boolean;
}

/** A component a method of the page's asks for: its name, or for a collider that is a part of the entity the one that keeps it too. */
export type Asked = string | { readonly part: string; readonly of: string };

/** What the page's bundle keeps of a simulated class or defined entity, and what it's bound to in the game's module. */
export interface Binding {
    readonly name: string;
    /** `plain`: a class of the page's too, whose objects the match keeps (Machine): what the page reads of one has its methods. `packet`: one the page sends others' pages. */
    readonly kind: "simulated" | "input" | "event" | "entity" | "console" | "plain" | "packet";
    readonly locals?: { start: number; end: number; body: number; name: string; isStatic: boolean;
        args: { name: string; type: string; values?: Record<string, number | string> }[] }[];
    /** Where the class or entity declaration ends in its file: the binding's call goes after the file. */
    readonly end: number;
    /** The parts of the file the bundle leaves out (the match's fields, simulated methods, the marks), as spaces. */
    readonly blank: readonly { readonly start: number; readonly end: number }[];
    /** Each field of the match's, TypeScript's name to Purr's (a Purr keyword gets a _), and so on below. */
    readonly fields: Readonly<Record<string, string>>;
    readonly staticFields: Readonly<Record<string, string>>;
    readonly commands: readonly { readonly dev?: boolean; readonly name: string; readonly purr: string; readonly values: Readonly<Record<string, string>> }[];
    readonly views: readonly string[];
    /** `waits`: an `async` one, not called again for an entity while its last call there waits. */
    readonly staticViews: readonly { readonly method: string; readonly components: readonly Asked[]; readonly waits?: true }[];
    /** Its own `@view async` methods: each isn't called again for an object while its last call there waits. */
    readonly waits: readonly string[];
    /** Synchronous entry points. A plain class keeps all of its other members on the page. */
    readonly natives?: readonly { method: string; name: string; args: string[]; result: string }[];
    readonly nativeOnly?: boolean;
    /**
     * Its `@worker`s: the static method, the worker's name in the game, its values, TypeScript's name to Purr's, in
     * order, and the priority `@worker({ priority })` gives its calls where that isn't normal.
     */
    readonly workers: readonly { readonly method: string; readonly worker: string; readonly values: Readonly<Record<string, string>>;
                                 readonly priority?: "urgent" | "background" }[];
    /** Its `@on(...) @local` / `@onChanged(...) @local` methods: the event's name in Purr, the method's, whether it's static, and @verified. */
    readonly heard: readonly { readonly event: string; readonly method: string; readonly isStatic: boolean;
                               readonly components?: readonly Asked[]; readonly eventParam?: boolean; readonly verified: boolean; readonly changedParams?: 0 | 1 | 2 }[];
    /** Its `View(() => ...)`s: each the simulated method it's written in, its lambda, and what the lambda reads. */
    readonly shown: readonly {
        readonly event: string;
        readonly method: string;
        readonly isStatic: boolean;
        readonly verified: boolean;
        /** The simulated method's place, and the lambda's in it. */
        readonly in: { readonly start: number; readonly end: number };
        readonly arrow: { readonly start: number; readonly end: number };
        readonly reads: readonly { readonly start: number; readonly end: number; readonly text: string }[];
    }[];
    /** Its `@viewCall` methods: each one's event, its name, and how many values a call hands it. */
    readonly called: readonly { readonly event: string; readonly method: string; readonly isStatic: boolean;
                                readonly verified: boolean; readonly args: number }[];
    /** For `kind === "entity"` (`defineEntity`): its named slots and component views. */
    readonly slots?: readonly {
        readonly key: string;
        readonly kind: "simulated" | "component";
        readonly simulated?: string;
        readonly componentName?: string;
        /** For a collider that is an entity of its own (a wheel, a second one of a kind): the component that keeps it, null where none does. */
        readonly part?: string | null;
    }[];
    readonly entityViews?: readonly { readonly simulated: string; readonly names: readonly string[] }[];
    /** The files of the plain classes with methods that the page may read objects of here: loaded with it, as nothing else on the page may name them. */
    readonly plain?: readonly string[];
    /** For `kind === "plain"`, a class of a family: the struct the match keeps one as. */
    readonly family?: string;
    /** For `kind === "packet"`: its name to other machines and its fields. None for one that others extend. */
    readonly packet?: PacketBinding;
}

export interface Lowered {
    /** The game, as Purr. */
    readonly purr: string;
    /** Binary asset files to write beside `game.purr` (e.g. `clips/*.clip` sampled from GLB/glTF). */
    readonly assets: ReadonlyMap<string, Uint8Array>;
    readonly assetSources: readonly string[];
    /** Its `game.purr.map`: which TypeScript each of its lines came from. */
    readonly map: string;
    readonly problems: readonly Problem[];
    /** Each file's simulated classes and defined entities, by the file's path as TypeScript has it. */
    readonly files: ReadonlyMap<string, readonly Binding[]>;
    /** The text of each file of `files`, as it was lowered: positions in `files` are of it. */
    readonly texts: ReadonlyMap<string, string>;
    /** The families of plain classes by their structs' names: the field that says which class one is of, and each class, from 1, with the fields it has. */
    readonly families: Readonly<Record<string, { readonly tag: string; readonly kinds: readonly (readonly [name: string, fields: readonly string[]])[] }>>;
    /** The program had no simulated class or defined entity. */
    readonly empty: boolean;
    /** The page's `Simulation.load` calls. */
    readonly loads: readonly Load[];
    /** The page's code opens or joins rooms. */
    readonly opensRooms: boolean;
}

/** A file as TypeScript parsed it, and how it was on disk then. */
interface Parsed {
    readonly file: ts.SourceFile;
    readonly time: number;
    readonly size: number;
    /** It wasn't being written as it was read: another write would have given it another time. */
    readonly settled: boolean;
}

/** Lowers a project's simulated TypeScript, again and again as it changes: TypeScript keeps what didn't change. */
export class Frontend {
    private program: ts.Program | undefined;
    private readonly root: string;
    /** The files of the last program as TypeScript parsed them, with `parsedAs`, the compiler options it did it by. */
    private parsed = new Map<string, Parsed>();
    private parsedAs = "";

    /** `root`: the project's folder, where its tsconfig.json is. */
    constructor(root: string) {
        this.root = resolve(root).replace(/\\/g, "/");
    }

    /** tsconfig.json's root files, with the shared library's declarations: what a new lowering would start from. */
    rootNames(shared: Shared): string[] {
        const configPath = `${this.root}/tsconfig.json`;
        if (!ts.sys.fileExists(configPath)) return [];
        const read = ts.readConfigFile(configPath, ts.sys.readFile);
        if (read.error) return [];
        const config = ts.parseJsonConfigFileContent(read.config, ts.sys, dirname(configPath), undefined, configPath);
        return shared.file ? [...new Set([...config.fileNames, shared.file])] : config.fileNames;
    }

    /**
     * The project as TypeScript reads it now. A file that didn't change since the last program isn't read or parsed
     * again: a save changes one, and the rest are mostly declarations (the DOM's, Three.js's). What an import means is
     * asked again each time, as a file or a package may have come since.
     */
    private programOf(rootNames: readonly string[], options: ts.CompilerOptions): ts.Program {
        const as = JSON.stringify(options);
        const last = as === this.parsedAs ? this.parsed : new Map<string, Parsed>();
        const now = new Map<string, Parsed>();
        const host = ts.createCompilerHost(options);
        const parse = host.getSourceFile;
        host.getSourceFile = (name, how, onError, again) => {
            const kept = last.get(name), readAt = Date.now();
            const stat = statSync(name, { throwIfNoEntry: false });
            const same = kept !== undefined && stat !== undefined
                && kept.file.impliedNodeFormat === (typeof how === "object" ? how.impliedNodeFormat : undefined)
                && (kept.settled && kept.time === stat.mtimeMs && kept.size === stat.size || kept.file.text === host.readFile(name));
            const file = same ? kept.file : parse(name, how, onError, again);
            if (file && stat) now.set(name, { file, time: stat.mtimeMs, size: stat.size, settled: stat.mtimeMs < readAt - 2000 });
            return file;
        };
        const program = ts.createProgram({ rootNames, options, host });
        this.parsed = now;
        this.parsedAs = as;
        return program;
    }

    /** Each file the last lowering read: its program's, tsconfig.json, and the assets it sampled. */
    inputs(lowered: Lowered): string[] {
        return [`${this.root}/tsconfig.json`, ...(this.program?.getSourceFiles().map(f => f.fileName) ?? []),
                ...lowered.assetSources];
    }

    lower(settings: Settings, shared: Shared = editorShared(this.root)): Lowered {
        const configPath = ts.sys.fileExists(`${this.root}/tsconfig.json`) ? `${this.root}/tsconfig.json` : undefined;
        if (!configPath) {
            return failed(`${this.root}`, "PTS0010", "The project has no tsconfig.json. Add one that includes your TypeScript files.");
        }
        const read = ts.readConfigFile(configPath, ts.sys.readFile);
        if (read.error) return failed(configPath, "PTS0010", flatten(read.error.messageText));
        const config = ts.parseJsonConfigFileContent(read.config, ts.sys, dirname(configPath), undefined, configPath);
        const program = this.programOf(shared.file ? [...new Set([...config.fileNames, shared.file])] : config.fileNames,
                                       { ...config.options, noEmit: true });
        this.program = program;
        const checker = program.getTypeChecker();
        const conflict = shared.conflict(program);
        if (conflict) return failed(conflict.file, "PTS0001", conflict.message, conflict.line, conflict.column);
        const sources = program.getSourceFiles().filter(f => !f.isDeclarationFile && !/[\\/]node_modules[\\/]/.test(f.fileName));
        const files = sources.filter(f => holdsSimulated(checker, f));
        const classes = new Classes(checker, files, shared, sources);
        const withClasses = new Set([...classes.all.map(c => c.file), ...classes.entities.map(e => e.file)]);
        const refusals = [...withClasses].flatMap(file => shared.refusals(checker, file));
        for (const { node, message } of refusals) classes.problems.push(problemAt("PTS0099", node, message));
        const problems: Problem[] = [...classes.problems];
        // TypeScript's own errors in a file with simulated classes or defined entities: the lowering reads what TypeScript worked out
        const addTypeScriptErrors = (file: ts.SourceFile) => {
            for (const d of [...program.getSyntacticDiagnostics(file), ...program.getSemanticDiagnostics(file)]) {
                if (d.category !== ts.DiagnosticCategory.Error || d.start === undefined || !d.file) continue;
                const { line, character } = d.file.getLineAndCharacterOfPosition(d.start);
                // Where the lowering said what to write, its word is the one said
                if (classes.problems.some(p => p.file === d.file!.fileName && p.line === line + 1
                    && p.column === character + 1)) continue;
                problems.push({ code: "PTS0010", file: d.file.fileName, line: line + 1, column: character + 1,
                                message: `TypeScript says: ${flatten(d.messageText)}` });
            }
        };
        for (const file of withClasses) addTypeScriptErrors(file);
        const said = classes.problems.length;
        const tree = new Tree(classes.all, classes.functions), helpers = new Helpers(checker, classes, tree, sources);
        const writer = new Writer(checker, classes, tree, helpers, problems, settings);
        const out = writer.write();
        problems.push(...helpers.problems());
        // What reading a type said while the methods were lowered (a local's type, a struct first named in a body):
        // once each, since a method is lowered more than once
        for (const late of classes.problems.slice(said)) {
            if (!problems.some(p => p.file === late.file && p.line === late.line && p.column === late.column
                && p.code === late.code && p.message === late.message)) problems.push(late);
        }
        // Only of a game that lowered whole: a method refused above may be the one that sets it
        const unset = problems.length ? null : classes.resultUnset();
        if (unset) problems.push(unset);
        for (const node of [...classes.enums, ...[...classes.structs].filter(([, struct]) => !struct.own).map(([node]) => node)]) {
            const file = node.getSourceFile();
            if (!withClasses.has(file)) {
                withClasses.add(file);
                addTypeScriptErrors(file);
            }
        }
        const bindings = new Map<string, Binding[]>();
        const texts = new Map<string, string>();
        for (const cls of classes.all) {
            texts.set(cls.file.fileName, cls.file.text);
            const list = bindings.get(cls.file.fileName) ?? [];
            const shown = writer.shown.filter(s => s.owner === cls);
            const plain = plainFiles([...cls.fields, ...cls.statics, ...shown.flatMap(s => s.fields)].map(f => f.type)).filter(file => file !== cls.file.fileName);
            list.push({ ...bindingOf(cls, classes.all, shown, classes, helpers), ...(plain.length ? { plain } : {}) });
            bindings.set(cls.file.fileName, list);
        }
        for (const [node, command] of classes.localCommands) {
            const file = node.getSourceFile();
            const parent = node.parent as ts.ClassDeclaration;
            const name = parent.name!.text;
            texts.set(file.fileName, file.text);
            const list = bindings.get(file.fileName) ?? [];
            let binding = list.find(b => b.name === name);
            if (!binding) {
                binding = { name, kind: "console", end: parent.end, blank: [], fields: {}, staticFields: {}, commands: [],
                    views: [], staticViews: [], waits: [], workers: [], heard: [], shown: [], called: [], locals: [] };
                list.push(binding);
                bindings.set(file.fileName, list);
            }
            if (binding.kind !== "simulated" && binding.kind !== "console") {
                problems.push(problemAt("PTS0004", node, "Put a local command on a page class or a Simulated class."));
                continue;
            }
            binding.locals!.push({ ...command, start: node.getStart(file), end: node.end, body: ts.getDecorators(node)!.at(-1)!.end });
        }
        for (const ent of classes.entities) {
            texts.set(ent.file.fileName, ent.file.text);
            const list = bindings.get(ent.file.fileName) ?? [];
            list.push(entityBindingOf(ent));
            bindings.set(ent.file.fileName, list);
        }
        const families: { -readonly [K in keyof Lowered["families"]]: Lowered["families"][K] } = {};
        for (const struct of new Set(classes.structs.values())) {
            const { family } = struct;
            if (family) families[struct.name] = { tag: family.tag, kinds: family.kinds.map(k => [k.cls.name, [...k.has]] as const) };
            for (const plain of family ? family.kinds : struct.plain ? [struct.plain] : []) {
                const { file, node, name } = plain.cls;
                texts.set(file.fileName, file.text);
                const list = bindings.get(file.fileName) ?? [];
                list.push({ name, kind: "plain", end: node.end, blank: [], fields: {}, staticFields: {}, commands: [],
                    views: [], staticViews: [], waits: [], workers: [], heard: [], shown: [], called: [],
                    ...(family ? { family: struct.name } : {}) });
                bindings.set(file.fileName, list);
            }
        }
        for (const { file, name, end, packet } of packetsOf(program, this.root, problems)) {
            texts.set(file.fileName, file.text);
            const list = bindings.get(file.fileName) ?? [];
            list.push({ name, kind: "packet", end, blank: [], fields: {}, staticFields: {}, commands: [], views: [], staticViews: [],
                waits: [], workers: [], heard: [], shown: [], called: [], ...(packet ? { packet } : {}) });
            bindings.set(file.fileName, list);
        }
        // The declarations have no JavaScript implementation. Only allow runtime references in source
        // ranges the Vite transform removes, including the simulated part around an inline View.
        if (shared.file) {
            for (const file of program.getSourceFiles()) {
                if (file.isDeclarationFile || program.isSourceFileFromExternalLibrary(file)) continue;
                const own = bindings.get(file.fileName) ?? [];
                const blank = own.flatMap(b => b.blank);
                const shown = own.flatMap(b => b.shown);
                const visit = (node: ts.Node): void => {
                    if (ts.isTypeNode(node)) return;
                    if (ts.isIdentifier(node) && shared.namespaces.has(node.text)
                        && shared.name(checker, checker.getSymbolAtLocation(node)) === node.text) {
                        const at = node.getStart(file);
                        const inside = (r: { start: number; end: number }) => r.start <= at && at < r.end;
                        if (!blank.some(inside) && (!shown.some(s => inside(s.in)) || shown.some(s => inside(s.arrow)))) {
                            problems.push(problemAt("PTS0007", node, node.text + " is a shared simulation library. " +
                                "Call it in simulated code and read the result from a field on the page."));
                        }
                    }
                    ts.forEachChild(node, visit);
                };
                visit(file);
            }
        }
        // Nothing has ground to walk but what the game's code gives: agents and what asks for the way would find none, and an obstacle is in no way
        if (!classes.laysGround) {
            const lay = "Give the object that is the ground its NavMesh when it spawns, like @on(Events.Spawned) lay() { " +
                "Navigation.setGround(this, Navigation.NavMesh.fromMesh(floor)); }";
            for (const ent of classes.entities) {
                const agent = navSlot(ent.slots, "agent"), obstacle = navSlot(ent.slots, "obstacle"), link = navSlot(ent.slots, "link");
                if (agent) problems.push(problemAt("PTS0004", agent.node, `${ent.name}'s PurrNavMeshAgent goes nowhere: the match has no ground to walk. ${lay}`));
                if (obstacle) problems.push(problemAt("PTS0004", obstacle.node, `${ent.name}'s PurrNavMeshObstacle is in nobody's way: the match has no ground to walk. ${lay}`));
                if (link) problems.push(problemAt("PTS0004", link.node, `${ent.name}'s PurrNavMeshLink leads nowhere: the match has no ground to walk. ${lay}`));
            }
            for (const [node, what] of classes.groundAsks) problems.push(problemAt("PTS0004", node, `${what}: the match has no ground to walk. ${lay}`));
        }
        if (!classes.givesObstacles && !classes.entities.some(ent => navSlot(ent.slots, "obstacle"))) {
            for (const node of classes.removesObstacles) {
                problems.push(problemAt("PTS0004", node, "Navigation.removeObstacle takes nothing away: nothing in the match has an obstacle. Give something one with " +
                    "Navigation.setObstacle or a PurrNavMeshObstacle in its defineEntity, or remove this line."));
            }
        }
        if (!classes.givesLinks) {
            for (const node of classes.removesLinks) {
                problems.push(problemAt("PTS0004", node, "Navigation.setLinks takes nothing away here: an empty list takes away the links that setLinks gave, and it gives none anywhere. " +
                    "Remove this line. For a PurrNavMeshLink, set its enabled to false."));
            }
        }
        for (const [node, { why, unless }] of classes.linkAsks) {
            if (!unless.some(name => classes.setsLink.has(name))) problems.push(problemAt("PTS0004", node, why));
        }
        // One that has no hole goes by nothing that's said of it. (With carving: false it's there to be turned on again)
        if (!classes.setsCarving) {
            for (const ent of classes.entities) {
                const options = navSlot(ent.slots, "obstacle")?.options;
                if (options && !options.has("carving")) for (const name of CARVING_OPTIONS) if (options.has(name)) classes.carvingAsks.set(options.get(name)!, name);
            }
            for (const [node, name] of classes.carvingAsks) {
                problems.push(problemAt("PTS0004", node, `${name} does nothing here: it's of the hole an obstacle cuts, and this one cuts none. Add carving: true, or remove ${name}.`));
            }
        }
        // What else the lowering has against an expression that names what TypeScript can't have of a library: that is why
        const refused = refusals.map(r => wholeOf(r.node));
        // A method the classes under its own inherit is lowered for each: its mistake is one
        const once = new Set<string>();
        const each = problems.filter(p => {
            if (p.code !== "PTS0099" && refused.some(node => holds(node, p))) return false;
            const key = `${p.file}:${p.line}:${p.column}:${p.code}:${p.message}`;
            return !once.has(key) && !!once.add(key);
        });
        const assets = animatorAssets(classes.animatorControllers, classes.playedAnimators(), [...classes.animatorUses.values()]);
        const assetSources = classes.animatorControllers.flatMap(ctrl => ctrl.sources);
        return { purr: out.text(), assets, assetSources, map: out.map(), problems: each, files: bindings, texts, families,
                 empty: classes.all.length === 0 && classes.entities.length === 0, loads: loadsOf(program),
                 opensRooms: opensRooms(program) };
    }
}

/** The whole expression or declaration that a name is written in, without the block it's a line of. */
function wholeOf(node: ts.Node): ts.Node {
    const { parent } = node;
    const more = ts.isExpression(parent) && !ts.isFunctionLike(parent) || ts.isTypeNode(parent) || ts.isQualifiedName(parent) || ts.isVariableDeclaration(parent)
        || ts.isVariableDeclarationList(parent) || ts.isExpressionStatement(parent) || ts.isReturnStatement(parent) || ts.isPropertyDeclaration(parent) || ts.isParameter(parent);
    return more ? wholeOf(parent) : node;
}

function holds(node: ts.Node, problem: Problem): boolean {
    const file = node.getSourceFile();
    if (file.fileName !== problem.file) return false;
    const at = file.getPositionOfLineAndCharacter(problem.line - 1, problem.column - 1);
    return node.getStart(file) <= at && at < node.end;
}

function failed(file: string, code: string, message: string, line = 1, column = 1): Lowered {
    return { purr: "", assets: new Map(), assetSources: [], map: "", problems: [{ code, file, line, column, message }], files: new Map(),
             texts: new Map(), families: {}, empty: true, loads: [], opensRooms: false };
}

/**
 * The game's Purr, and its map, by which purr speaks of the TypeScript: each left alone where
 * it's as it was. `setting` finds the config's own line of one of the simulation's settings, which no simulated class wrote.
 */
export function writePurr(folder: string, lowered: Lowered, setting: (key: string) => Origin | null): void {
    mkdirSync(folder, { recursive: true });
    const [host, ...rest] = lowered.map.split("\n");
    const map = [host, ...settingsMap(lowered.purr, setting), ...rest].join("\n");
    for (const [name, text] of [["game.purr", lowered.purr], ["game.purr.map", map]] as const) {
        const file = join(folder, name);
        if (!existsSync(file) || readFileSync(file, "utf8") !== text) writeFileSync(file, text);
    }
}

/** The map's entries of the Purr's `settings`: each line's place in the config, and no place for the others. */
function settingsMap(purr: string, setting: (key: string) => Origin | null): string[] {
    const lines = purr.split("\n");
    const start = lines.indexOf("settings");
    if (start < 0) return [];
    return lines.slice(start, lines.indexOf("}", start) + 1).map((line, i) => {
        const at = setting(/^\s*(\w+) = /.exec(line)?.[1] ?? "");
        return at ? `${start + i + 1}\t${at.file}\t${at.line}\t${at.column}` : `${start + i + 1}\t\t0\t0`;
    });
}

/**
 * Writes what the lowered program has beside its game.purr, for the page and the native server alike, and removes what an
 * earlier one had there. Whether the game is another for it: where its messages are (a .map) is not.
 */
export function writeAssets(folder: string, lowered: Lowered): boolean {
    let changed = false;
    for (const [path, bytes] of lowered.assets) {
        const target = join(folder, path);
        if (existsSync(target) && readFileSync(target).equals(bytes)) continue;
        mkdirSync(dirname(target), { recursive: true });
        writeFileSync(target, bytes);
        changed ||= !path.endsWith(".map");
    }
    const clips = join(folder, "clips");
    const had = existsSync(clips) ? readdirSync(clips).filter(name => /^C_\w+_\d+\.clip$/.test(name)).map(name => `clips/${name}`) : [];
    for (const path of [...had, "animators.purrbake", "animators.purrbake.map"]) {
        if (lowered.assets.has(path) || !existsSync(join(folder, path))) continue;
        rmSync(join(folder, path));
        changed = true;
    }
    return changed;
}

function flatten(text: string | ts.DiagnosticMessageChain): string {
    return ts.flattenDiagnosticMessageText(text, "\n");
}

/** The component of its entity that a parameter asks for: a class, a body, a collider, an agent, an obstacle, a link, or the one that keeps a part of it. */
function asked(p: SimParam): string {
    if (isNavKind(p.component)) return NAV_PARTS[p.component].component;
    return p.part ?? (p.type.k === "entity" && p.type.of ? p.type.of.name : purrType(p.type));
}

/** What makes one of a class of a family, `Hunt_constructor`, and what runs the body of the one a value is of, `WolfState_tick_any`. */
interface Making { readonly key: string; readonly making: SimPlain }
interface Picking { readonly key: string; readonly picked: Picked }

class Writer {
    private readonly out = new Out();
    /** The functions written, by their keys, and those the code calls that are still to write. */
    private readonly written = new Set<string>();
    /** The functions already lowered as what a worker calls (workerReach), by their variants' keys. */
    private readonly workerChecked = new Set<string>();
    private readonly pending: (Variant | Dispatch | Making | Picking)[] = [];
    /** The functions that pick a family's body, by what they pick, and their names. */
    private readonly picking = new Map<string, Picking>();
    /** Each entry's systems or handlers, by the entry's Purr name: what @after and @before name. */
    private readonly systemsOf = new Map<string, string[]>();
    /** Each `View(...)` call of a class's simulated methods, numbered in the order they're written. */
    private readonly shownIndex = new Map<ts.CallExpression, number>();
    /** The functions of SUPPORT the game's code calls, written once after it. */
    private readonly support = new Set<string>();
    /** Whether an input's sample reads the page's camera or screen: PurrPageCamera is declared. */
    private camera = false;
    /** Generated per-type support helpers (e.g. Visibility component wrappers), written once after SUPPORT. */
    private readonly customSupport = new Map<string, readonly string[]>();
    /** Defined entities with compound parts / tilemaps that need a `purrAttachParts_<Name>` helper. */
    private readonly attachParts = new Set<SimEntity>();
    /** The Views, as their methods were lowered. */
    readonly shown: Shown[] = [];
    private readonly sharing: Sharing;

    constructor(
        private readonly checker: ts.TypeChecker,
        private readonly classes: Classes,
        private readonly tree: Tree,
        private readonly helpers: Helpers,
        private readonly problems: Problem[],
        private readonly settings: Settings,
    ) {
        this.sharing = new Sharing(checker, classes, helpers, helpers.sources);
    }

    write(): Out {
        const out = this.out;
        out.raw(0, "// Written by @purrnet/vite from the game's simulated TypeScript. Don't edit it: it's written again");
        out.raw(0, "// each time the TypeScript changes, and purr's errors in it are said at the TypeScript's lines.");
        if (this.classes.physics) {
            out.line(0, `using Box${this.classes.physics}D;`, this.classes.physicsOrigin);
        }
        out.raw(0, "settings");
        out.raw(0, "{");
        out.raw(1, `title = ${JSON.stringify(this.settings.title)};`);
        if (this.settings.tickRate !== undefined) out.raw(1, `tickRate = ${this.settings.tickRate};`);
        if (this.settings.maxPlayers !== undefined) out.raw(1, `maxPlayers = ${this.settings.maxPlayers};`);
        if (this.settings.timeout !== undefined) out.raw(1, `timeout = ${this.settings.timeout};`);
        if (this.settings.lateJoiners === "always-checked") out.raw(1, "lateJoiners = LateJoiners.AlwaysChecked;");
        if (this.settings.lateJoiners === "never-checked") out.raw(1, "lateJoiners = LateJoiners.NeverChecked;");
        if (this.settings.lateJoinLimit !== undefined) out.raw(1, `lateJoinLimit = ${this.settings.lateJoinLimit};`);
        if (this.settings.maxRewind !== undefined && this.settings.maxRewind > 0) out.raw(1, `maxRewind = ${this.settings.maxRewind};`);
        if (this.settings.prediction === "delay") out.raw(1, "prediction = Prediction.Delay;");
        if (this.settings.prediction === "owned") out.raw(1, "prediction = Prediction.Owned;");
        if (this.settings.predictionRange !== undefined) out.raw(1, `predictionRange = ${this.settings.predictionRange};`);
        if (this.settings.earlyInputs === false) out.raw(1, "earlyInputs = false;");
        if (this.settings.hostMigration) out.raw(1, "hostMigration = true;");
        if (this.settings.propagateOwnership === false) out.raw(1, "propagateOwnership = false;");
        out.raw(1, "rightHanded = true;"); // As glTF is, and every renderer the page can have: what a replay is shown by
        out.raw(0, "}");
        out.blank();
        out.raw(0, "scene Main { }");
        for (const cls of this.classes.all) this.numberViews(cls);
        for (const cls of this.classes.all) if (!cls.nativeOnly) this.declare(cls);
        for (const ent of this.classes.entities) {
            this.declareEntity(ent);
        }
        this.declareParts();
        this.planSystems();
        for (const [node, local] of this.classes.localCommands) {
            const owner = this.classes.all.find(c => c.node === node.parent);
            if (owner) this.checkView({ node, owner, name: local.name, params: [], eventOf: null });
        }
        for (const cls of this.classes.all) {
            for (const method of cls.methods) {
                if (method.kind === "view" || method.kind === "viewCall") this.checkView(method);
                else if (method.kind === "local") this.heard(method);
                else if (method.kind === "sample" || method.isAbstract) continue;
                else if (method.kind === "worker" || method.kind === "native") this.worker(method);
                else if (method.kind === "helper") {
                    // Its own class's body; the bodies of the classes under it whose calls resolve otherwise, where called
                    if (method.signature && this.helpers.lowered(method)) this.problems.push(...method.signature);
                    else if (this.helpers.lowered(method) && (method.isStatic || !this.tree.abstractIn(method, cls))) {
                        this.function(this.tree.variant(method, cls, "function"));
                    }
                } else if (method.isStatic || method.kind === "command") {
                    this.entry(method, null);
                } else {
                    for (const region of this.tree.regions(method)) if (region.written) this.entry(method, region);
                }
            }
        }
        // What the code called that isn't written yet: bodies for other classes, entries as functions, picks
        while (this.pending.length) {
            const next = this.pending.shift()!;
            if (this.written.has(next.key)) continue;
            if ("picked" in next) this.pickedFunction(next);
            else if ("making" in next) this.makingFunction(next);
            else if ("cases" in next) this.anyFunction(next);
            else this.function(next);
        }
        for (const shown of this.shown) this.shownEvent(shown);
        for (const cls of this.classes.all) {
            for (const method of cls.methods) if (method.kind === "viewCall" && viewCallRoot(method) === method) this.calledEvent(method);
        }
        this.writeForms();
        for (const ent of this.attachParts) this.attachPartsFunction(ent);
        if (this.camera) {
            out.blank();
            for (const line of PAGE_CAMERA) out.line(0, line, null);
        }
        for (const name of [...this.support].sort()) {
            out.blank();
            for (const line of SUPPORT[name]!) out.line(0, markPhysics(line), null);
        }
        for (const name of [...this.customSupport.keys()].sort()) {
            out.blank();
            for (const line of this.customSupport.get(name)!) out.line(0, line, null);
        }
        // A method body can be the only reference to an enum. Emit after all bodies have been visited.
        if (this.classes.enums.size) {
            const names = new Set([...this.classes.all, ...this.classes.entities].map(c => c.name));
            for (const node of this.classes.enums) {
                const name = purrTypeName(node.name.text);
                if (names.has(name)) {
                    this.problems.push(problemAt("PTS0008", node.name,
                        `${name} is already the name of a simulated type. Rename one.`));
                    continue;
                }
                names.add(name);
                if (!node.members.length) {
                    this.problems.push(problemAt("PTS0001", node.name, "A simulated enum needs at least one numeric member"));
                    continue;
                }
                out.blank();
                out.line(0, `enum ${name}`, node.name);
                out.line(0, "{", node);
                node.members.forEach((member, i) => {
                    const value = this.checker.getConstantValue(member);
                    if (typeof value !== "number" || !Number.isInteger(value) || value < -2147483648 || value > 2147483647) {
                        this.problems.push(problemAt("PTS0001", member,
                            "A simulated enum member needs a whole number from -2147483648 to 2147483647"));
                        return;
                    }
                    const key = this.checker.getSymbolAtLocation(member.name)?.name;
                    if (!key) {
                        this.problems.push(problemAt("PTS0001", member.name, "This enum member needs a plain name"));
                        return;
                    }
                    out.line(1, `${purrWord(key)} = ${intText(value)}${i + 1 < node.members.length ? "," : ""}`, member);
                });
                out.line(0, "}", node);
            }
        }
        this.writeStructs();
        const declared = out.lines.flatMap(line => /^(?:component|singleton|struct|event|enum|input) @?(\w+)/.exec(line)?.[1] ?? []);
        out.settle(`Box${this.classes.physics}D`, new Set(declared));
        return out;
    }

    /**
     * The structs the game's TypeScript declares, each as Purr's struct of the same name and
     * fields. After every body, since a body's local may be the first to name one.
     */
    private writeStructs(): void {
        const out = this.out;
        const names = new Map<string, string>();
        for (const type of [...this.classes.all, ...this.classes.entities]) names.set(type.name, "a simulated type");
        for (const node of this.classes.enums) names.set(purrTypeName(node.name.text), "an enum");
        for (const struct of new Set(this.classes.structs.values())) {
            const other = names.get(struct.name);
            if (other) {
                this.problems.push(problemAt("PTS0008", struct.node.name!, `${struct.name} is already the name of ${other}. Rename one.`));
                continue;
            }
            names.set(struct.name, "a struct");
            for (const { cls } of struct.family?.members.values() ?? []) {
                if (cls.name === struct.name) continue;
                const other = names.get(cls.name);
                if (other) this.problems.push(problemAt("PTS0008", cls.node.name!, `${cls.name} is already the name of ${other}. Rename one.`));
                else names.set(cls.name, `a class of ${struct.name}`);
            }
            if (struct.broken || struct.own === "package") continue; // Said where it is declared; a package's own is its
            if (struct.own) {
                out.blank();
                out.line(0, `struct ${struct.name} { ${struct.fields.map(f => `${purrType(f.type)} ${purrWord(f.name)};`).join(" ")} }`, null);
                continue;
            }
            out.blank();
            out.doc(0, struct.doc, struct.node);
            out.line(0, `struct ${struct.name}`, struct.node.name!);
            out.line(0, "{", struct.node);
            if (struct.family) {
                out.line(1, `/// Which it is: ${struct.family.kinds.map((k, i) => `${i + 1} for ${k.cls.name}`).join(", ")}, 0 for null. The fields are every class's, zero where its class has none`, struct.node);
                out.line(1, `[Kind(${struct.family.kinds.map(k => JSON.stringify(k.cls.name)).join(", ")})] int ${struct.family.tag};`, struct.node);
            }
            for (const field of struct.fields) {
                out.doc(1, field.doc, field.node);
                out.line(1, `${purrType(field.type)} ${purrWord(field.name)};`, field.node);
            }
            out.line(0, "}", struct.node);
        }
    }

    /** A defined entity's marker component (`component Crate { }`). */
    private declareEntity(ent: SimEntity): void {
        const out = this.out;
        out.blank();
        out.doc(0, ent.doc, ent.statement);
        out.line(0, `component ${ent.name} { }`, ent.node.name);
    }

    /** The components that keep an entity's wheels, and its second colliders the code names: each the part's entity. */
    private declareParts(): void {
        const declared = new Set<string>();
        for (const ent of this.classes.entities) {
            for (const slot of ent.slots) {
                if (slot.kind !== "physics" || !slot.part?.kept || declared.has(slot.part.kept)) continue;
                declared.add(slot.part.kept);
                if (slot.tsName === "TilemapCollider" && !declared.has("PurrTiles")) {
                    declared.add("PurrTiles");
                    this.out.blank();
                    for (const line of TILES) this.out.line(0, markPhysics(line), slot.node);
                }
                this.out.blank();
                this.out.line(0, `/// The ${slot.key} of an entity: a ${slot.tsName} that is a part of it, on an entity of its own`, slot.node);
                this.out.line(0, `component ${slot.part.kept} { Entity<${isWheel(slot) ? WHEEL_COMPONENT : PACKAGE + slot.purr}> of; }`, slot.node);
            }
        }
    }

    private tileOutlines = false;

    /** Attaches extra compound / tilemap `Part` shapes to a spawned `defineEntity`. */
    private attachPartsFunction(ent: SimEntity): void {
        const out = this.out;
        // Use a lightweight dummy Code instance (owner doesn't matter for static entity slot rendering)
        const dummyOwner = this.classes.all[0]!;
        const dummyMethod: SimMethod = dummyOwner?.methods[0] ?? {
            name: "__parts", node: ent.node as unknown as ts.MethodDeclaration, owner: dummyOwner,
            kind: "helper", isStatic: true, event: null, eventOf: null, verified: false,
            withOwnership: false, isAsync: false,
            params: [], sender: null, returns: { k: "void" }, doc: "", purr: "__parts",
            after: [], before: [], isAbstract: false,
        };
        const helper = new Code({
            checker: this.checker, classes: this.classes, tree: this.tree, helpers: this.helpers, sharing: this.sharing,
            shownIndex: this.shownIndex, support: this.support, customSupport: this.customSupport, use: () => {}, useAny: () => {},
            started: plain => `${plain.struct.name} { }`, starts: () => [], make: () => "", usePicked: () => "",
        }, dummyMethod, new Out(), this.problems);
        const { params, lines } = helper.compileEntityParts(ent);
        if (!lines.length) return;
        if (!this.tileOutlines && lines.some(line => line.includes(`${PACKAGE}Chain {`) && line.includes(" PurrTile {"))) {
            this.tileOutlines = true;
            out.blank();
            for (const line of TILE_OUTLINES) out.line(0, markPhysics(line), ent.node.name);
        }
        out.blank();
        out.line(0, `Entity<${ent.name}> purrAttachParts_${ent.name}(${[`Entity<${ent.name}> owner`, ...params].join(", ")})`, ent.node.name);
        out.line(0, "{", null);
        for (const line of lines) out.line(1, line, ent.node.name);
        out.line(1, "return owner;", ent.node.name);
        out.line(0, "}", null);
    }

    /** The `View(...)` calls of a class's simulated methods, in the order they're written. */
    private numberViews(cls: SimClass): void {
        let n = 0;
        const visit = (node: ts.Node): void => {
            if (ts.isCallExpression(node) && ts.isIdentifier(node.expression)
                && ownName(this.checker, this.checker.getSymbolAtLocation(node.expression)) === "View") {
                this.shownIndex.set(node, n++);
            }
            node.forEachChild(visit);
        };
        for (const method of cls.methods) {
            if (method.kind !== "view" && method.kind !== "local" && method.kind !== "viewCall" && method.node.body) visit(method.node.body);
        }
    }

    /** A `@viewCall` method's event: whose and which method, then a value a parameter. */
    private calledEvent(method: SimMethod): void {
        const out = this.out;
        const at = method.node.name;
        out.blank();
        out.line(0, `/// ${method.owner.name}'s @viewCall ${method.name}: sent where simulated code calls it, played by the page`, at);
        out.line(0, "[Shown]", at);
        out.line(0, `event ${viewCallEvent(method).event}`, at);
        out.line(0, "{", null);
        out.line(1, "Entity self;", null);
        out.line(1, "int line;", null);
        method.params.forEach((p, i) => out.line(1, `${purrType(p.type)} a${i};`, p.node));
        out.line(0, "}", null);
    }

    /** A View's event: whose and which line, then what the lambda reads, copied at the line. */
    private shownEvent(shown: Shown): void {
        const out = this.out;
        out.blank();
        out.line(0, `/// ${shown.owner.name}'s View(() => ...) in ${shown.in.name}: sent at its line, heard by the page`, shown.arrow);
        out.line(0, "[Shown]", shown.arrow);
        out.line(0, `event ${shown.event}`, shown.arrow);
        out.line(0, "{", null);
        out.line(1, "Entity self;", null);
        out.line(1, "int line;", null);
        for (const f of shown.fields) out.line(1, `${purrType(f.type)} ${f.name};`, shown.arrow);
        out.line(0, "}", null);
    }

    /** An `@on(...) @local` method: the page's, as a view is. Purr's own events are heard for it by a tap. */
    private heard(method: SimMethod): void {
        this.checkView(method);
        if (method.eventOf) return; // The game's own events are heard already
        const cls = method.owner;
        const out = this.out;
        out.blank();
        out.line(0, `/// What the page hears for ${cls.name}.${method.name}`, method.node.name);
        out.line(0, "[Embed]", method.node.name);
        out.line(0, `local event(${method.verified ? "verified " : ""}${method.event} heard) ` +
            `PurrHeard_${method.purr}(${method.isStatic
                ? method.event === "PlayerJoined" || method.event === "PlayerLeft" || method.changedField?.isStatic ? ""
                : method.params.filter(p => p.component).map(p => `with ${asked(p)}`).join(", ")
                : `with ${cls.name}`}) { }`, method.node.name);
    }

    /** A class's component (or input) and its statics' singleton. */
    private declare(cls: SimClass): void {
        const out = this.out;
        out.blank();
        out.doc(0, cls.doc, cls.node);
        out.line(0, `${cls.kind === "simulated" ? "component" : cls.kind} ${cls.name}`, cls.node.name ?? cls.node);
        out.line(0, "{", null);
        for (const field of cls.fields) this.field(field, cls.kind !== "input");
        // Where the entity is in each of the class's trees
        for (const bt of cls.behaviorTrees) out.line(1, `BehaviorTrees.Mind ${bt.place};`, bt.node.name);
        const sample = cls.methods.find(m => m.kind === "sample");
        if (sample) {
            if (cls.fields.length) out.blank();
            const body = new Out();
            const code = this.code(sample, body);
            if (code.body(2)) {
                // devices.camera and devices.screen: the camera the page wrote this frame, a local singleton
                if (code.usesCamera) this.camera = true;
                const camera = (code.usesCamera ? ", PurrPageCamera purrPage" : "")
                    // devices.camera.fov and the rest by Three.js's names: the camera every input carries, as written this frame
                    + (code.usesCameraNow ? ", PurrCameraNow purrCameraNow" : "");
                out.line(1, `Sample(Devices ${code.purrName(sample.params[0]?.name ?? "devices")}${camera})`, sample.node.name);
                out.line(1, "{", null);
                out.append(body);
                out.line(1, "}", null);
            }
        }
        out.line(0, "}", null);
        if (cls.statics.length) {
            out.blank();
            out.line(0, `/// ${cls.name}'s statics: one value of each for the match`, cls.node.name ?? cls.node);
            out.line(0, `singleton ${cls.staticsName}`, cls.node.name ?? cls.node);
            out.line(0, "{", null);
            for (const field of cls.statics) this.field(field, true);
            out.line(0, "}", null);
        }
    }

    private field(field: SimField, withDefault: boolean): void {
        this.out.doc(1, field.doc, field.node);
        const value = (withDefault || field.guess === "Accumulate") && field.node.initializer ? this.constant(field.node.initializer, field.type) : null;
        if (value && field.guess === "Accumulate") {
            const zero = field.type.k === "bool" ? "false" : field.type.k === "vec2" ? "Vec2.zero" : field.type.k === "vec3" ? "Vec3.zero" : field.type.k === "int3" ? "Int3.zero" : "0";
            this.problems.push(problemAt("PTS0004", field.node.initializer!, `An @accumulate field starts at ${zero}, which a tick with nothing new has. Write ${field.name} = ${zero}.`));
            return;
        }
        const mark = field.correction ? `[${field.correction}] ` : field.guess ? `[${field.guess}] ` : field.result ? "[MatchResult] " : "";
        const fine = field.precision === undefined ? "" : `[Precision(${floatText(field.precision)})] `;
        this.out.line(1, `${mark}${fine}${purrType(field.type)} ${field.purr}${value ? ` = ${value}` : ""};`, field.node);
    }

    /** What the fields of an object of `plain` start as, those of the classes above it first, up to `last` where it's given. */
    private startsOf(plain: SimPlain, last: SimPlain = plain): Map<string, ts.Expression> {
        const starts = new Map<string, ts.Expression>();
        const add = (at: SimPlain | null): void => {
            if (!at) return;
            add(at.above);
            for (const [name, start] of at.starts) starts.set(name, start);
        };
        add(last);
        return starts;
    }

    /**
     * An object of a plain class with its fields as `set` has them: Purr's literal of the ones that aren't zero, and which
     * class it is where that is one of a family. null where all are zero, or after saying which can't be.
     */
    private started(plain: SimPlain, set: ReadonlyMap<string, ts.Expression>): string | null {
        const { struct } = plain, { family } = struct;
        const parts: string[] = family ? [`${family.tag} = ${family.kinds.indexOf(plain) + 1}`] : [];
        for (const field of struct.fields) {
            const start = plain.has.has(field.name) ? set.get(field.name) : undefined;
            const value = start ? this.constant(start, field.type) : null;
            if (value !== null) parts.push(`${purrWord(field.name)} = ${value}`);
        }
        return parts.length ? `${struct.name} { ${parts.join(", ")} }` : null;
    }

    /** `brain = new Machine(3)`: what its constructor sets, which for a field's start is a constant for each. null after saying why not. */
    private made(node: ts.NewExpression, plain: SimPlain, refuse: (why: string) => null): Map<string, ts.Expression> | null {
        const by = maker(plain), { name } = plain.cls, given = node.arguments ?? [], takes = by?.maker!.params.length ?? 0;
        if (given.length > takes) return refuse(`${name} takes ${takes} value${takes === 1 ? "" : "s"}`);
        const set = new Map<string, ts.Expression>();
        const run = (at: SimPlain | null, given: readonly ts.Expression[]): boolean => {
            if (!at) return true;
            const args = new Map<string, ts.Expression>();
            const own = () => {
                for (const [field, start] of at.starts) set.set(field, start);
                for (const field of at.kept) set.set(field, args.get(field)!);
            };
            if (!at.maker) {
                if (!run(at.above, given)) return false;
                own();
                return true;
            }
            const no = (why: string) => { refuse(why); return false; };
            for (const [i, p] of at.maker.params.entries()) {
                const from = given[i] ?? p.node.initializer;
                if (!from) return no(`${p.name}, which new ${name}(...) needs`);
                args.set(p.name, from);
            }
            const from = (e: ts.Expression) => ts.isIdentifier(e) ? args.get(e.text) ?? e : e;
            if (!at.above) own();
            for (const line of at.maker.node.body!.statements) {
                const e = ts.isExpressionStatement(line) ? line.expression : undefined;
                if (e && ts.isCallExpression(e) && e.expression.kind === ts.SyntaxKind.SuperKeyword) {
                    if (!run(at.above, e.arguments.map(from))) return false;
                    own();
                    continue;
                }
                const to = e && ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.EqualsToken && ts.isPropertyAccessExpression(e.left)
                    && e.left.expression.kind === ts.SyntaxKind.ThisKeyword ? e.left.name.text : undefined;
                if (!to) return no(`${at.cls.name}'s constructor does more than set its fields, as this.speed = speed does`);
                set.set(to, from((e as ts.BinaryExpression).right));
            }
            return true;
        };
        return run(plain, given) ? set : null;
    }

    /** A field's initializer, as Purr's default: a constant. null for the type's zero. */
    private constant(node: ts.Expression, type: PType): string | null {
        const resolveConst = (e: ts.Expression): ts.Expression | null => {
            if (!ts.isIdentifier(e)) return null;
            const sym = this.checker.getSymbolAtLocation(e);
            const target = sym && (sym.flags & ts.SymbolFlags.Alias) ? this.checker.getAliasedSymbol(sym) : sym;
            const declared = target?.valueDeclaration ?? target?.declarations?.[0];
            if (declared && ts.isVariableDeclaration(declared) && declared.initializer
                && (ts.getCombinedNodeFlags(declared) & ts.NodeFlags.Const) !== 0) return declared.initializer;
            return null;
        };
        const number = (e: ts.Expression): number | null => {
            if (ts.isNumericLiteral(e)) return Number(e.text.replace(/_/g, ""));
            const init = resolveConst(e);
            if (init) return number(init);
            if (ts.isPrefixUnaryExpression(e) && e.operator === ts.SyntaxKind.MinusToken) {
                const n = number(e.operand);
                return n === null ? null : -n;
            }
            if (ts.isPrefixUnaryExpression(e) && e.operator === ts.SyntaxKind.TildeToken) {
                const n = number(e.operand);
                return n !== null && Number.isInteger(n) ? ~n : null;
            }
            if (ts.isParenthesizedExpression(e) || ts.isAsExpression(e)) return number(e.expression);
            const member = this.classes.enumNumber(e); // An enum's value is its number
            if (member !== undefined) return member;
            if (ts.isBinaryExpression(e)) {
                const l = number(e.left);
                const r = number(e.right);
                if (l === null || r === null) return null;
                switch (e.operatorToken.kind) {
                case ts.SyntaxKind.PlusToken: return l + r;
                case ts.SyntaxKind.MinusToken: return l - r;
                case ts.SyntaxKind.AsteriskToken: return l * r;
                case ts.SyntaxKind.LessThanLessThanToken: return Number.isInteger(l) && Number.isInteger(r) ? (l << r) : null;
                case ts.SyntaxKind.GreaterThanGreaterThanToken: return Number.isInteger(l) && Number.isInteger(r) ? (l >> r) : null;
                case ts.SyntaxKind.GreaterThanGreaterThanGreaterThanToken: return Number.isInteger(l) && Number.isInteger(r) ? (l >>> r) : null;
                case ts.SyntaxKind.BarToken: return Number.isInteger(l) && Number.isInteger(r) ? (l | r) : null;
                case ts.SyntaxKind.AmpersandToken: return Number.isInteger(l) && Number.isInteger(r) ? (l & r) : null;
                case ts.SyntaxKind.CaretToken: return Number.isInteger(l) && Number.isInteger(r) ? (l ^ r) : null;
                }
            }
            return null;
        };
        const refuse = (why: string) => {
            this.problems.push(problemAt("PTS0002", node, `Expected a constant: ${why}. Set computed values in @on(Events.EarlySpawned) or spawn.`));
            return null;
        };
        switch (type.k) {
        case "enum": {
            let expr = resolveConst(node) ?? node;
            while (ts.isParenthesizedExpression(expr) || ts.isAsExpression(expr)) expr = expr.expression;
            const member = this.classes.enumMember(expr);
            if (member && sameType(member.type, type)) return member.code;
            return refuse(`a member of ${type.of.name.text}`);
        }
        case "float": case "int": {
            const n = number(node);
            if (n === null) return refuse("a literal number");
            if (type.k === "int" && !Number.isInteger(n)) {
                this.problems.push(problemAt("PTS0005", node, `This field is an i32, and ${node.getText()} is a fraction`));
                return null;
            }
            if (type.k === "int" && (n < -2147483648 || n > 2147483647)) {
                this.problems.push(problemAt("PTS0005", node, "An i32 field needs a whole number from -2147483648 to 2147483647"));
                return null;
            }
            if (!Number.isFinite(Math.fround(n))) return refuse("a number that fits in an f32");
            if (n === 0) return null;
            return type.k === "int" ? intText(n) : floatText(n);
        }
        case "bool": {
            const expr = resolveConst(node) ?? node;
            if (expr.kind === ts.SyntaxKind.TrueKeyword) return "true";
            if (expr.kind === ts.SyntaxKind.FalseKeyword) return null;
            return refuse("true or false");
        }
        case "text": {
            // Written there, or a constant (local or imported: const CALLED = "bumper")
            const written: ts.Expression = resolveConst(node) ?? node;
            const text = textOf(written);
            if (text === null) return refuse("a literal string");
            if (text === "") return null;
            return purrText(text) ?? refuse("a string with no control characters except tabs and line breaks");
        }
        case "list": {
            if (!ts.isArrayLiteralExpression(node)) return refuse("a list literal, like [] or [1, 2]");
            const items: string[] = [];
            for (const element of node.elements) {
                const before = this.problems.length;
                const item = ts.isSpreadElement(element) ? refuse("a value for each item, with no spread")
                    : this.constant(element, type.of);
                if (this.problems.length !== before) return null;
                items.push(item ?? zeroOf(type.of));
            }
            return items.length ? `[${items.join(", ")}]` : null;
        }
        case "map": {
            if (ts.isNewExpression(node) && ts.isIdentifier(node.expression) && node.expression.text === "Map") {
                if (!node.arguments || node.arguments.length === 0) return null;
                return refuse("an empty Map. Add entries in @on(Events.Started)");
            }
            return refuse("new Map<K, V>()");
        }
        case "set": {
            if (ts.isNewExpression(node) && ts.isIdentifier(node.expression) && node.expression.text === "Set") {
                if (!node.arguments || node.arguments.length === 0) return null;
                if (node.arguments.length === 1 && ts.isArrayLiteralExpression(node.arguments[0]!)) {
                    const items: string[] = [];
                    for (const element of node.arguments[0]!.elements) {
                        const before = this.problems.length;
                        const item = ts.isSpreadElement(element) ? refuse("a value for each item, with no spread")
                            : this.constant(element, type.of);
                        if (this.problems.length !== before) return null;
                        items.push(item ?? zeroOf(type.of));
                    }
                    return items.length ? `[${items.join(", ")}]` : null;
                }
                return refuse("new Set<T>() or new Set<T>([1, 2])");
            }
            return refuse("new Set<T>() or new Set<T>([1, 2])");
        }
        case "entity":
            if (node.kind === ts.SyntaxKind.NullKeyword) return null;
            return refuse("null");
        case "player":
            if (ts.isIdentifier(node) && node.text === "noPlayer") return null;
            return refuse("noPlayer");
        case "vec2": case "vec3": case "quat": {
            const text = node.getText().replace(/\s+/g, "");
            const known: Record<string, string | null> = {
                "Vec2.zero": null, "Vec3.zero": null, "Vec2.one": "float2(1, 1)", "Vec3.one": "float3(1, 1, 1)",
                "Vec3.up": "float3(0, 1, 0)", "Vec3.down": "float3(0, -1, 0)", "Vec3.right": "float3(1, 0, 0)",
                "Vec3.left": "float3(-1, 0, 0)", "Vec3.forward": "float3(0, 0, 1)", "Vec3.back": "float3(0, 0, -1)",
                "Quat.identity": "quaternion.identity",
            };
            if (text in known) return known[text]!;
            if (ts.isNewExpression(node) && ts.isIdentifier(node.expression)) {
                const parts = (node.arguments ?? []).map(number);
                const size = type.k === "vec2" ? 2 : type.k === "vec3" ? 3 : 4;
                if (parts.every(p => p !== null) && parts.length <= size) {
                    const values = parts as number[];
                    while (values.length < size) values.push(type.k === "quat" && values.length === 3 ? 1 : 0);
                    if (type.k !== "quat" && values.every(v => v === 0)) return null;
                    return `${type.k === "quat" ? "quaternion" : `float${size}`}(${values.map(v => floatText(v)).join(", ")})`;
                }
            }
            return refuse(`${type.k === "quat" ? "Quat.identity" : "Vec3.zero"}, or new ${type.k === "vec2" ? "Vec2" : type.k === "vec3" ? "Vec3" : "Quat"}(...) with literal numbers`);
        }
        case "struct": {
            // `{ x: 1, y: 2 }`: every field a constant, and Purr's struct literal of those that aren't the field's zero
            let literal: ts.Expression = node;
            while (ts.isParenthesizedExpression(literal) || ts.isAsExpression(literal) || ts.isSatisfiesExpression(literal)) literal = literal.expression;
            const struct = type.of;
            if (struct.plain) {
                if (struct.broken) return null;
                if (struct.family && literal.kind === ts.SyntaxKind.NullKeyword) return null;
                const plain = ts.isNewExpression(literal) ? this.classes.plainMade(literal) : undefined;
                if (plain?.struct !== struct || struct.family && !struct.family.kinds.includes(plain)) {
                    return refuse(struct.family ? `null or a new ${madeOf(struct)}(...)` : `new ${struct.name}(...)`);
                }
                const set = this.made(literal as ts.NewExpression, plain, refuse);
                return set && this.started(plain, set);
            }
            if (!ts.isObjectLiteralExpression(literal)) return refuse(`an object literal with ${struct.said}'s fields, like { ${struct.fields[0]?.name ?? "x"}: ... }`);
            if (struct.broken) return null;
            const given = new Map<string, ts.Expression>();
            for (const property of literal.properties) {
                const name = property.name && (ts.isIdentifier(property.name) || ts.isStringLiteral(property.name)) ? property.name.text : null;
                if (!name || !ts.isPropertyAssignment(property)) return refuse(`a value for each field of ${struct.said}, written field: value`);
                if (!struct.fields.some(f => f.name === name)) {
                    return refuse(`a field of ${struct.said} (${struct.fields.map(f => f.name).join(", ")}), and it has no ${name}`);
                }
                given.set(name, property.initializer);
            }
            const parts: string[] = [];
            for (const field of struct.fields) {
                const value = given.get(field.name);
                if (!value) return refuse(`a value for every field of ${struct.said}, and ${field.name} has none`);
                const before = this.problems.length;
                const constant = this.constant(value, field.type);
                if (this.problems.length !== before) return null;
                if (constant !== null) parts.push(`${purrWord(field.name)} = ${constant}`);
            }
            return parts.length ? `${struct.name} { ${parts.join(", ")} }` : null;
        }
        case "shared":
            if (ts.isNewExpression(node) && node.expression.getText() === type.name && !node.arguments?.length) return null;
            if (ts.isPropertyAccessExpression(node) && this.classes.shared.enums.has(type.name)
                && node.expression.getText() === type.name) return node.getText();
            return refuse("a shared enum member or new " + type.name + "()");
        case "geoMesh":
            if (ts.isNewExpression(node) && node.getText().replace(/\s+/g, "") === "newGeometry.Mesh()") return null;
            return refuse("new Geometry.Mesh()");
        case "geoBounds":
            if (ts.isNewExpression(node) && node.getText().replace(/\s+/g, "") === "newGeometry.Bounds()") return null;
            return refuse("new Geometry.Bounds()");
        case "navMesh":
            if (ts.isNewExpression(node) && node.getText().replace(/\s+/g, "") === "newNavigation.NavMesh()") return null;
            return refuse("new Navigation.NavMesh()");
        case "audience": {
            const text = node.getText().replace(/\s+/g, "");
            if (text === "Audience.none") return null;
            if (text === "Audience.all") return "Audience.All";
            return refuse("Audience.none or Audience.all");
        }
        case "visibilityGroup": {
            const text = node.getText().replace(/\s+/g, "");
            if (text === "VisibilityGroup.none") return null;
            return refuse("VisibilityGroup.none");
        }
        case "linkSettings": {
            const given = new Map<string, ts.Expression>();
            if (!this.classes.constantOptions(node, given)) return refuse("a link's settings with literal values, like { endPoint: new Vec3(0, 0, 3) }");
            const fields: string[] = [];
            let area = 0, cost: string | undefined;
            for (const [name, expr] of given) {
                if (!LINK_PART.options.includes(name)) return refuse(`a setting of a link (${LINK_PART.options.join(", ")}), and it has no ${name}`);
                const { type: of, field, opposite } = LINK_PART.members[name]!, before = this.problems.length;
                const constant = this.constant(expr, of);
                if (this.problems.length !== before) return null;
                if (field) fields.push(`${field.replace("info.", "")} = ${opposite ? constant === null ? "true" : "false" : constant ?? zeroOf(of)}`);
                else if (name === "area") area = Number(constant ?? 0);
                else if (!constant?.startsWith("-")) cost = constant ?? "0.0";
            }
            if (area < 0 || area > 31) return refuse("an area from 0 to 31");
            return linkInfo(fields, area, cost);
        }
        case "navPathStatus": case "navAvoidance": case "navObstacleShape": case "behaviorStatus": {
            const own = OWN_ENUMS[type.k], [on, name = ""] = node.getText().replace(/\s+/g, "").replace(/^Navigation\./, "").split(".");
            if (on !== own.said || !Object.hasOwn(own.names, name)) return refuse(`${own.said}.${ownEnumNames(own)}`);
            return name === Object.keys(own.names)[0] ? null : `${own.purr}.${own.names[name]}`;
        }
        default:
            return refuse("a literal value");
        }
    }

    private compileOf(v: Variant): Compile {
        return { view: v.view, form: v.form === "base" ? "base" : "function" };
    }

    private code(method: SimMethod, out: Out, problems: Problem[] = this.problems, as?: Compile, writing = true, called?: Variant[]): Code {
        const context: Context = {
            checker: this.checker, classes: this.classes, tree: this.tree, helpers: this.helpers, sharing: this.sharing,
            shownIndex: this.shownIndex, support: this.support, customSupport: this.customSupport,
            started: plain => this.started(plain, this.startsOf(plain)) ?? `${plain.struct.name} { }`,
            starts: plain => this.startLines(plain),
            make: plain => {
                const purr = this.classes.functions.of(`${plain.cls.name}_constructor`, `new ${plain.cls.name}`), by = maker(plain)!;
                called?.push(this.tree.variant(by.maker!, by.cls, "function"));
                if (writing && !this.written.has(purr)) this.pending.push({ key: purr, making: plain });
                return purr;
            },
            usePicked: picked => {
                called?.push(...picked.cases.map(c => c.variant));
                const key = `${picked.method.purr}|${picked.cases.map(c => `${c.variant.purr}:${c.kinds.join(",")}`).join("|")}`;
                let known = this.picking.get(key);
                if (!known) {
                    this.picking.set(key, known = { key: this.classes.functions.of(`${picked.method.purr}_any`, `any ${key}`), picked }); // (Another set of classes, or a method of theirs, may have the name)
                }
                if (writing && !this.written.has(known.key)) this.pending.push(known);
                return known.key;
            },
            use: v => {
                called?.push(v);
                if (writing && !this.written.has(v.key)) this.pending.push(v);
            },
            useAny: d => {
                called?.push(...d.cases.map(c => c.variant));
                if (writing && !this.written.has(d.key)) this.pending.push(d);
            },
        };
        return new Code(context, method, out, problems, as);
    }

    /**
     * Each entry's systems by name, for @after and @before, which name the entry: its regions', and those of each
     * override of it under its class (after Unit.prototype.tick is after every unit's tick).
     */
    private planSystems(): void {
        for (const cls of this.classes.all) {
            for (const m of cls.methods) {
                if ((m.kind !== "simulate" && m.kind !== "on") || m.isStatic) continue;
                const names: string[] = [];
                for (const under of this.tree.subtree(cls)) {
                    const own = under.methods.find(x => x.name === m.name && !x.isStatic);
                    if (own) names.push(...this.tree.regions(own).filter(r => r.written).map(r => r.purr));
                }
                this.systemsOf.set(m.purr, names);
            }
        }
    }

    /** The systems `@after`/`@before` names name, each entry's as its regions' and its overrides', but `self`. */
    private ordered(names: readonly string[], self: string): string[] {
        return [...new Set(names.flatMap(n => this.systemsOf.get(n) ?? [n]))].filter(n => n !== self);
    }

    /** The views and compound entity parts the code reaches of what's written. */
    private keepShown(code: Code): void {
        for (const shown of code.shown) if (!this.shown.some(s => s.event === shown.event)) this.shown.push(shown);
        for (const ent of code.needs.attachParts) this.attachParts.add(ent);
    }

    /** A function: a method of no mark compiled for a set of classes, or an entry as one, for `super`. */
    private function(variant: Variant): void {
        if (this.written.has(variant.key)) return;
        this.written.add(variant.key);
        const method = variant.method;
        if (method.signature || this.helpers.side(method) === "page") return; // Said where it's declared, or where it's called
        const body = new Out();
        const code = this.code(method, body, this.problems, this.compileOf(variant));
        if (!code.body(1)) return;
        this.keepShown(code);
        const needs = code.needs;
        const cls = method.owner;
        const out = this.out;
        const name = (n: string) => code.purrName(n);
        const params: string[] = [], own: string[] = [];
        if (cls.kind === "plain" && !method.isStatic && !method.makes) {
            params.push(`${method.inits || this.helpers.changesOwn(method.node) ? "mut " : ""}${this.classes.structs.get(cls.node)!.name} purrMe`);
        }
        for (const p of method.params) {
            // A component of the entity's, which super.drive(body) hands on: one that is a part goes as its own entity
            if (!p.component) params.push(`${purrType(p.type)} ${name(p.name)}`);
            else if (p.part) params.push(`${p.type.k === "physicsComp" ? `Entity<${purrType(p.type)}>` : purrType(p.type)} ${name(p.name)}`);
            else if (needs.paramAccess.get(p.name)) own.push(`${needs.paramAccess.get(p.name) === 2 ? "mut " : ""}${asked(p)} ${name(p.name)}`);
        }
        if (method.sender) params.push(`PlayerID ${name(method.sender.name)}`);
        out.blank();
        if (method.kind === "command") {
            out.line(0, `/// ${cls.name}.${method.name}, run for ${variant.view.name}`, method.node.name);
        } else if (variant.form === "base") {
            out.line(0, `/// ${cls.name}.${method.name} as a function, for super.${method.name}() in an override` +
                (variant.view === cls ? "" : `, run for ${variant.view.name}`), method.node.name);
        } else if (variant.view !== cls) {
            out.line(0, `/// ${cls.name}.${method.name}, run for ${variant.view.name}: its calls on this run ` +
                `${variant.view.name}'s overrides`, method.node.name);
        } else {
            out.doc(0, method.doc, method.node);
        }
        const at = method.makes || method.inits ? method.node : method.node.name;
        out.name(variant.purr, `${cls.name}.${method.name}`, at);
        out.line(0, `${method.isAsync ? "async " : ""}${purrType(method.returns)} ${variant.purr}(${params.join(", ")})${needs.clause(cls, own)}`, at);
        out.line(0, "{", null);
        if (method.makes) {
            const plain = method.makes.plain!, { kept } = plain;
            out.line(1, `mut ${method.makes.name} purrMe = ${this.started(plain, this.startsOf(plain)) ?? `${method.makes.name} { }`};`, at);
            for (const p of method.params) if (kept.has(p.name)) out.line(1, `purrMe.${purrWord(p.name)} = ${name(p.name)};`, p.node);
        }
        out.append(body);
        if (method.makes) out.line(1, "return purrMe;", at);
        out.line(0, "}", null);
    }

    /** The starts of a plain class's own fields as lines that set them. */
    private startLines(plain: SimPlain): { code: string; at: ts.Node }[] {
        const lines: { code: string; at: ts.Node }[] = [];
        for (const [name, start] of plain.starts) {
            const field = plain.struct.fields.find(f => f.name === name);
            if (field) lines.push({ code: `purrMe.${purrWord(name)} = ${this.constant(start, field.type) ?? zeroOf(field.type)};`, at: start });
        }
        return lines;
    }

    /**
     * What `new Hunt(prey)` is for a class of a family with a constructor, its own or one above it: a value of the class,
     * its fields as they start, which the constructor is run on. JavaScript starts a class's fields once the constructor
     * above it has run, so those of the classes under the first with one are set after.
     */
    private makingFunction({ key, making: plain }: Making): void {
        this.written.add(key);
        const { struct } = plain, by = maker(plain)!, { cls } = plain, method = by.maker!;
        let first = by; // The topmost with a constructor
        for (let at = maker(by.above); at; at = maker(at.above)) first = at;
        const run = this.tree.variant(method, by.cls, "function");
        if (!this.written.has(run.key)) this.pending.push(run);
        const at = by === plain ? method.node : cls.node.name!, out = this.out;
        const params = method.params.map(p => ({ type: purrType(p.type), name: purrLocal(p.name, this.classes.all) }));
        out.blank();
        out.doc(0, cls.doc, cls.node);
        out.name(key, `${cls.name}.constructor`, at);
        out.line(0, `${struct.name} ${key}(${params.map(p => `${p.type} ${p.name}`).join(", ")})`, at);
        out.line(0, "{", null);
        out.line(1, `mut ${struct.name} purrMe = ${this.started(plain, this.startsOf(plain, first))};`, at);
        out.line(1, `${run.purr}(${["purrMe", ...params.map(p => p.name)].join(", ")});`, at);
        const under: SimPlain[] = [];
        for (let up = plain; up !== by; up = up.above!) under.unshift(up);
        for (const up of under) for (const line of this.startLines(up)) out.line(1, line.code, line.at);
        out.line(1, "return purrMe;", at);
        out.line(0, "}", null);
    }

    /** A call of a family's method: the body of the class the value is of, and none for null. */
    private pickedFunction({ key, picked }: Picking): void {
        this.written.add(key);
        const { struct, method, changes, cases } = picked, { tag } = struct.family!, out = this.out, origin = method.node.name;
        for (const c of cases) if (!this.written.has(c.variant.key)) this.pending.push(c.variant);
        const params = method.params.map(p => ({ type: purrType(p.type), name: purrLocal(p.name, this.classes.all) }));
        const gives = method.returns.k !== "void";
        out.blank();
        out.line(0, `/// ${method.owner.name}.${method.name}: the body of the class it's of`, origin);
        out.name(key, `${method.owner.name}.${method.name}`, origin);
        out.line(0, `${purrType(method.returns)} ${key}(${[`${changes ? "mut " : ""}${struct.name} purrMe`, ...params.map(p => `${p.type} ${p.name}`)].join(", ")})`, origin);
        out.line(0, "{", null);
        cases.forEach((c, i) => {
            const body = c.variant.method, tests = c.kinds.map(k => `purrMe.${tag} == ${k}`).join(" || ");
            const call = `${c.variant.purr}(${["purrMe", ...params.slice(0, body.params.length).map(p => p.name)].join(", ")})`;
            out.line(1, `${i && !gives ? "else " : ""}if (${tests}) ${gives ? "return " : body.returns.k === "void" ? "" : "_ = "}${call};`, body.node.name);
        });
        if (gives) out.line(1, `return ${zeroOf(method.returns)};`, origin);
        out.line(0, "}", null);
    }

    /**
     * A `@worker`: a worker another program starts, which the page's binding does
     * with the values its call is given. Its body is simulated code that has only its parameters.
     */
    private worker(method: SimMethod): void {
        const body = new Out();
        const called: Variant[] = [];
        const code = this.code(method, body, this.problems, { view: method.owner, form: "function" }, true, called);
        const ok = code.body(1);
        this.workerReach(method, called);
        if (!ok) return;
        const out = this.out;
        out.blank();
        out.doc(0, method.doc, method.node);
        const native = method.kind === "native";
        out.name(method.purr, `${method.owner.name}.${method.name}`, method.node.name);
        out.line(0, native ? "[Native]" : "[Embed]", method.node.name);
        out.line(0, `${native ? "" : "local worker "}${purrType(method.returns)} ${method.purr}(` +
            method.params.map(p => `${native && p.type.k === "list" ? "mut " : ""}${purrType(p.type)} ${code.purrName(p.name)}`).join(", ") + ")", method.node.name);
        out.line(0, "{", null);
        out.append(body);
        out.line(0, "}", null);
    }

    /**
     * What a worker calls is held to the worker's rules, at its own lines: each method it reaches is lowered once more
     * as a worker's, for what that says alone (its other problems are said where it is written).
     */
    private workerReach(worker: SimMethod, called: Variant[]): void {
        for (let next = called.shift(); next; next = called.shift()) {
            if (this.workerChecked.has(next.key)) continue;
            this.workerChecked.add(next.key);
            const problems: Problem[] = [];
            this.code(next.method, new Out(), problems, { ...this.compileOf(next), worker }, false, called).body(1);
            for (const p of problems) if (p.code === "PTS0013") this.problems.push(p);
        }
    }

    /** A call whose classes run other bodies: which function runs, by the entity's class, deepest first (purrc writes the tests). */
    private anyFunction(dispatch: Dispatch): void {
        this.written.add(dispatch.key);
        const method = this.tree.method(dispatch.name, dispatch.on)!;
        const origin = method.node.name;
        const out = this.out;
        const params = method.params.filter(p => !p.component || p.part).map(p => `${p.component && p.type.k === "physicsComp"
            ? `Entity<${purrType(p.type)}>` : purrType(p.type)} ${purrLocal(p.name, this.classes.all)}`);
        if (method.sender) params.push(`PlayerID ${purrLocal(method.sender.name, this.classes.all)}`);
        for (const c of dispatch.cases) if (!this.written.has(c.variant.key)) this.pending.push(c.variant);
        const returns = purrType(method.returns);
        out.blank();
        out.line(0, `/// ${dispatch.on.name}.${dispatch.name}: the body that runs for the entity's class`, origin);
        out.name(dispatch.purr, `${dispatch.on.name}.${dispatch.name}`, origin);
        out.line(0, `${!method.isAsync ? returns : method.returns.k === "void" ? "Task" : `Task<${returns}>`} ${dispatch.purr}(${params.join(", ")}) ` +
            `given (Entity<${dispatch.on.name}> purrTarget) = ` +
            dispatch.cases.map((c, i) => `${i === dispatch.cases.length - 1 ? "" : `${c.cls.name}: `}${c.variant.purr}`).join(", ") + ";", origin);
    }

    /**
     * A command, an event's handler or a tick's system: for an entry a class under overrides, or whose calls on `this`
     * resolve otherwise for classes under it, one region's (`region`), with those it isn't for left out.
     */
    private entry(method: SimMethod, region: Region | null): void {
        if (method.kind === "command" && !method.isStatic) {
            const picked = this.tree.dispatch(method.owner, method.name, "base");
            if ("any" in picked) return this.commandByClass(method, picked.any);
        }
        const body = new Out();
        const code = this.code(method, body, this.problems, { view: region?.root ?? method.owner, form: "entry" });
        if (!code.body(1)) return;
        this.keepShown(code);
        const needs = code.needs;
        const cls = method.owner;
        const out = this.out;
        const params: string[] = [];
        const name = (n: string) => code.purrName(n);
        for (const p of method.params) if (p.type.k === "input") params.push(`${purrType(p.type)} ${name(p.name)}`);
        const each = heardByEach(method);
        if (method.eventChunk && !each) {
            const chunkParam = method.params.find(p => p.type.k === "chunk");
            params.push(chunkParam ? `Chunks.Chunk ${name(chunkParam.name)}` : "with Chunks.Chunk");
        } else if (!method.isStatic) {
            if (!needs.self) params.push(`with ${cls.name}`);
            params.push(...needs.entitys(cls));
        } else if (method.event === "Started") {
            params.push("with Main");
        }
        // Sibling / ECS component parameters (`body: Physics3D.Body`, `crate: CrateState`, etc.)
        for (const p of method.params) {
            if (!p.component) continue;
            const compType = asked(p);
            const access = needs.paramAccess.get(p.name) ?? 0;
            if (access === 2) params.push(`mut ${compType} ${name(p.name)}`);
            else if (access === 1) params.push(`${compType} ${name(p.name)}`);
            else params.push(`with ${compType}`);
        }
        params.push(...needs.match());
        if (region) {
            // The classes it runs for: its region's, not those under it that run another body
            if (region.root !== cls && !needs.components.has(region.root)) params.push(`with ${region.root.name}`);
            for (const w of region.without) params.push(`without ${w.name}`);
        }
        const purr = region?.purr ?? method.purr;
        out.name(purr, `${method.owner.name}.${method.name}`, method.node.name);
        out.blank();
        out.doc(0, method.doc, method.node);
        const after = this.ordered(method.after, purr), before = this.ordered(method.before, purr);
        const order = [...after.length ? [`After(${after.join(", ")})`] : [],
                       ...before.length ? [`Before(${before.join(", ")})`] : []];
        if (each && method.isAsync) {
            this.problems.push(problemAt("PTS0004", method.node.name,
                "A match event cannot await between entities. Send each entity its own event."));
            return;
        }
        if (each) order.unshift("Each");
        // Which side of the physics and the animators' steps it's on, by what it does, is purrc's to say
        if (method.kind === "simulate") order.unshift(method.tick ? `Tick(${method.tick})` : "Tick");
        if (method.secret) order.push("Secret");
        if (order.length) out.line(0, `[${order.join(", ")}]`, method.node.name);
        if (method.kind === "simulate") {
            out.line(0, `system ${purr}(${params.join(", ")})`, method.node.name);
        } else if (method.kind === "on") {
            const event = method.event === "Started" ? "EarlySpawned"
                : method.eventChunk && each ? method.event!.replace("Chunks.", "Chunks.Chunk") : `${method.eventPhysics ? PACKAGE : ""}${method.event!}`;
            if (method.changedField) {
                out.line(0, `${method.isAsync ? "async " : ""}event(${event} purrChange) ${purr}(${params.join(", ")})`,
                         method.node.name);
            } else {
                const param = method.params.find(p => p.type.k === "event");
                const heard = method.eventChunk && each ? " purrHeard" : param ? ` ${name(param.name)}` : "";
                out.line(0, `${method.isAsync ? "async " : ""}event(${event}${heard}) ${purr}(${params.join(", ")})`,
                         method.node.name);
            }
        } else {
            const values = method.params.filter(p => !p.component).map(p => `${purrType(p.type)} ${name(p.name)}`);
            if (method.withOwnership) params.push("with ownership");
            if (method.sender) params.push(`PlayerID ${name(method.sender.name)}`);
            out.line(0, `${method.dev ? "dev " : ""}command(${values.join(", ")}) ${purr}(${params.join(", ")})`, method.node.name);
        }
        out.line(0, "{", null);
        out.append(body);
        out.line(0, "}", null);
    }

    /** A command whose code runs otherwise for classes under its own, which override what it calls: the function of the entity's class. */
    private commandByClass(method: SimMethod, any: Dispatch): void {
        this.pending.push(any);
        const out = this.out;
        const name = (n: string) => purrLocal(n, this.classes.all);
        const values = method.params.filter(p => !p.component);
        const params = [`with ${method.owner.name}`,
            ...method.params.filter(p => p.component).map(p => p.part ? `${asked(p)} ${name(p.name)}` : `with ${asked(p)}`),
            ...method.withOwnership ? ["with ownership"] : [], ...method.sender ? [`PlayerID ${name(method.sender.name)}`] : []];
        const args = method.params.filter(p => !p.component || p.part).map(p => p.component ? `${name(p.name)}.of` : name(p.name));
        if (method.sender) args.push(name(method.sender.name));
        out.name(method.purr, `${method.owner.name}.${method.name}`, method.node.name);
        out.blank();
        out.doc(0, method.doc, method.node);
        if (method.secret) out.line(0, "[Secret]", method.node.name);
        out.line(0, `${method.dev ? "dev " : ""}command(${values.map(p => `${purrType(p.type)} ${name(p.name)}`).join(", ")}) ` +
            `${method.purr}(${params.join(", ")})`, method.node.name);
        out.line(0, "{", null);
        out.line(1, `${any.purr}(${args.join(", ")});`, method.node.name);
        out.line(0, "}", null);
    }

    /**
     * Each behavior tree run in the match: `<Class>_<name>_Run`, a `tree` statement over the class's hidden field. One more
     * for each class under it whose steps are other bodies: `<Class>_<name>_Run_<Under>`.
     */
    private writeForms(): void {
        const out = this.out;
        for (const cls of this.classes.all) {
            const given = `given (mut ${cls.name} purrSelf, Time purrTime)`;
            for (const { bt, of, run } of cls.behaviorTrees.flatMap(bt => [...bt.runs].map(([of, run]) => ({ bt, of, run })))) {
                const call = (m: SimMethod) => `${this.tree.step(m, of).purr}()`;
                const origin = bt.node.name;
                out.blank();
                out.name(run, `${cls.name}.${bt.name}.run`, origin);
                out.line(0, `BehaviorTrees.Status ${run}() ${given}`, origin);
                out.line(0, "{", null);
                out.line(1, `tree (purrSelf.${bt.place}, purrTime.tick)`, origin);
                out.line(1, "{", null);
                const write = (depth: number, n: SimTreeNode): void => {
                    if (n.leaf || n.head.startsWith("Wait")) {
                        out.line(depth, `${n.leaf ? call(n.leaf) : n.head};`, n.node);
                        return;
                    }
                    out.line(depth, n.head, n.node);
                    out.line(depth, "{", null);
                    for (const child of n.children) write(depth + 1, child);
                    out.line(depth, "}", null);
                };
                write(2, bt.root);
                out.line(1, "}", null);
                out.line(1, `return purrSelf.${bt.place}.last;`, origin);
                out.line(0, "}", null);
            }
        }
    }

    /** The member of a wheel, an agent, an obstacle or a link that `expr` is or is in (`car.frontLeft.steerAngle`, `wheel.suspensionSpring.spring`). */
    private partMemberIn(expr: ts.Expression): { name: string; of: "wheel" | NavKind } | null {
        if (this.classes.physics !== 3 && !this.classes.usesNav.size) return null;
        for (let at = expr; ts.isPropertyAccessExpression(at); at = at.expression) {
            const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(at.expression));
            const own = ownName(this.checker, type.getSymbol());
            if (own === "Physics3D.WheelCollider") return { name: at.name.text, of: "wheel" };
            const nav = navNamed(own);
            if (nav) return { name: at.name.text, of: nav };
        }
        return null;
    }

    /** A view, or a method that hears an event here, is the page's: it reads the match, and doesn't set it. */
    private checkView(method: Pick<SimMethod, "owner" | "params" | "name" | "node" | "eventOf">): void {
        const cls = method.owner;
        const visit = (node: ts.Node): void => {
            if (ts.isPropertyAccessExpression(node) || ts.isElementAccessExpression(node)) {
                const key = ts.isPropertyAccessExpression(node) ? node.name.text
                    : ts.isStringLiteralLike(node.argumentExpression) ? node.argumentExpression.text : undefined;
                if (key && MATCH_CLOCKS.has(key)
                    && ownName(this.checker, this.checker.getSymbolAtLocation(node.expression)) === "Match") {
                    const fix = method.eventOf ? "include it in the event when you send it" : "store it in a simulated field";
                    this.problems.push(problemAt("PTS0007", node,
                        `Match.${key} only works in simulated code. Use it in @simulate. To show its value, ${fix}.`));
                }
            }
            const write = ts.isBinaryExpression(node) && node.operatorToken.kind >= ts.SyntaxKind.FirstAssignment
                && node.operatorToken.kind <= ts.SyntaxKind.LastAssignment ? node.left
                : (ts.isPrefixUnaryExpression(node) || ts.isPostfixUnaryExpression(node))
                    && (node.operator === ts.SyntaxKind.PlusPlusToken || node.operator === ts.SyntaxKind.MinusMinusToken)
                    ? node.operand : undefined;
            const expr = write ?? (ts.isCallExpression(node) ? node.expression : undefined);
            const plain = ts.isCallExpression(node) && ts.isPropertyAccessExpression(node.expression) ? this.classes.plainMethod(node.expression.name) : undefined;
            const kept = plain && !plain.isStatic && this.classes.plainCallChanges(((node as ts.CallExpression).expression as ts.PropertyAccessExpression).name) && this.helpers.matchField((node as ts.CallExpression & { expression: ts.PropertyAccessExpression }).expression.expression);
            if (kept) {
                this.problems.push(problemAt("PTS0007", node, `Call ${plain.name} in @simulate: it changes ${kept}, which is the match's.`));
                node.forEachChild(visit);
                return;
            }
            const part = expr && this.partMemberIn(expr);
            if (part) {
                // Reached from a parameter, an object of the page's or a variable: a wheel, an agent, an obstacle or a link is the match's wherever it is
                if (write) {
                    this.problems.push(problemAt("PTS0009", node,
                        `${part.name} is read-only here. Change it in @simulate or store a @local value.`));
                } else if (part.of === "wheel" ? WHEEL_CHANGES.has(part.name) : Object.hasOwn(NAV_PARTS[part.of].methods, part.name)) {
                    this.problems.push(problemAt("PTS0007", node, `Call ${part.name} in @simulate: it changes the ${part.of}, which is the match's.`));
                }
            } else if (expr && ts.isPropertyAccessExpression(expr)) {
                let access = expr;
                while (ts.isPropertyAccessExpression(access.expression)) access = access.expression;
                const base = access.expression;
                const param = method.params.find(p => p.component && ts.isIdentifier(base) && p.name === base.text);
                const owner = base.kind === ts.SyntaxKind.ThisKeyword ? cls : param?.type.k === "entity" ? param.type.of : null;
                const field = access.name.text;
                if (write && (owner ? this.tree.field(field, owner) || ["position", "rotation", "localPosition", "localRotation", "localScale"].includes(field) : param)) {
                    this.problems.push(problemAt("PTS0009", node,
                        `${field} is read-only here. Change it in @simulate or store a @local value.`));
                }
                if (!write && owner) {
                    const called = this.tree.method(field, owner);
                    if ((called && !["view", "local", "viewCall", "command", "worker", "native", "helper"].includes(called.kind))
                        || ["giveOwnership", "removeOwnership", "snap"].includes(field)) {
                        this.problems.push(problemAt("PTS0007", node, `Call ${field} in @simulate. Read its result in ${method.name}.`));
                    }
                }
            }
            node.forEachChild(visit);
        };
        if (method.node.body) visit(method.node.body);
    }
}

/** The files of the plain classes with methods that values of `types` are or hold. */
function plainFiles(types: readonly PType[]): string[] {
    const files = new Set<string>(), seen = new Set<SimStruct>();
    const visit = (type: PType): void => {
        if (type.k === "list" || type.k === "set") visit(type.of);
        else if (type.k === "map") visit(type.value);
        else if (type.k === "struct" && !seen.has(type.of)) {
            seen.add(type.of);
            // (of a family, each class: what the page reads is one of them, whose file nothing there may name)
            const { family, plain } = type.of;
            for (const { cls } of family ? [plain!, ...family.kinds] : plain ? [plain] : []) {
                if (family ? ts.isClassDeclaration(cls.node) : cls.node.members.some(m => ts.isMethodDeclaration(m) || ts.isGetAccessor(m))) files.add(cls.file.fileName);
            }
            for (const field of type.of.fields) visit(field.type);
        }
    };
    types.forEach(visit);
    return [...files];
}

/** What the bundle keeps of a class: its views, the helpers a view may call and @local fields; the rest is the match's. */
function bindingOf(cls: SimClass, all: readonly SimClass[], shown: readonly Shown[], classes: Classes, helpers: Helpers): Binding {
    const file = cls.file;
    const blank: { start: number; end: number }[] = [];
    const whole = (node: ts.Node) => blank.push({ start: node.getStart(file), end: node.end });
    const components = (m: SimMethod): Asked[] => m.params.filter(p => p.component).map(p => {
        const of = p.type.k === "physicsComp" ? `Box${p.type.dim}D.${p.type.purr}` : p.type.k === "wheel" ? WHEEL_COMPONENT : asked(p);
        return p.part ? { part: p.part, of } : of;
    });
    const withViews = new Set(shown.map(s => s.in.node));
    for (const member of cls.node.members) {
        const decorators = ts.canHaveDecorators(member) ? ts.getDecorators(member) ?? [] : [];
        const name = member.name && ts.isIdentifier(member.name) ? member.name.text : "";
        if (cls.nativeOnly && !cls.methods.some(m => m.node === member && (m.kind === "native" || m.kind === "worker"))) continue;
        if (cls.kind === "input") { // The page makes one for sim.setInput: its fields stay, and its sample is the match's
            if (ts.isPropertyDeclaration(member)) decorators.forEach(whole);
            else whole(member);
        } else if (ts.isPropertyDeclaration(member)) {
            const isStaticSim = cls.statics.some(f => f.name === name);
            if (cls.locals.includes(name) || isStaticSim) decorators.forEach(whole);
            else whole(member);
        } else if (ts.isMethodDeclaration(member)) {
            if (classes.localCommands.has(member)) continue;
            const method = cls.methods.find(m => m.node === member);
            if (method?.kind === "view" || method?.kind === "local" || method?.kind === "viewCall") decorators.forEach(whole);
            // (a helper that changes nothing of the match is the page's to call too)
            else if (method?.kind === "helper" && helpers.kept(method)) continue;
            else if (!withViews.has(member)) whole(member); // One with Views is made into the Views' methods
        }
    }
    return {
        name: cls.name,
        kind: cls.kind,
        locals: [],
        end: cls.node.end,
        blank,
        fields: Object.fromEntries(cls.fields.map(f => [f.name, schemaName(f.purr)])),
        staticFields: Object.fromEntries(cls.statics.map(f => [f.name, schemaName(f.purr)])),
        commands: cls.methods.filter(m => m.kind === "command").map(m => ({
            name: m.name, purr: m.purr, ...(m.dev ? { dev: true } : {}),
            values: Object.fromEntries(m.params.filter(p => !p.component).map(p => [p.name, schemaName(purrLocal(p.name, all))])),
        })),
        // Its own views and those above it: an object of the class runs each, an override in its place
        views: [...new Set([cls, ...ancestors(cls)].flatMap(c => c.methods.filter(m => m.kind === "view" && !m.isStatic).map(m => m.name)))],
        staticViews: cls.methods.filter(m => m.kind === "view" && m.isStatic).map(m => ({
            method: m.name, components: components(m), ...(m.isAsync ? { waits: true as const } : {}),
        })),
        waits: cls.methods.filter(m => m.kind === "view" && !m.isStatic && m.isAsync).map(m => m.name),
        ...(cls.nativeOnly ? { nativeOnly: true } : {}),
        natives: cls.methods.filter(m => m.kind === "native").map(m => ({
            method: m.name, name: m.purr, args: m.params.map(p => purrType(p.type)), result: purrType(m.returns)
        })),
        workers: cls.methods.filter(m => m.kind === "worker").map(m => ({
            method: m.name, worker: m.purr, values: Object.fromEntries(m.params.map(p => [p.name, schemaName(purrLocal(p.name, all))])),
            ...(m.priority === "urgent" || m.priority === "background" ? { priority: m.priority } : {}),
        })),
        heard: cls.methods.filter(m => m.kind === "local").map(m => ({
            event: m.event!, method: m.name, isStatic: m.isStatic, verified: m.verified,
            ...(m.params.some(p => p.component) ? { components: components(m), eventParam: m.params.some(p => p.type.k === "event") } : {}),
            ...(m.changedField ? { changedParams: m.changedField.paramCount } : {}),
        })),
        shown: shown.map(s => ({
            event: s.event, method: s.method, isStatic: s.in.isStatic, verified: s.verified,
            in: { start: s.in.node.getStart(file), end: s.in.node.end },
            arrow: { start: s.arrow.getStart(file), end: s.arrow.end },
            reads: s.reads,
        })),
        // Its own @viewCall methods (one a class under it overrides is still this class's: the object's is played)
        called: cls.methods.filter(m => m.kind === "viewCall" && viewCallRoot(m) === m).map(m => ({
            event: viewCallEvent(m).event, method: m.name, isStatic: m.isStatic, verified: m.verified, args: m.params.length,
        })),
    };
}

function entityBindingOf(ent: SimEntity): Binding {
    const slots = ent.slots.map(s => s.kind === "simulated"
        ? { key: s.key, kind: "simulated" as const, simulated: s.cls.name }
        : s.kind === "animator"
            ? { key: s.key, kind: "component" as const, componentName: "Animator.Animated" }
        : isNavSlot(s)
            ? { key: s.key, kind: "component" as const, componentName: NAV_PARTS[s.kind].component }
            : {
                key: s.key, kind: "component" as const, componentName: s.part && s.tsName === "TilemapCollider" ? s.purr : s.schemaName, ...(s.part ? { part: s.part.kept } : {}),
            });
    const entityViews = ent.slots
        .filter((s): s is Extract<typeof s, { kind: "simulated" }> => s.kind === "simulated")
        .map(s => ({
            simulated: s.cls.name,
            names: [...new Set([s.cls, ...ancestors(s.cls)].flatMap(c => c.methods.filter(m => m.kind === "view" && !m.isStatic).map(m => m.name)))],
        }))
        .filter(v => v.names.length > 0);
    return {
        name: ent.name,
        kind: "entity",
        end: ent.statement.end,
        blank: [],
        called: [],
        fields: {},
        staticFields: {},
        commands: [],
        views: [], staticViews: [], waits: [], workers: [],
        heard: [],
        shown: [],
        slots,
        entityViews,
    };
}

function ancestors(cls: SimClass): SimClass[] {
    const out: SimClass[] = [];
    for (let at = cls.base; at; at = at.base) out.push(at);
    return out;
}
