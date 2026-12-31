// The packets one player's page sends the others' (Session.sendPacket): each class that extends @purrnet/cheetah's
// MatchPacket, its full name and what its fields hold. They're the page's own, so nothing here reaches the match. The
// bundle gives each class what is read here (PacketBinding), as the page can't see a TypeScript type, nor a class's name
// once it's minified.

import { existsSync, readFileSync } from "node:fs";
import { dirname, join, relative } from "node:path";
import type MagicString from "magic-string";
import ts from "@typescript/typescript6";
import { wasWritten } from "./accessors.js";
import { ownName } from "./classes.js";
import { problemAt, type Problem } from "./model.js";

/**
 * What a field holds, as @purrnet/cheetah's packets.ts reads and writes it: one of its words ("i32", "text", "any"), a
 * word and what it's of (["list", "i32"]), or the fields of an object. Its text is part of the packet's id, so it says
 * nothing but what changes the bytes.
 */
export type PacketShape = string | readonly [string, ...(PacketShape | number)[]] | { readonly [field: string]: PacketShape };

/** A class whose objects a packet's fields hold: `name` in the packet's own file, or `name` of what `from` exports. */
export interface PacketClass {
    readonly name: string;
    readonly from?: string;
    /** `name` is a class of what `from` exports as a whole (`THREE.Vector3`). */
    readonly of?: string;
}

export interface PacketBinding {
    /** Its class's name, with its package's before it when that isn't the game's own. */
    readonly name: string;
    readonly shape: PacketShape;
    /** By the numbers `shape` has of them. */
    readonly classes: readonly PacketClass[];
    /** The `}` that ends the class: what binds it goes before. */
    readonly brace: number;
}

export interface PacketType {
    readonly file: ts.SourceFile;
    /** The class's own name, "" for one with none. */
    readonly name: string;
    readonly end: number;
    /** Undefined for a class that only others extend. */
    readonly packet?: PacketBinding;
}

const HOLDS = "Use numbers, booleans, strings, bytes (Uint8Array), Vec2, Vec3, Quat, PlayerID, entities, enums, and arrays, Maps, " +
    "Sets, objects and classes of those. A field whose name starts with # isn't sent.";
const DEEPEST = 16;
const BASE = "MatchPacket";

const VALUES: Readonly<Record<string, PacketShape>> = {
    f32: "f32", i32: "i32", PlayerID: "player", Sender: "player", Vec2: "vec2", Vec3: "vec3", Quat: "quat", Int3: "int3",
    Entity: "entity", EntityHandle: "entity", EntityInstance: "entity", Simulated: "entity",
};
/** The language's own that a packet takes, and by which of their type arguments. */
const TAKES = new Set(["Uint8Array", "Uint8ClampedArray", "Int8Array", "Uint16Array", "Int16Array", "Uint32Array", "Int32Array",
    "BigUint64Array", "BigInt64Array", "Float32Array", "Float64Array", "ArrayBuffer", "Date"]);
const LISTS: Readonly<Record<string, string>> = { Array: "list", ReadonlyArray: "list", Set: "set", ReadonlySet: "set", Map: "map", ReadonlyMap: "map" };

/** Whether a file may have a packet's class: its text alone, as most have none. */
export const PACKET_TEXT = /\bMatchPacket\b/;

/** Whether `file` has a class of packet, for an editor that asks of one file. */
export function holdsPacket(checker: ts.TypeChecker, file: ts.SourceFile): boolean {
    return packetClasses(checker, file).length > 0;
}

function packetClasses(checker: ts.TypeChecker, file: ts.SourceFile): ts.ClassLikeDeclaration[] {
    const found: ts.ClassLikeDeclaration[] = [];
    if (!/\bextends\b/.test(file.text)) return found;
    const visit = (node: ts.Node): void => {
        if (ts.isClassLike(node)) {
            const base = node.heritageClauses?.find(h => h.token === ts.SyntaxKind.ExtendsKeyword)?.types[0];
            if (base && bases(checker, instanceOf(checker, node)).some(name => name === BASE)) found.push(node);
        }
        ts.forEachChild(node, visit);
    };
    visit(file);
    return found;
}

