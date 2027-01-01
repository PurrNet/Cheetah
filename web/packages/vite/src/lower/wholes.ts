// A constant from outside the classes that the match reads whole (`for (const s of STEPS)`, `this.pick(STEPS)`) or at a place that it
// works out (`STEPS[this.level]`). A list of numbers, vectors or structs of them is a constant of Purr's, which is in the program and
// not in the world. Purr's constants hold no text and no lists, so a list of those is what a function gives, and one element of it
// what a switch does.

import ts from "@typescript/typescript6";
import { bare } from "./changes.js";
import { ownName, type Classes } from "./classes.js";
import { zeroOf, type SupportLines } from "./code.js";
import { Constants } from "./constants.js";
import { pairsIn, pairsOf } from "./filled.js";
import { isAll, listed } from "./literals.js";
import { FLOAT, INT, purrType, sameType, type Problem, type PType, type SimStruct } from "./model.js";
import { type Constant } from "./outside.js";
import { Tables } from "./tables.js";

export interface Whole {
    readonly type: PType;
    /** `purrConst_STEPS`, `purrConst_WAVES()`, `Size { w = 2.0 }`. */
    readonly code: string;
    /** The function that gives one element, of a list that is no constant of Purr's, and the one that gives an element of that. */
    readonly each?: string;
    readonly cell?: string;
    /** The functions that say what a key of a Map has, and whether it's there. */
    readonly keyed?: { readonly get: string; readonly has: string };
    /** ...how many it has. */
    readonly count?: number;
    /** What it needs beside the systems, by name. */
    readonly lines: ReadonlyMap<string, SupportLines>;
}

/** The types with values that Purr's own constants hold. */
function isPlain(type: PType): boolean {
    return ["float", "int", "bool", "enum", "vec2", "vec3", "quat"].includes(type.k)
        || type.k === "struct" && !type.of.family && !type.of.broken && type.of.fields.every(f => isPlain(f.type));
}

function isBroken(type: PType): boolean {
    return type.k === "struct" ? type.of.broken : (type.k === "list" || type.k === "set" || type.k === "maybe") && isBroken(type.of);
}

export class Wholes {
    private readonly said: Problem[] = [];
    private readonly constants: Constants;
    private made = new Map<ts.Node, Map<string, Whole | null>>();
    private names = new Map<string, ts.Node>();
    /** What reads an object by a key that changes. */
    readonly tables: Tables;

    constructor(private readonly checker: ts.TypeChecker, private readonly classes: Classes) {
        this.constants = new Constants(classes, this.said);
        this.tables = new Tables(checker, classes, this);
    }

    /** Whether the name `n`, or what is read of it there, is a constant that the match has too. */
    has(n: ts.Identifier): boolean {
        const { outside } = this.classes;
        for (let at: ts.Expression = n; ;) {
            if (outside.value(at) !== undefined || outside.root(at) && this.classes.tried(() => this.reads(at))) return true;
            const up = at.parent;
            if (ts.isParenthesizedExpression(up) || ts.isNonNullExpression(up) || ts.isAsExpression(up) || ts.isSatisfiesExpression(up)
                || (ts.isPropertyAccessExpression(up) || ts.isElementAccessExpression(up)) && up.expression === at) at = up;
            else return false;
        }
    }

    /** Whether the match can have `e` whole. Asked of the page's code too, for which nothing is declared. */
    private reads(e: ts.Expression): boolean {
        const { made, names } = this, tables = this.tables.made;
        this.made = new Map();
        this.names = new Map();
        this.tables.made = new Map();
        const table = this.tables.of(e), whole = table === null ? this.of(e, this.wanted(e)) : typeof table !== "string";
        this.made = made;
        this.names = names;
        this.tables.made = tables;
        return !!whole;
    }

    /** The type that what `at` is given to has, of an object: `this.fit(LIMITS)`. */
    private wanted(at: ts.Expression): PType | undefined {
        const type = this.checker.getContextualType(at);
        return type && this.classes.typeQuietly(at, type) || undefined;
    }

