// A constant object that the match reads by a key it works out: `STATS[this.kind]`, of `const STATS: Record<Kind, Stat> = { rat: { ... } }`.
// A function asks for each key in turn and gives what it has, as Purr's own constants have no Map, and its switch no texts.

import ts from "@typescript/typescript6";
import { bare } from "./changes.js";
import type { Classes } from "./classes.js";
import { purrText, zeroOf, type SupportLines } from "./code.js";
import { isAll, listed, literalType } from "./literals.js";
import { INT, purrType, purrWord, sameType, TEXT, type PType } from "./model.js";
import { typeNamed, type Wholes } from "./wholes.js";

/** The function that reads one: `purrConst_STATS_by(string k0)`. */
export interface Table {
    readonly type: PType;
    readonly name: string;
    /** Each key as it's written, from the outside in, and what it is: `DAMAGE[by][to]` has two. */
    readonly keys: readonly { readonly node: ts.Expression; readonly type: PType }[];
    readonly lines: SupportLines;
}

/** One step into it: by a key that is worked out, or by a name. */
interface Step {
    readonly key?: { readonly node: ts.Expression; readonly type: PType };
    readonly name?: string;
}

interface Read {
    readonly at: ts.ObjectLiteralExpression;
    /** What `at` is written for: `STATS`, `CONFIG.stats`. */
    readonly of: ts.Expression;
    readonly by: readonly (ts.ElementAccessExpression | ts.PropertyAccessExpression)[];
}

export class Tables {
    /** The functions that there are, by what they read. */
    made = new Map<ts.Node, Map<string, Pick<Table, "name" | "lines">>>();

    constructor(private readonly checker: ts.TypeChecker, private readonly classes: Classes, private readonly wholes: Wholes) {}

    /** What reads `e`, or why the match can't. Null where `e` is no such read. `orNone`: for a key that the constant hasn't it gives null, and no zero. */
    of(e: ts.Expression, orNone = false, want?: PType): Table | string | null {
        const read = this.read(e);
        if (!read) return null;
        // What `STATS[kind]` gives has a `gaps`, as any other object has: no part of the constant by itself
        for (let n = 1; n < read.by.length; n++) if (typeof (this.make(read.by[n - 1]!, { ...read, by: read.by.slice(0, n) }) ?? "") !== "string") return null;
        return this.make(e, read, orNone, want);
    }

    private make(e: ts.Expression, read: Read, orNone = false, want?: PType): Table | string | null {
        const { outside } = this.classes, { at, of, by } = read, { name: said } = outside.root(of)!, not = `${said} can't be read by a key that changes. Use a switch.`;
        const steps = by.map((b): Step => this.stepOf(b)), keys = steps.flatMap(s => s.key ? [s.key] : []);
        if (!keys.length && outside.fields(at)?.has(steps[0]!.name!) !== false) return null; // (One that it has, and that can't be a constant)
        if (keys.some(k => !k.type)) return not;
        const late = by.find((b, i) => i > 0 && b.questionDotToken && ts.isElementAccessExpression(b) && !this.isStill(b.argumentExpression));
        if (late) return `${(late as ts.ElementAccessExpression).argumentExpression.getText()} may not run here. Put what it gives in a variable first.`; // PAIRS[a]?.[this.next()]
        const written = this.written(of, by);
        for (const type of [written, want?.k === "maybe" ? want.of : want, this.typed(e)]) {
            if (!type || type.k === "maybe") continue;
            const had = this.made.get(at) ?? new Map<string, Pick<Table, "name" | "lines">>(), key = `${purrType(type)}${orNone ? "?" : ""} ${JSON.stringify(steps.map(s => s.name ?? [purrType(s.key!.type)]))}`;
            const known = had.get(key), lines = known ? [] : this.arms(at, steps, type);
            if (!lines) continue;
            this.made.set(at, had);
            if (known) return { type, keys, ...known };
            const name = this.wholes.nameOf(of, at, [orNone ? "_find" : "_by", ...steps.flatMap(s => s.name?.replace(/\W+/g, "_") ?? [])].join("_")), params = keys.map((k, i) => `${purrType(k.type)} k${i}`).join(", ");
            const table = { name, lines: Object.assign([`${purrType(type)}${orNone ? "?" : ""} ${name}(${params})`, "{", ...lines, `    return ${orNone ? "null" : zeroOf(type)};`, "}"], { is: { named: said, at } }) };
            had.set(key, table);
            return { type, keys, ...table };
        }
        return written ? not : (keys[0] && this.unnamed(read, keys[0].node)) ?? not;
    }