/** The type of a class's objects. */
function instanceOf(checker: ts.TypeChecker, node: ts.ClassLikeDeclaration): ts.Type {
    const type = checker.getTypeAtLocation(node);
    return ts.isClassExpression(node) ? type.getConstructSignatures()[0]?.getReturnType() ?? type : type;
}

/** The names @purrnet/cheetah has for what a class extends, up to its own first one. */
function bases(checker: ts.TypeChecker, type: ts.Type): string[] {
    const names: string[] = [];
    for (let at: ts.Type | undefined = type, i = 0; at && i < 64; i++) {
        const own = ownName(checker, at.getSymbol());
        if (own) names.push(own);
        const symbol: ts.Symbol | undefined = at.getSymbol();
        if (!symbol || !(symbol.flags & ts.SymbolFlags.Class)) break;
        at = checker.getBaseTypes(((at as ts.TypeReference).target ?? at) as ts.InterfaceType)[0];
    }
    return names;
}

/** Each of the program's classes of packet, but those the match's files have as simulated ones. `root`: the project's folder. */
export function packetsOf(program: ts.Program, root: string, problems: Problem[]): PacketType[] {
    const files = program.getSourceFiles().filter(f => !f.isDeclarationFile && !program.isSourceFileFromExternalLibrary(f));
    if (!files.some(f => PACKET_TEXT.test(f.text))) return [];
    const checker = program.getTypeChecker(), found: PacketType[] = [], named = new Map<string, ts.SourceFile>();
    for (const file of files) {
        for (const node of packetClasses(checker, file)) {
            const own = classNameOf(node), type: PacketType = { file, name: own, end: node.end };
            // One that others extend: its fields are theirs, and it has no objects of its own that say what T is
            if (node.typeParameters?.length || ts.getCombinedModifierFlags(node as ts.Declaration) & ts.ModifierFlags.Abstract) {
                found.push(type);
                continue;
            }
            if (!own) {
                problems.push(problemAt("PTS0001", node, "A class of packet needs a name, as other players' machines know it by that: class VoiceFrame extends MatchPacket { ... }."));
                continue;
            }
            const name = packageOf(file.fileName, root) + within(node) + own;
            const other = named.get(name);
            if (other) {
                problems.push(problemAt("PTS0001", node.name ?? node, `${other === file ? "This file" : relative(root, other.fileName).replace(/\\/g, "/")} has a packet called ${name} too, ` +
                    `and machines know a packet by its name. Rename one of them.`));
                continue;
            }
            named.set(name, file);
            const reader = new Reader(program, checker, file, problems);
            const shape = reader.packet(node);
            if (shape) found.push({ ...type, packet: { name, shape, classes: reader.classes, brace: node.end - 1 } });
        }
    }
    return found;
}

/** A class's name: its own, or that of the variable or the field it is the value of. */
function classNameOf(node: ts.ClassLikeDeclaration): string {
    if (node.name) return node.name.text;
    const { parent } = node;
    return (ts.isVariableDeclaration(parent) || ts.isPropertyDeclaration(parent) || ts.isPropertyAssignment(parent)) && ts.isIdentifier(parent.name) ? parent.name.text : "";
}

/** The namespaces a class is in: "Voice." */
function within(node: ts.Node): string {
    let path = "";
    for (let at = node.parent; at; at = at.parent) if (ts.isModuleDeclaration(at)) path = `${at.name.text}.${path}`;
    return path;
}

/** "voice-chat/" for a file of a package that isn't the game's own, whose names may be another's too. */
function packageOf(file: string, root: string): string {
    const its = manifestOf(dirname(file));
    return !its || its === manifestOf(root) ? "" : `${nameIn(its)}/`;
}