    /** What `e` is, as a constant from outside or a part of one that is written as a list, an object or a vector. Null where it's none, or one that Purr can't have. */
    of(e: ts.Expression, want?: PType): Whole | null {
        const { outside } = this.classes, at = outside.follow(e);
        if (at === bare(e) || !isWritten(at)) return null;
        if (want?.k === "maybe") want = want.of;
        const declared = this.declared(e);
        if (want?.k === "map" && ts.isNewExpression(at) && !at.typeArguments) return this.whole(e, at, want) ?? (declared && this.whole(e, at, declared));
        return (declared && this.whole(e, at, declared)) ?? (want && this.whole(e, at, want)) ?? this.typed(e, at);
    }

    private typed(e: ts.Expression, at: ts.Expression): Whole | null {
        const type = this.typeOf(this.checker.getTypeAtLocation(e), e);
        return type && this.whole(e, at, type);
    }

    /** The type that TypeScript worked out, with a list's for `[4, 6, 9] as const`. */
    private typeOf(type: ts.Type, at: ts.Expression): PType | null {
        type = this.checker.getBaseTypeOfLiteralType(this.checker.getNonNullableType(type));
        const list = this.checker.isArrayType(type), of = this.checker.getTypeArguments(type as ts.TypeReference);
        if (of.length === 1 && /^(?:Readonly)?Set$/.test(type.getSymbol()?.getName() ?? "")) { // (A Set's are whole numbers in the match, which `constant` looks at)
            const one = this.typeOf(of[0]!, at);
            return one && { k: "set", of: one.k === "float" ? INT : one };
        }
        if (!list && !this.checker.isTupleType(type)) return this.classes.typeQuietly(at, type);
        const parts = of.filter(t => !this.isEmpty(t)).map(t => this.typeOf(t, at)), first = parts[0];
        return !parts.length ? { k: "list", of: FLOAT } : first && first.k !== "maybe" && parts.every(p => p && sameType(p, first)) ? { k: "list", of: first } : null;
    }

    /** Whether `type` is of `[]`, which has nothing to say of what a list holds. */
    private isEmpty(type: ts.Type): boolean {
        return !!(type.flags & ts.TypeFlags.Never) || (this.checker.isTupleType(type) || this.checker.isArrayType(type))
            && this.checker.getTypeArguments(type as ts.TypeReference).every(t => t.flags & ts.TypeFlags.Never);
    }

    /** The type written for what `e` names, which says i32 where TypeScript only has number. */
    declared(e: ts.Expression): PType | null {
        e = bare(e);
        const constant = this.classes.outside.named(e);
        if (constant) return this.annotated(constant);
        const of = ts.isPropertyAccessExpression(e) || ts.isElementAccessExpression(e) ? this.declared(e.expression) : null;
        if (of?.k === "list" && ts.isElementAccessExpression(e)) return of.of;
        const name = ts.isPropertyAccessExpression(e) ? e.name.text : ts.isElementAccessExpression(e) && ts.isStringLiteralLike(e.argumentExpression) ? e.argumentExpression.text : null;
        const type = of?.k === "struct" ? of.of.fields.find(f => f.name === name)?.type : of ? undefined : this.tables.declared(e);
        return type?.k === "maybe" ? type.of : type ?? null;
    }

    private annotated(constant: Constant): PType | null {
        const type = this.typeNode(constant), made = type ? null : this.classes.containerQuietly(bare(constant.start));
        // (One that nothing changes has whole numbers where all of its are)
        if (made?.k === "map" && made.value.k === "float" && !(bare(constant.start) as ts.NewExpression).typeArguments && pairsOf(bare(constant.start) as ts.NewExpression)?.every(([, v]) => Number.isInteger(this.classes.outside.value(v)))) return { ...made, value: INT };
        return made ?? (type ? this.written(type) : this.classes.outside.root(constant.start) ? this.declared(constant.start) : null);
    }

    /** The type written for a constant: `const STEPS: i32[] = ...`, `... satisfies i32[]`. */
    typeNode({ node, start }: Constant): ts.TypeNode | undefined {
        return (ts.isVariableDeclaration(node) || ts.isPropertyDeclaration(node)) && node.type || this.saidOf(start);
    }