    private read(e: ts.Expression): Read | null {
        const { outside } = this.classes, by: (ts.ElementAccessExpression | ts.PropertyAccessExpression)[] = [];
        for (e = bare(e); ts.isElementAccessExpression(e) || ts.isPropertyAccessExpression(e); e = bare(e.expression)) {
            by.unshift(e);
            const at = outside.root(e.expression) ? outside.literal(e.expression) : undefined;
            if (at) return ts.isObjectLiteralExpression(at) ? { at, of: e.expression, by } : null;
        }
        return null;
    }

    private stepOf(e: ts.ElementAccessExpression | ts.PropertyAccessExpression): Step {
        if (ts.isPropertyAccessExpression(e)) return { name: e.name.text };
        const known = this.classes.outside.value(e.argumentExpression);
        return known !== undefined ? { name: `${known}` } : { key: { node: e.argumentExpression, type: this.keyOf(e.argumentExpression)! } };
    }

    /** What the key of `e` is, where `e` reads a constant object by it. */
    keyAt(e: ts.ElementAccessExpression): PType | null {
        return this.read(e) && this.keyOf(e.argumentExpression);
    }

    /** Whether nothing happens where `e` is worked out. */
    private isStill(e: ts.Expression): boolean {
        const runs = (n: ts.Node): boolean => ts.isCallExpression(n) || ts.isNewExpression(n) || ts.isPostfixUnaryExpression(n) || ts.isPrefixUnaryExpression(n) && /^(?:\+\+|--)/.test(n.getText())
            || ts.isBinaryExpression(n) && /[^=!<>]=$/.test(n.operatorToken.getText()) || !!ts.forEachChild(n, runs);
        return !runs(e);
    }