function manifestOf(folder: string): string | null {
    for (;;) {
        const file = join(folder, "package.json");
        if (existsSync(file) && nameIn(file)) return file;
        const up = dirname(folder);
        if (up === folder) return null;
        folder = up;
    }
}

function nameIn(manifest: string): string {
    try {
        const { name } = JSON.parse(readFileSync(manifest, "utf8")) as { name?: unknown };
        return typeof name === "string" ? name : "";
    } catch {
        return "";
    }
}

/** What a field can't be, at the place that says so. */
class Refused extends Error {}

class Reader {
    readonly classes: PacketClass[] = [];
    private readonly numbers = new Map<ts.Symbol, number>();
    /** The objects being read, from the packet in: one that holds its own kind names it by its place (["again", 0]). */
    private readonly open: ts.Type[] = [];

    constructor(private readonly program: ts.Program, private readonly checker: ts.TypeChecker, private readonly file: ts.SourceFile,
                private readonly problems: Problem[]) {}

    packet(node: ts.ClassLikeDeclaration): PacketShape | null {
        const before = this.problems.length;
        const type = instanceOf(this.checker, node), name = classNameOf(node);
        this.at = node.name ?? node;
        this.mayMake(type, name, node.name ?? node);
        const shape = this.fields(type, name, node);
        return this.problems.length > before ? null : shape;
    }

    private refuse(at: ts.Node, message: string): void {
        // (a field of a type of another package's is said where the packet's class names it)
        this.problems.push(problemAt("PTS0001", at.getSourceFile().isDeclarationFile ? this.at : at, message));
    }

    /** The packet's own field that is being read. */
    private at!: ts.Node;

    /** Objects of the class are made as they come: by its constructor when that needs nothing, else without it. */
    private mayMake(type: ts.Type, name: string, at: ts.Node): void {
        const needs = type.getSymbol()?.valueDeclaration;
        let hidden = false, asks: ts.ConstructorDeclaration | undefined;
        for (let node = needs; node && ts.isClassLike(node);) {
            const declared = node.getSourceFile().isDeclarationFile;
            hidden ||= node.members.some(isHidden);
            asks ??= node.members.find((m): m is ts.ConstructorDeclaration => ts.isConstructorDeclaration(m) && (!!m.body || declared));
            const base = node.heritageClauses?.find(h => h.token === ts.SyntaxKind.ExtendsKeyword)?.types[0];
            const symbol = base && this.symbolOf(base.expression);
            node = symbol?.valueDeclaration;
        }
        const first = asks?.parameters.find(p => !p.initializer && !p.questionToken && !p.dotDotDotToken);
        if (!hidden || !first) return;
        this.refuse(first.getSourceFile() === at.getSourceFile() ? first : at, `${name}'s constructor needs ${first.name.getText()}, and a machine that hears it has none to give: ` +
            `its # fields would be missing there. Give ${first.name.getText()} a default value, or make the # fields private ones.`);
    }

    private symbolOf(node: ts.Node): ts.Symbol | undefined {
        const symbol = this.checker.getSymbolAtLocation(node);
        return symbol && symbol.flags & ts.SymbolFlags.Alias ? this.checker.getAliasedSymbol(symbol) : symbol;
    }