    /** ...for what is in one: `{ waves: [ ... ] as Wave[] }`. */
    saidOf(start: ts.Expression): ts.TypeNode | undefined {
        for (let at = start; ts.isParenthesizedExpression(at) || ts.isAsExpression(at) || ts.isSatisfiesExpression(at); at = at.expression) {
            if (!ts.isParenthesizedExpression(at) && !ts.isConstTypeReference(at.type)) return at.type;
        }
        return undefined;
    }

    /** A constant's type as written, which may say that nothing changes it: `readonly i32[]`. */
    written(node: ts.TypeNode): PType | null {
        const of = listed(node);
        if (of) {
            const type = this.written(of); // (Lists of lists too, which only a constant has)
            return type && { k: "list", of: type };
        }
        if (ts.isParenthesizedTypeNode(node)) return this.written(node.type);
        const plain = ts.isTypeReferenceNode(node) && node.typeName.getText() === "Readonly" ? node.typeArguments?.[0] : undefined;
        return plain ? this.written(plain) : this.classes.typeQuietly(node);
    }

    constant(at: ts.Expression, type: PType): string | null {
        this.said.length = 0;
        const code = this.constants.constant(at, type, true);
        return this.said.length ? null : code ?? (type.k === "list" || type.k === "set" || type.k === "map" ? "[]" : zeroOf(type));
    }

    private whole(e: ts.Expression, at: ts.Expression, type: PType): Whole | null {
        if (isBroken(type)) return null;
        const of = this.made.get(at) ?? new Map<string, Whole | null>(), key = purrType(type);
        this.made.set(at, of);
        let whole = of.get(key);
        if (whole === undefined) of.set(key, whole = this.write(e, at, type));
        return whole;
    }

    private write(e: ts.Expression, at: ts.Expression, type: PType): Whole | null {
        const code = this.constant(at, type);
        if (code === null) return null;
        if (type.k !== "list" && type.k !== "set" && type.k !== "map") return { type, code, lines: new Map() };
        const name = this.nameOf(e, at), lines = new Map<string, SupportLines>(), said = bare(e).getText();
        const add = (name: string, ...text: string[]) => { lines.set(name, Object.assign(text, { is: { named: said, at } })); };
        const { items } = this.classes.outside, own = type.k === "list" && ts.isArrayLiteralExpression(at) ? items.call(this.classes.outside, at) : undefined;
        const pairs = type.k === "map" && ts.isNewExpression(at) ? this.pairs(at, type) : null;
        if (pairs && type.k === "map") { // `PRICES.get(item)`: without the Map, which would be made for each
            const get = `${name}_get`, has = `${name}_has`, key = `${purrType(type.key)} k`;
            add(name, `${purrType(type)} ${name}()`, "{", `    return ${code};`, "}");
            add(get, `${purrType(type.value)}? ${get}(${key})`, "{", ...[...pairs].map(([k, v]) => `    if (k == ${k}) return ${v};`), "    return null;", "}");
            add(has, `bool ${has}(${key}) { return ${[...pairs.keys()].map(k => `k == ${k}`).join(" || ")}; }`);
            return { type, code: `${name}()`, count: pairs.size, keyed: { get, has }, lines };
        }
        if (type.k !== "list" || !own) {
            add(name, `${purrType(type)} ${name}()`, "{", `    return ${code};`, "}");
            return { type, code: `${name}()`, lines };
        }
        if (isPlain(type.of)) {
            add(name, `const ${purrType(type)} ${name} = ${code};`);
            return { type, code: name, lines };
        }
        // One element without the others: `WAVES[this.wave]`, and of a list of lists the number alone, `MAP[y][x]`
        const row = type.of.k === "list" && isPlain(type.of.of) ? type.of.of : null, each = `${name}_at`, cell = `${name}_at_at`;
        const values = own.map((item, i) => {
            const value = this.constant(item, type.of)!;
            if (!row || value === "[]") return value;
            add(`${name}_${i}`, `const ${purrType(type.of)} ${name}_${i} = ${value};`);
            return `${name}_${i}`;
        });
        const pick = (gives: PType, name: string, params: string, arm: (value: string) => string) => add(name, `${purrType(gives)} ${name}(${params})`, "{", "    return i switch", "    {",
            ...values.flatMap((v, i) => v === "[]" ? [] : [`        ${i} => ${arm(v)},`]), `        _ => ${zeroOf(gives)}`, "    };", "}");
        add(name, `${purrType(type)} ${name}()`, "{", `    return [${values.join(", ")}];`, "}");
        pick(type.of, each, "int i", v => v);
        if (row) pick(row, cell, "int i, int j", v => `${v}[j]`);
        return { type, code: `${name}()`, each, count: own.length, ...(row ? { cell } : {}), lines };
    }