    /** What a key is in the match: a text, a whole number or an enum's member. */
    private keyOf(key: ts.Expression): PType | null {
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(key));
        if (isAll(type, ts.TypeFlags.StringLike)) return TEXT;
        const of = isAll(type, ts.TypeFlags.EnumLike) ? literalType(type, symbol => this.classes.enumOf(symbol)) : undefined;
        return of?.k === "enum" ? of : isAll(type, ts.TypeFlags.NumberLike) ? INT : null;
    }

    /** `if (k0 == "rat") return Stat { hp = 3 };` for each. Null where one of them is nothing that a `type` can be. */
    private arms(of: ts.Expression, steps: readonly Step[], type: PType, depth = 0): string[] | null {
        const [step, ...rest] = steps, pad = "    ".repeat(depth + 1), { outside } = this.classes;
        if (!step) {
            const code = this.wholes.constant(of, type);
            return code === null ? null : [`${pad}return ${code};`];
        }
        const at = outside.literal(of), items = at && ts.isArrayLiteralExpression(at) ? outside.items(at)?.map((v, i) => [`${i}`, v] as const) : at && [...outside.fields(at) ?? []];
        if (!items) return null;
        const lines: string[] = [];
        for (const [name, value] of items) {
            const is = step.key ? this.codeOf(name, step.key.type) : name === step.name ? name : null;
            if (is === null || value.kind === ts.SyntaxKind.NullKeyword || bare(value).getText() === "undefined") continue; // (One that no key of that type names)
            const inner = this.arms(value, rest, type, depth + (step.key ? 1 : 0));
            if (!inner) return null;
            if (!step.key) return inner;
            const asked = `${pad}if (k${depth} == ${is})`;
            if (inner.length === 1) lines.push(`${asked} ${inner[0]!.trim()}`);
            else if (inner.length) lines.push(asked, `${pad}{`, ...inner, `${pad}}`);
        }
        return lines;
    }

    /** The key `name` of an object, as one of `type`. */
    private codeOf(name: string, type: PType): string | null {
        if (type.k === "text") return purrText(name);
        if (type.k !== "enum") return /^(?:0|-?[1-9]\d{0,8})$/.test(name) ? name : null;
        const member = type.of.members.find(m => `${this.checker.getConstantValue(m)}` === name);
        return member ? `${purrType(type)}.${purrWord((member.name as ts.Identifier).text)}` : null;
    }

    // -------------------------------------------------------------------------------------------------------- the type of what it holds

    private typed(e: ts.Expression): PType | null {
        const type = this.checker.getTypeAtLocation(bare(e));
        return isAll(type, ts.TypeFlags.Any) ? null : this.classes.typeQuietly(e, this.checker.getNonNullableType(type));
    }

    /** What is written for `STATS.rat`, of `const STATS: Record<Kind, Stat>`. */
    declared(e: ts.Expression): PType | null {
        const node = this.nodeOf(e);
        return node ? this.wholes.written(node) : null;
    }

    /** ...as it's written, which says i32 where TypeScript only has number: Stat of `Record<Kind, Stat>`. */
    private written(of: ts.Expression, by: Read["by"]): PType | null {
        const node = by.reduce<ts.TypeNode | undefined>((node, b) => this.partNode(node, b), this.nodeOf(of));
        if (node) return this.wholes.written(node);
        const whole = by.length === 1 ? this.wholes.declared(of) : null, fields = whole?.k === "struct" ? whole.of.fields.map(f => f.type) : []; // interface Speeds { rat: i32; orc: i32 }
        return fields.length && fields.every(f => sameType(f, fields[0]!)) ? fields[0]! : null;
    }

    /** The type that is written for `e`: `STATS`'s own, or that of the field `stats` of `CONFIG`'s. */
    private nodeOf(e: ts.Expression): ts.TypeNode | undefined {
        const constant = this.classes.outside.named(e);
        if (constant) return this.wholes.typeNode(constant);
        e = bare(e);
        return ts.isPropertyAccessExpression(e) || ts.isElementAccessExpression(e) ? this.partNode(this.nodeOf(e.expression), e) : undefined;
    }

    /** ...for the part `e` of what `of` is written for. */
    private partNode(of: ts.TypeNode | undefined, e: ts.PropertyAccessExpression | ts.ElementAccessExpression): ts.TypeNode | undefined {
        return (ts.isPropertyAccessExpression(e) ? this.fieldNode(e) : undefined) ?? (of && this.valueNode(of));
    }

    private fieldNode(e: ts.PropertyAccessExpression): ts.TypeNode | undefined {
        const field = this.checker.getSymbolAtLocation(e.name)?.valueDeclaration;
        return !field ? undefined : ts.isPropertySignature(field) ? field.type : ts.isPropertyAssignment(field) ? this.wholes.saidOf(field.initializer) : undefined;
    }

    /** What an object of the type `node` has for any key. */
    private valueNode(node: ts.TypeNode): ts.TypeNode | undefined {
        if (ts.isParenthesizedTypeNode(node) || ts.isTypeOperatorNode(node)) return this.valueNode(node.type);
        if (ts.isMappedTypeNode(node)) return node.type;
        const of = listed(node);
        if (of) return of;
        if (ts.isTypeLiteralNode(node)) return node.members.find(ts.isIndexSignatureDeclaration)?.type;
        if (!ts.isTypeReferenceNode(node)) return undefined;
        const name = node.typeName.getText(), [first, second] = node.typeArguments ?? [];
        if (name === "Record") return second;
        if (first) return /^(?:Readonly|Partial|Required)$/.test(name) ? this.valueNode(first) : undefined;
        let symbol = this.checker.getSymbolAtLocation(node.typeName);
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        const made = symbol?.declarations?.find(d => ts.isTypeAliasDeclaration(d) || ts.isInterfaceDeclaration(d));
        return !made ? undefined : ts.isTypeAliasDeclaration(made) ? this.valueNode(made.type) : (made as ts.InterfaceDeclaration).members.find(ts.isIndexSignatureDeclaration)?.type;
    }

    /** What to write for `const STATS = { rat: { hp: 3 }, orc: { hp: 9 } }`, whose objects have no type with a name. */
    private unnamed({ at, of, by }: Read, key: ts.Expression): string | null {
        const { outside } = this.classes, constant = outside.named(of), values = [...outside.fields(at)?.values() ?? []];
        if (!constant || by.length > 1 || !values.length || !values.every(v => ts.isObjectLiteralExpression(outside.follow(v)))) return null;
        const type = this.checker.getTypeAtLocation(key), named = type.aliasSymbol?.name ?? (type.flags & ts.TypeFlags.EnumLike ? type.getSymbol()?.name : undefined) ?? (isAll(type, ts.TypeFlags.NumberLike) ? "i32" : "string");
        return `${constant.name} has no type of its own. Write one: const ${constant.name}: Record<${named}, ${typeNamed(constant.name).replace(/s$/, "")}> = { ... }.`;
    }
}