    /** An object's fields by their names, in their order. */
    private fields(type: ts.Type, where: string, at: ts.Node): PacketShape {
        const again = this.open.indexOf(type);
        if (again >= 0) return ["again", again];
        this.open.push(type);
        const top = this.open.length === 1;
        const shape: Record<string, PacketShape> = {};
        const members = this.checker.getPropertiesOfType(type).filter(p => isField(p, this.checker))
            .sort((a, b) => a.name < b.name ? -1 : a.name > b.name ? 1 : 0);
        for (const member of members) {
            const its = member.valueDeclaration ?? member.declarations?.[0];
            const name = member.name, place = top ? name : `${where}.${name}`, named = its && ts.getNameOfDeclaration(its);
            const here = named ?? at;
            if (top) this.at = here.getSourceFile() === this.file ? here : at;
            if (name.startsWith("__@")) {
                this.refuse(here, `${where} has a field with no name of its own (${named?.getText() ?? "a symbol"}), which a packet can't hold. Give it a name.`);
                continue;
            }
            const typed = this.checker.getTypeOfSymbolAtLocation(member, at);
            const written = its && "type" in its ? its.type as ts.TypeNode | undefined : undefined;
            const cast = its && "initializer" in its ? its.initializer as ts.Expression | undefined : undefined;
            try {
                // (new Map<PlayerID, i32>() and `0 as i32` say it too)
                shape[name] = this.read(written ?? (cast && (ts.isAsExpression(cast) || ts.isTypeAssertionExpression(cast)) ? cast.type
                    : cast && ts.isNewExpression(cast) ? cast : undefined), typed, here, place);
            } catch (e) {
                if (!(e instanceof Refused)) throw e;
                this.refuse(written && here.getSourceFile() === written.getSourceFile() ? written : here, e.message);
            }
        }
        this.open.pop();
        return shape;
    }

    /** What a value holds. `node`: its type as written, where that's known, for what TypeScript forgets of it (i32 is a number). */
    private read(node: ts.TypeNode | ts.NewExpression | undefined, type: ts.Type, at: ts.Node, where: string): PacketShape {
        const { checker } = this;
        if (this.open.length > DEEPEST) throw new Refused(`${where} is nested more than ${DEEPEST} levels deep, which a packet can't hold.`);
        // A type's parameter as written is whatever the class was given for it
        if (node && ts.isTypeReferenceNode(node) && (this.symbolOf(node.typeName)?.flags ?? 0) & ts.SymbolFlags.TypeParameter) node = undefined;
        while (node && (ts.isParenthesizedTypeNode(node) || ts.isTypeOperatorNode(node) && node.operator === ts.SyntaxKind.ReadonlyKeyword)) node = node.type;
        if (node && ts.isTypeReferenceNode(node)) {
            const symbol = this.symbolOf(node.typeName);
            const own = ownName(checker, symbol);
            if (own !== undefined && own in VALUES && !type.isUnion()) return VALUES[own]!;
            const alias = symbol?.declarations?.find(ts.isTypeAliasDeclaration);
            if (alias && !own && !alias.typeParameters?.length) return this.read(alias.type, type, at, where);
        }
        if (type.flags & (ts.TypeFlags.Any | ts.TypeFlags.Unknown | ts.TypeFlags.NonPrimitive)) return "any";
        const alias = ownName(checker, type.aliasSymbol);
        if (alias !== undefined && alias in VALUES) return VALUES[alias]!;
        if (type.isUnion()) return this.union(node, type, at, where);
        if (type.flags & (ts.TypeFlags.Null | ts.TypeFlags.Undefined | ts.TypeFlags.Void)) return "any";
        if (type.flags & ts.TypeFlags.BooleanLike) return "bool";
        if (type.flags & ts.TypeFlags.StringLike) return "text";
        if (type.flags & ts.TypeFlags.NumberLike) return numbered([type]);
        if (type.flags & ts.TypeFlags.BigIntLike) return "i64";
        if (type.flags & ts.TypeFlags.TypeParameter) return "any";
        if (type.isIntersection()) { // A number or a text of its own kind: number & { readonly unit: "m" }
            const plain = type.types.find(t => t.flags & (ts.TypeFlags.NumberLike | ts.TypeFlags.StringLike | ts.TypeFlags.BigIntLike | ts.TypeFlags.BooleanLike));
            if (plain) return this.read(undefined, plain, at, where);
        }
        if (type.flags & ts.TypeFlags.Object || type.isIntersection()) return this.object(node, type, at, where);
        throw this.cannot(where, `is ${checker.typeToString(type)}`);
    }