    /** What the constant Map `at` has for each key, the last for one written twice. Null for an empty one and a copy. */
    private pairs(at: ts.NewExpression, { key, value }: PType & { k: "map" }): ReadonlyMap<string, string> | null {
        const { outside } = this.classes, [given] = at.arguments ?? [], list = given && outside.literal(given), items = list && ts.isArrayLiteralExpression(list) ? outside.items(list) : undefined;
        const pairs = items?.length ? pairsIn(items, e => outside.literal(e)) : null, codes = pairs?.map(([k, v]) => [this.constant(k, key), this.constant(v, value)] as const);
        return codes?.every((c): c is readonly [string, string] => c[0] !== null && c[1] !== null) ? new Map(codes) : null;
    }

    /** Each field of `struct` that the constant `e` has: `...RULES`. Null where it's no constant, or one of its fields is none. */
    parts(e: ts.Expression, struct: SimStruct): ReadonlyMap<string, string> | null {
        const { outside } = this.classes, names = struct.fields.map(f => [f.name]);
        const at = outside.root(e) && outside.literal(e, names), fields = at && ts.isObjectLiteralExpression(at) ? outside.fields(at, names) : undefined;
        if (!fields || struct.plain) return null;
        const parts = new Map<string, string>();
        for (const { name, type } of struct.fields) {
            const start = fields.get(name), code = start && this.constant(start, type);
            if (code === null) return null;
            if (code !== undefined) parts.set(name, code);
        }
        return parts;
    }

    /** `purrConst_CONFIG_sizes` for CONFIG.sizes: each constant's own. */
    nameOf(e: ts.Expression, at: ts.Node, end = ""): string {
        const base = `purrConst_${bare(e).getText().replace(/[^A-Za-z0-9]+/g, "_").replace(/_+$/, "")}${end}`;
        for (let n = 1; ; n++) {
            const name = n === 1 ? base : `${base}_v${n}`;
            if (this.names.has(name)) continue;
            this.names.set(name, at);
            return name;
        }
    }

    /** Whether the number that `e` names is one of i32, which it's written as or worked out of. */
    isWhole(e: ts.Expression): boolean {
        e = bare(e);
        const type = this.declared(e), constant = this.classes.outside.named(e);
        if (type) return type.k === "int";
        if (constant) return this.isWhole(constant.start);
        if (ts.isPrefixUnaryExpression(e)) return e.operator === ts.SyntaxKind.TildeToken || this.isWhole(e.operand);
        if (ts.isPropertyAccessExpression(e)) return e.name.text === "length" || this.classes.enumNumber(e) !== undefined;
        if (!ts.isBinaryExpression(e)) return false;
        const op = e.operatorToken.getText();
        return /^(?:<<|>>>?|[|&^])$/.test(op) || /^[-+*%]$/.test(op) && (this.isWhole(e.left) || this.isWhole(e.right));
    }

    /** Whether `e` is a whole number, or a list of those: an i32 takes them, whatever type they're written with. */
    hasWhole(e: ts.Expression): boolean {
        const { outside } = this.classes, at = outside.follow(e), value = outside.value(at), items = ts.isArrayLiteralExpression(at) ? outside.items(at) : undefined;
        return items ? items.length > 0 && items.every(i => this.hasWhole(i)) : typeof value === "number" && Number.isInteger(value) && Math.abs(value) <= 2 ** 24;
    }

    /** ...or is one wherever it's read: `STATS[this.kind].hp`, `wave.count` of `for (const wave of WAVES)`. */
    readsWhole(e: ts.Expression): boolean {
        const from = this.classes.outside.source(e), all = from && this.reached(from.constant.start, from.at);
        return !!all?.length && all.every(v => this.hasWhole(v));
    }