    private cannot(where: string, what: string): Refused {
        return new Refused(`${where} ${what}, which a packet can't hold. ${HOLDS}`);
    }

    private union(node: ts.TypeNode | ts.NewExpression | undefined, type: ts.UnionType, at: ts.Node, where: string): PacketShape {
        const isNull = (t: ts.Type) => !!(t.flags & ts.TypeFlags.Null), isUndefined = (t: ts.Type) => !!(t.flags & (ts.TypeFlags.Undefined | ts.TypeFlags.Void));
        const rest = type.types.filter(t => !isNull(t) && !isUndefined(t));
        const written = node && ts.isUnionTypeNode(node) ? node.types.filter(t => t.kind !== ts.SyntaxKind.UndefinedKeyword
            && !(ts.isLiteralTypeNode(t) && t.literal.kind === ts.SyntaxKind.NullKeyword)) : node ? [node] : [];
        let shape = this.oneOf(written.length === 1 ? written[0] : undefined, rest, at, where);
        if (shape === "any") return shape; // It says null and undefined itself
        if (type.types.some(isUndefined)) shape = ["optional", shape];
        // An entity's says it already: one that isn't there is null
        return type.types.some(isNull) && shape !== "entity" && !(Array.isArray(shape) && shape[0] === "entity") ? ["maybe", shape] : shape;
    }

    private oneOf(node: ts.TypeNode | ts.NewExpression | undefined, types: readonly ts.Type[], at: ts.Node, where: string): PacketShape {
        const all = (flags: ts.TypeFlags) => types.length > 0 && types.every(t => t.flags & flags);
        if (types.length === 1) return this.read(node, types[0]!, at, where);
        if (all(ts.TypeFlags.BooleanLike)) return "bool";
        if (all(ts.TypeFlags.NumberLike)) return numbered(types);
        if (all(ts.TypeFlags.StringLiteral)) return ["one", ...types.map(t => (t as ts.StringLiteralType).value).sort()];
        if (all(ts.TypeFlags.StringLike)) return "text";
        if (types.every(t => this.isEntity(t))) return "entity";
        for (const type of types) if (type.flags & ts.TypeFlags.Object) this.plain(type, where);
        return "any"; // A number or a text, one of two kinds of object: each says what it is
    }

    /** What is said as "any" is numbers, texts and plain objects: one of a class would come without it. */
    private plain(type: ts.Type, where: string): void {
        const symbol = type.getSymbol();
        if (type.getCallSignatures().length) throw this.cannot(where, "may be a function");
        if (symbol && symbol.flags & ts.SymbolFlags.Class && !this.isEntity(type) && !((ownName(this.checker, symbol) ?? "") in VALUES)) {
            throw new Refused(`${where} may be ${article(symbol.name)} or something else, and a packet can't say which class it has. ` +
                `Use one class with a field that says which, or a field for each: ${lowered(symbol.name)}: ${symbol.name} | null.`);
        }
    }

    /** One of the match's: a simulated class's object, or a defined entity. */
    private isEntity(type: ts.Type): boolean {
        const own = [type.aliasSymbol, type.getSymbol()].map(s => ownName(this.checker, s) ?? "");
        return own.some(name => VALUES[name] === "entity") || bases(this.checker, type).includes("Simulated")
            || type.isIntersection() && type.types.some(t => this.isEntity(t));
    }

    private object(node: ts.TypeNode | ts.NewExpression | undefined, type: ts.Type, at: ts.Node, where: string): PacketShape {
        const { checker, program } = this;
        const symbol = type.getSymbol(), name = symbol?.name ?? "";
        const own = ownName(checker, symbol);
        if (own !== undefined && own in VALUES) return VALUES[own]!;
        if (type.isIntersection() && this.isEntity(type)) return "entity";
        const args = (type as ts.ObjectType).objectFlags & ts.ObjectFlags.Reference ? checker.getTypeArguments(type as ts.TypeReference) : [];
        const written = (i: number) => node && ts.isArrayTypeNode(node) ? node.elementType : node && (ts.isTypeReferenceNode(node) || ts.isNewExpression(node)) ? node.typeArguments?.[i] : undefined;
        if (checker.isTupleType(type)) {
            const { target } = type as ts.TupleTypeReference;
            if (target.elementFlags.some(f => f !== ts.ElementFlags.Required)) {
                throw this.cannot(where, `is ${checker.typeToString(type)}, whose length isn't one number`);
            }
            const each = node && ts.isTupleTypeNode(node) ? node.elements : [];
            return ["tuple", ...args.map((t, i) => {
                const item = each[i];
                return this.read(item && ts.isNamedTupleMember(item) ? item.type : item, t, at, `${where}[${i}]`);
            })];
        }
        if (symbol?.declarations?.some(d => program.isSourceFileDefaultLibrary(d.getSourceFile()))) {
            const list = LISTS[name];
            if (list) {
                const words = list === "map" ? ["'s keys", "'s values"] : ["'s items"];
                const of = words.map((word, i) => {
                    const item = args[i];
                    if (!item || item.flags & ts.TypeFlags.Never) {
                        throw new Refused(`${where} needs the type of what's in it: ${where.split(".").at(-1)}: ${list === "map" ? "Map<PlayerID, i32> = new Map()" : list === "set" ? "Set<i32> = new Set()" : "i32[] = []"}.`);
                    }
                    return this.read(written(i), item, at, where + word);
                });
                return [list, ...of];
            }
            if (TAKES.has(name)) return name;
            if (name === "Object") return "any";
            if (name !== "__type") throw this.cannot(where, `is ${article(checker.typeToString(type))}`);
        }
        if (type.getCallSignatures().length || type.getConstructSignatures().length) {
            throw this.cannot(where, "is a function");
        }
        if (symbol && symbol.flags & ts.SymbolFlags.Class) return this.ofClass(type, symbol, at, where);
        const method = checker.getPropertiesOfType(type).find(p => p.flags & ts.SymbolFlags.Method);
        if (method) throw this.cannot(where, `has a method, ${method.name}()`);
        const index = checker.getIndexInfosOfType(type);
        if (index.length && checker.getPropertiesOfType(type).length === 0) {
            return ["record", this.read(node && ts.isTypeReferenceNode(node) ? node.typeArguments?.[1] : undefined, index[0]!.type, at, `${where}'s values`)];
        }
        if (index.length) throw this.cannot(where, `is ${checker.typeToString(type)}, with names of its own and any others`);
        const shape = this.fields(type, where, at);
        return typeof shape === "object" && Object.keys(shape).length === 0 ? "any" : shape;
    }

    private ofClass(type: ts.Type, symbol: ts.Symbol, at: ts.Node, where: string): PacketShape {
        const its = bases(this.checker, type);
        if (its.includes("Simulated")) return ["entity", symbol.name];
        const node = symbol.valueDeclaration as ts.ClassLikeDeclaration;
        if (ts.getCombinedModifierFlags(node as ts.Declaration) & ts.ModifierFlags.Abstract) {
            throw new Refused(`${where} is ${article(symbol.name)}, an abstract class, and a packet can't say which class of it came. ` +
                "Name the class itself, or use one class with a field that says which.");
        }
        this.mayMake(type, symbol.name, at);
        let number = this.numbers.get(symbol);
        if (number === undefined) {
            const named = this.reached(symbol);
            if (!named) {
                throw new Refused(`${where} is ${article(symbol.name)}, and the page makes one as the packet comes. Export ${symbol.name} from its file, or import it here.`);
            }
            number = this.classes.push(named) - 1;
            this.numbers.set(symbol, number);
        }
        const shape = this.fields(type, where, at);
        // One inside itself is made as the one around it is
        return Array.isArray(shape) ? shape as PacketShape : ["class", number, shape];
    }