    /** All that the way `at` into `of` may lead to, null where that isn't known. */
    private reached(of: ts.Expression, [step, ...rest]: readonly (string | null)[]): ts.Expression[] | null {
        if (step === undefined) return [of];
        const { outside } = this.classes, at = outside.literal(of), fields = at && !ts.isArrayLiteralExpression(at) ? outside.fields(at) : undefined;
        const next = !at ? undefined : ts.isArrayLiteralExpression(at) ? outside.items(at) : fields && (step === null ? [...fields.values()] : fields.has(step) ? [fields.get(step)!] : []);
        const all = next?.map(v => this.reached(v, rest));
        return all && all.every(v => v !== null) ? all.flat() : null;
    }

    /** Whether `list` is `["hp", 3]`, which no list of the match can be. */
    private isMixed(list: ts.Expression | null | undefined): boolean {
        return !!list && ts.isArrayLiteralExpression(list) && new Set(list.elements.map(e => this.checker.typeToString(this.checker.getBaseTypeOfLiteralType(this.checker.getTypeAtLocation(e))))).size > 1
            && list.elements.some(e => isAll(this.checker.getTypeAtLocation(e), ts.TypeFlags.NumberLike | ts.TypeFlags.StringLike | ts.TypeFlags.BooleanLike));
    }

    /** Why the match can't have the constant that `e` is or is a part of, and what to write instead. Null where that's no constant's fault. */
    cannot(e: ts.Expression): string | null {
        const { outside } = this.classes, constant = outside.root(e);
        if (!constant) return null;
        const { name } = constant;
        if (outside.isChanged(e) && (this.isData(constant.start) || this.isData(outside.follow(e, [])))) return `${name} changes while the game runs. Make it a static field of a simulated class.`;
        if (outside.named(e) !== constant) return null;
        const start = outside.literal(e);
        if (start && this.isData(start)) {
            const list = ts.isArrayLiteralExpression(start), named = typeNamed(name);
            if (list && start.elements.some(i => this.isMixed(outside.literal(i)))) return `Each item of ${name} holds values of different types. Write it as an object, with a name for each.`;
            return list && !start.elements.every(i => outside.literal(i)) ? `${name} holds values of different types. Write it as an object, with a name for each.`
                : `${name} has no type of its own. Write one: const ${name}: ${list ? `${named.replace(/s$/, "")}[] = [ ... ]` : `${named} = { ... }`}.`;
        }
        return isAll(this.checker.getTypeAtLocation(e), ts.TypeFlags.NumberLike | ts.TypeFlags.StringLike | ts.TypeFlags.BooleanLike)
            ? `${name} is worked out on the page. Write its value out.` : null;
    }

    /** Whether `e` is made of values alone, whatever has it: numbers, texts, vectors, and lists and objects of those. */
    isData(e: ts.Expression): boolean {
        const { outside } = this.classes, at = outside.follow(e);
        if (outside.value(at) !== undefined || at.kind === ts.SyntaxKind.NullKeyword) return true;
        if (ts.isArrayLiteralExpression(at)) return !!outside.items(at)?.every(i => this.isData(i));
        if (ts.isObjectLiteralExpression(at)) return [...outside.fields(at)?.values() ?? [null]].every(f => !!f && this.isData(f));
        const vector = /^(?:Vec2|Vec3|Quat|Int3)$/.test(ownName(this.checker, this.checker.getTypeAtLocation(at).getSymbol()) ?? "");
        return vector && (ts.isPropertyAccessExpression(at) || ts.isNewExpression(at) && (at.arguments ?? []).every(a => this.isData(a)));
    }
}

/** What a type of `LIMITS` could be called: Limits. */
export function typeNamed(name: string): string {
    return (name === name.toUpperCase() ? name.toLowerCase() : name).replace(/(?:^|_+)([a-z])/gi, (_, first: string) => first.toUpperCase());
}

/** Whether `e` is written out, and not something the page works out: a list, an object, `new Vec3(...)`, `Vec3.up`. */
function isWritten(e: ts.Expression): boolean {
    return ts.isArrayLiteralExpression(e) || ts.isObjectLiteralExpression(e) || ts.isNewExpression(e) || ts.isPropertyAccessExpression(e);
}