    /** How the packet's file gets at a class: its own, one it imports, or one another of the project's files exports. */
    private reached(symbol: ts.Symbol): PacketClass | null {
        const { checker, file } = this;
        const home = symbol.valueDeclaration!.getSourceFile();
        if (home === file) return { name: symbol.name };
        for (const statement of file.statements) {
            if (!ts.isImportDeclaration(statement) || !ts.isStringLiteral(statement.moduleSpecifier)) continue;
            const from = statement.moduleSpecifier.text, clause = statement.importClause;
            if (clause?.name && this.symbolOf(clause.name) === symbol) return { name: "default", from };
            const names = clause?.namedBindings;
            if (names && ts.isNamedImports(names)) {
                for (const one of names.elements) if (this.symbolOf(one.name) === symbol) return { name: (one.propertyName ?? one.name).text, from };
            }
            const module = this.symbolOf(statement.moduleSpecifier);
            const exported = module && checker.getExportsOfModule(module).find(e => (e.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(e) : e) === symbol);
            if (exported) return { name: exported.name, from };
        }
        const module = checker.getSymbolAtLocation(home);
        const exported = !home.isDeclarationFile && module && checker.getExportsOfModule(module).find(e => (e.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(e) : e) === symbol);
        if (!exported) return null;
        const from = relative(dirname(file.fileName), home.fileName).replace(/\\/g, "/");
        return { name: exported.name, from: from.startsWith(".") ? from : `./${from}` };
    }
}

/** Whole numbers an enum or literals name go as i32, and any other number as JavaScript has it. */
function numbered(types: readonly ts.Type[]): PacketShape {
    const whole = types.every(t => t.flags & ts.TypeFlags.NumberLiteral && Number.isInteger((t as ts.NumberLiteralType).value)
        && ((t as ts.NumberLiteralType).value | 0) === (t as ts.NumberLiteralType).value);
    return whole ? "i32" : "f64";
}

/** Whether a class has `node` as `#name`, which another machine's page can't give it. */
function isHidden(node: ts.Node): boolean {
    const name = ts.isClassElement(node) ? node.name : undefined;
    return !!name && ts.isPrivateIdentifier(name) || wasWritten(node)?.as === "#";
}

/** What an object has of its own: no method, nothing the class works out, and nothing only the class sees. */
function isField(member: ts.Symbol, checker: ts.TypeChecker): boolean {
    const { flags, valueDeclaration: node } = member;
    if (flags & (ts.SymbolFlags.Method | ts.SymbolFlags.Prototype)) return false;
    if (flags & ts.SymbolFlags.Accessor) {
        // A package's declarations may say no more of its state than these
        return !!node?.getSourceFile().isDeclarationFile && !!(flags & ts.SymbolFlags.GetAccessor) && !!(flags & ts.SymbolFlags.SetAccessor);
    }
    if (node && isHidden(node)) return false;
    const parent = (member as { parent?: ts.Symbol }).parent;
    return !(parent && ownName(checker, parent) === BASE);
}

const article = (name: string) => `${/^([AEIOU]|HTML|SVG)/i.test(name) ? "an" : "a"} ${name}`;
const lowered = (name: string) => name[0]!.toLowerCase() + name.slice(1);

/** What the bundle has after a class's fields: its name and shape. */
export function bindPacket(s: MagicString, packets: readonly PacketBinding[], line: (text: string) => void): void {
    if (!packets.length) return;
    line('import { bindPacket as __purrBindPacket } from "@purrnet/cheetah/binding";');
    const imported = new Map<string, string>();
    for (const { name, shape, classes, brace } of packets) {
        const uses = classes.map(c => {
            if (c.from === undefined) return c.name;
            const key = `${c.from}\n${c.name}`, known = imported.get(key);
            if (known) return known;
            const as = `__purrPacketClass${imported.size}`;
            imported.set(key, as);
            line(`import { ${c.name} as ${as} } from ${JSON.stringify(c.from)};`);
            return as;
        });
        s.appendLeft(brace, `; static { __purrBindPacket(this, ${JSON.stringify(name)}, ${JSON.stringify(shape)}${uses.length ? `, () => [${uses.join(", ")}]` : ""}); }`);
    }
}

/**
 * A compiled package's classes of packet (an add-on's, from npm), by the text of one of its files: each one's name and
 * its fields'. What a field holds isn't said there, so each value says it as it's sent ("any"). null for a file with none.
 */
export function packagedPackets(code: string, file: string, root: string): PacketBinding[] | null {
    if (!PACKET_TEXT.test(code) || !/\bextends\b/.test(code)) return null;
    const parsed = ts.createSourceFile(file, code, ts.ScriptTarget.Latest, true, /\.(m|c)?ts$/.test(file) ? ts.ScriptKind.TS : /x$/.test(file) ? ts.ScriptKind.TSX : ts.ScriptKind.JS);
    // What the file calls the framework's class, and each of its own that extends it, with what that one has
    const known = new Map<string, readonly string[]>(), whole = new Set<string>();
    for (const statement of parsed.statements) {
        if (!ts.isImportDeclaration(statement) || !ts.isStringLiteral(statement.moduleSpecifier) || statement.moduleSpecifier.text !== "@purrnet/cheetah") continue;
        const names = statement.importClause?.namedBindings;
        if (names && ts.isNamespaceImport(names)) whole.add(names.name.text);
        else if (names) for (const one of names.elements) if ((one.propertyName ?? one.name).text === BASE) known.set(one.name.text, []);
    }
    if (!known.size && !whole.size) return null;
    const found: PacketBinding[] = [], prefix = packageOf(file, root);
    const visit = (node: ts.Node): void => {
        const base = ts.isClassLike(node) ? node.heritageClauses?.find(h => h.token === ts.SyntaxKind.ExtendsKeyword)?.types[0]?.expression : undefined;
        if (base && ts.isClassLike(node)) {
            const had = ts.isIdentifier(base) ? known.get(base.text)
                : ts.isPropertyAccessExpression(base) && ts.isIdentifier(base.expression) && whole.has(base.expression.text) && base.name.text === BASE ? [] : undefined;
            const name = classNameOf(node);
            if (had && name) {
                const fields = [...new Set([...had, ...fieldsIn(node)])].sort();
                known.set(name, fields);
                found.push({ name: prefix + name, shape: Object.fromEntries(fields.map(f => [f, "any"])), classes: [], brace: node.end - 1 });
            }
        }
        ts.forEachChild(node, visit);
    };
    visit(parsed);
    return found.length ? found : null;
}

/** The fields a compiled class declares, or gives values in its constructor as an older target has them. */
function fieldsIn(node: ts.ClassLikeDeclaration): string[] {
    const names: string[] = [];
    for (const member of node.members) {
        if (ts.isPropertyDeclaration(member) && !ts.getModifiers(member)?.some(m => m.kind === ts.SyntaxKind.StaticKeyword)
            && (ts.isIdentifier(member.name) || ts.isStringLiteral(member.name))) names.push(member.name.text);
        if (!ts.isConstructorDeclaration(member) || !member.body) continue;
        for (const statement of member.body.statements) {
            const set = ts.isExpressionStatement(statement) ? statement.expression : undefined;
            const isThis = (e: ts.Node | undefined) => e?.kind === ts.SyntaxKind.ThisKeyword;
            if (set && ts.isBinaryExpression(set) && set.operatorToken.kind === ts.SyntaxKind.EqualsToken && ts.isPropertyAccessExpression(set.left)
                && isThis(set.left.expression) && ts.isIdentifier(set.left.name)) names.push(set.left.name.text);
            // Object.defineProperty(this, "data", ...), or a bundler's own function for it
            const [on, key] = set && ts.isCallExpression(set) ? set.arguments : [];
            if (isThis(on) && key && ts.isStringLiteral(key)) names.push(key.text);
        }
    }
    return names;
}
