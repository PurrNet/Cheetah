/**
 * What a method or a getter that says no type gives, as TypeScript has it: `area() { return this.w * this.h; }` is read as
 * `area(): number { ... }` (rewritten.ts). Those that stand in for each other give one type, as a call may run any of them.
 */
import ts from "@typescript/typescript6";
import { Asks, valueOf } from "./asks.js";
import { functionOf, type Func, type LocalFunctions } from "./lifted.js";
import { type Overridden, type Overrides } from "./overrides.js";
import { returnsOf } from "./sharing.js";
import { WHOLE } from "./whole.js";

type Bodied = ts.MethodDeclaration | ts.GetAccessorDeclaration;
/** What a line may call or read: one of a class or an interface, or a function outside them or made in a method. */
type Any = Bodied | ts.MethodSignature | Func;
type Family = ReadonlySet<Overridden | Func>;

/** What those that stand in for each other give: TypeScript's type for it, and what of it that has as any number. */
interface One {
    readonly type: ts.Type;
    /** The type of a whole number, or of a list of them. */
    readonly whole: string | null;
    /** The one type that the code says of each thing they give, where that has an i32 in it. */
    readonly said: string | null;
    /** Whether some line asks if it's there, which TypeScript's type for it doesn't say. */
    readonly isAsked: boolean;
}

/** What may be missing and some line asks about: of which methods, where, and each `!` in them that says it never is. */
interface Asked {
    readonly families: ReadonlySet<Family>;
    readonly places: ReadonlySet<ts.Node>;
    readonly loose: ReadonlySet<ts.Node>;
    /** The variables that have what one of those places gives, and what they're called. */
    readonly variables: ReadonlySet<ts.Node>;
    readonly names: ReadonlySet<string>;
}

/** Before a type that the code doesn't say. */
const GIVEN = "/*purr:given*/";

/** Whether `type` is one that a method in the developer's file doesn't say. */
export function isGiven(type: ts.TypeNode): boolean {
    return type.getSourceFile().text.slice(type.pos, type.getStart()).includes(GIVEN);
}

export class Gives {
    private readonly backs = new Map<Family, readonly ts.Expression[] | null>();
    private readonly texts = new Map<ts.Node, string | null>();
    private readonly ones = new Map<Family, One | null>();
    private readonly nones = new Map<Family, boolean>();
    private readonly saids = new Map<Family, ts.TypeNode | null>();
    /** Each function that is no member, which nothing stands in for. */
    private readonly alone = new Map<Func, Family>();
    private asked: Asked | null = null;
    private readonly asks: Asks;

    /** `isRead`: whether a member of one of the files is the match's. */
    constructor(private readonly checker: ts.TypeChecker, private readonly files: ReadonlySet<ts.SourceFile>, private readonly overrides: Overrides, private readonly isRead: (f: ts.Node) => boolean) {
        this.asks = new Asks(checker);
    }

    /** All that a call of `f` may give, where none that it may run says a type: one list for all of those. */
    back(f: ts.Node): readonly ts.Expression[] | null {
        if (!isBodied(f) || f.type || !this.files.has(f.getSourceFile())) return null;
        const family = this.overrides.of(f);
        let back = this.backs.get(family);
        if (back === undefined) {
            const all = [...family].filter(isBodied);
            this.backs.set(family, back = all.length === family.size && all.every(m => m.body && !m.type && !isAsync(m)) ? all.flatMap(returnsOf) : null);
        }
        return back;
    }

    /** The type that `f` is read with, or null where it says one, gives nothing or has none that can be written. */
    of(f: Bodied, functions: LocalFunctions): string | null {
        let text = this.texts.get(f);
        if (text === undefined) this.texts.set(f, text = this.find(f, functions));
        return text;
    }

    private find(f: Bodied, functions: LocalFunctions): string | null {
        if (f.type || !f.body || f.asteriskToken || f.typeParameters || ts.getDecorators(f)?.length || !this.isRead(f)) return null;
        const own = this.typeOf(f), said = this.said(f), held = said && isAsync(f) && ts.isTypeReferenceNode(said) ? said.typeArguments?.[0] : said;
        if (!own || own.flags & (ts.TypeFlags.Any | ts.TypeFlags.Unknown)) return null;
        let text: string | null;
        if (held) {
            text = functions.saidIn(held.getText(), f) ?? functions.written(this.checker.getTypeFromTypeNode(held), f);
            if (text && this.isOpen(said!.parent, functions)) text += " | undefined";
        } else {
            const one = this.oneOf(f, functions);
            if (!one) return null;
            text = one.whole ?? (one.said && functions.saidIn(one.said, f)) ?? functions.written(one.type, f);
            if (text && one.isAsked && !/\bundefined\b/.test(text)) text = `${text.replace(WHOLE, "")} | undefined`;
        }
        return text && !/\bthis\b/.test(text) ? `${GIVEN}${isAsync(f) ? `Promise<${text.replace(WHOLE, "")}>${text.endsWith(WHOLE) ? WHOLE : ""}` : text}` : null;
    }

    /** What all that a call of `f` may run give, where none of them says it: worked out once for those. */
    private oneOf(f: Bodied, functions: LocalFunctions): One | null {
        const family = this.overrides.of(f);
        let one = this.ones.get(family);
        if (one !== undefined) return one;
        const top = this.overrides.top(f), type = isBodied(top) ? this.typeOf(top) : null, back = [...family].filter(isBodied).flatMap(returnsOf), { whole } = functions;
        if (type && !(type.flags & NOTHING)) {
            const none = functions.none(type), list = this.checker.isArrayType(this.checker.getNonNullableType(type));
            const isWhole = isAsync(f) ? !list && back.length > 0 && back.every(e => whole.number(e)) : whole.isGiven(f, list);
            const said = back.filter(e => e.kind !== ts.SyntaxKind.NullKeyword && e.getText() !== "undefined").map(e => functions.saidOf(e)), [first] = said;
            one = {
                type, whole: isWhole ? functions.wholeText(back.some(e => whole.hasI32(e)), list, none) : null,
                said: first && said.every(s => s === first) ? `${first}${/\bundefined\b|\bnull\b/.test(first) ? "" : none}` : null,
                isAsked: this.mayBeNone(family) && this.askedIn(functions).families.has(family),
            };
        }
        this.ones.set(family, one ??= null);
        return one;
    }

    /** The type that one which `f` stands in for says, or that stands in for it. */
    said(f: ts.Node): ts.TypeNode | undefined {
        if (!isBodied(f) || !this.files.has(f.getSourceFile())) return undefined;
        const family = this.overrides.of(f);
        let said = this.saids.get(family);
        if (said === undefined) this.saids.set(family, said = [...family].find(m => m.type)?.type ?? null);
        return said ?? undefined;
    }

    private typeOf(f: Bodied): ts.Type | undefined {
        const type = this.checker.getSignatureFromDeclaration(f)?.getReturnType();
        return type && isAsync(f) ? this.checker.getAwaitedType(type) : type;
    }

    /** Whether `f` says a type that never is undefined, `first(i: i32): string { return this.words[i]!; }`, and some line asks if what it gives is. */
    isOpen(f: ts.Node, functions: LocalFunctions): boolean {
        return (ts.isMethodSignature(f) || isBodied(f)) && !!f.type && this.isAsked(f, functions);
    }

    /** Whether some line asks if what `f` gives is there, where no type says that it may be missing. */
    isAsked(f: Any, functions: LocalFunctions): boolean {
        if (!this.isPlain(f)) return false;
        const family = this.familyOf(f);
        return this.mayBeNone(family) && this.askedIn(functions).families.has(family);
    }

    private familyOf(f: Any): Family {
        if (!isFunction(f)) return this.overrides.of(f);
        let one = this.alone.get(f);
        if (!one) this.alone.set(f, one = new Set([f]));
        return one;
    }

    /** Whether `node` is the `!` of what such a one gives, or one with no type. */
    isLoose(node: ts.Node, functions: LocalFunctions): boolean {
        return ts.isNonNullExpression(node) && this.askedIn(functions).loose.has(node);
    }

    /** Whether the type that `f` says has undefined in it, or is no value's. */
    private saysNone(f: Any): boolean {
        const type = this.checker.getTypeFromTypeNode(f.type!);
        return isPromised(f.type!) || (type.isUnion() ? type.types : [type]).some(t => !!(t.flags & NOTHING));
    }

    /** Whether what `f` gives is known by its lines: no type says that it may be missing. */
    private isPlain(f: Any): boolean {
        if (!this.files.has(f.getSourceFile())) return false;
        if (isFunction(f)) return !f.typeParameters && !f.asteriskToken && !isAsync(f) && (!f.type || !this.saysNone(f)) && this.isRead(f);
        return !f.type || !f.typeParameters && !(isBodied(f) && ts.getDecorators(f)?.length) && !this.saysNone(f) && this.isRead(f)
            && [...this.overrides.of(f)].every(m => !ts.isPropertyDeclaration(m) && !ts.isPropertySignature(m));
    }

    /** Whether one of `family` may give what a list hasn't, `return this.words[i];`, where TypeScript's type for it doesn't say so. */
    private mayBeNone(family: Family): boolean {
        let may = this.nones.get(family);
        if (may !== undefined) return may;
        this.nones.set(family, false); // (One that calls itself gives what the rest of it does)
        this.nones.set(family, may = [...family].some(m => (isBodied(m) || isFunction(m)) && returnsOf(m).some(e => this.isNone(e))));
        return may;
    }

    private isNone(e: ts.Expression): boolean {
        for (; isWrapped(e); e = e.expression) if (ts.isNonNullExpression(e) && this.checker.typeToString(this.checker.getTypeAtLocation(e.expression)).endsWith("| undefined")) return true;
        if (ts.isElementAccessExpression(e)) return true;
        if (ts.isConditionalExpression(e)) return this.isNone(e.whenTrue) || this.isNone(e.whenFalse);
        if (ts.isBinaryExpression(e)) return [ts.SyntaxKind.QuestionQuestionToken, ts.SyntaxKind.BarBarToken].includes(e.operatorToken.kind) && this.isNone(e.right);
        if (ts.isIdentifier(e)) {
            const made = this.checker.getSymbolAtLocation(e)?.valueDeclaration;
            return !!made && ts.isVariableDeclaration(made) && !made.type && !!made.initializer && made.end <= e.pos && this.isNone(made.initializer);
        }
        const runs = ts.isCallExpression(e) ? this.checker.getResolvedSignature(e)?.declaration : ts.isPropertyAccessExpression(e) ? this.checker.getSymbolAtLocation(e.name)?.valueDeclaration : undefined;
        return !!runs && (isBodied(runs) || ts.isMethodSignature(runs) || isFunction(runs)) && this.isPlain(runs) && this.mayBeNone(this.familyOf(runs));
    }

    /** Whether the place `e`, a call or a getter's name, is one that asks if what it gives is there, or hands that on to one that does. Null where it always is. */
    isAskedAt(e: ts.Expression, functions: LocalFunctions): boolean | null {
        const made = this.made(e, functions), family = made && this.mayBeNone(this.familyOf(made)) ? this.familyOf(made) : null;
        if (!family || !this.askedIn(functions).families.has(family)) return null;
        return this.askedIn(functions).places.has(e);
    }

    /** Whether the variable `made` has what may be missing, as some line asks: of another type then than TypeScript has for it. */
    isUnsure(made: ts.Node, functions: LocalFunctions): boolean {
        return this.askedIn(functions).variables.has(made);
    }

    /** Whether `node` names such a variable where nothing asks: `t.length` after `this.show(t);`. */
    isSureOf(node: ts.Identifier, functions: LocalFunctions): boolean {
        const { variables, names, families } = this.askedIn(functions);
        if (!names.has(node.text)) return false;
        const made = valueOf(this.checker, node)?.valueDeclaration, { parent: up } = node;
        if (!made || !variables.has(made) || (made as ts.VariableDeclaration).name === node || ts.isBinaryExpression(up) && up.left === node && up.operatorToken.kind === ts.SyntaxKind.EqualsToken
            || ts.isArrayLiteralExpression(up) && ts.isBinaryExpression(up.parent) && up.parent.left === up) return false;
        let isHanded = false;
        if (this.asks.of(node, () => isHanded = true)) return false;
        const f = isHanded ? ts.findAncestor(node, ts.isFunctionLike) : undefined;
        return !f || !(isBodied(f) || isFunction(f)) || !this.isPlain(f) || !families.has(this.familyOf(f));
    }

    /** What `e` calls or the getter it reads, where no type says that what it gives may be missing. */
    private made(e: ts.Expression, functions: LocalFunctions): Any | null {
        const f = ts.isCallExpression(e) ? functions.modules?.called(e.expression) ?? (ts.isIdentifier(e.expression) ? functionOf(this.checker.getSymbolAtLocation(e.expression)?.valueDeclaration) : null) : null;
        if (f) return this.isPlain(f) ? f : null;
        const name = ts.isCallExpression(e) ? ts.isPropertyAccessExpression(e.expression) ? e.expression.name : null : ts.isPropertyAccessExpression(e) ? e.name : null;
        const made = name && this.checker.getSymbolAtLocation(name)?.valueDeclaration;
        return made && (isBodied(made) || ts.isMethodSignature(made)) && ts.isGetAccessorDeclaration(made) !== ts.isCallExpression(e) && this.isPlain(made) ? made : null;
    }

    /** All that may be missing and is asked about, `this.first() ?? "none"`, and where: looked for once. */
    private askedIn(functions: LocalFunctions): Asked {
        if (this.asked) return this.asked;
        const families = new Set<Family>(), places = new Set<ts.Node>(), handed = new Map<Family, [ts.Node, Family][]>();
        const add = (place: ts.Node, family: Family): void => {
            places.add(place);
            if (families.has(family)) return;
            families.add(family);
            for (const [from, inner] of handed.get(family) ?? []) add(from, inner); // (`peek() { return this.first(); }`)
        };
        const visit = (n: ts.Node): void => {
            const made = ts.isExpression(n) ? this.made(n, functions) : null, family = made && this.mayBeNone(this.familyOf(made)) ? this.familyOf(made) : null;
            if (family) {
                const f = ts.findAncestor(n, ts.isFunctionLike), outer = f && (isBodied(f) || isFunction(f)) && this.isPlain(f) ? this.familyOf(f) : null;
                const isHanded = (): void => {
                    if (!outer) return;
                    handed.set(outer, [...handed.get(outer) ?? [], [n, family]]);
                    if (families.has(outer)) add(n, family);
                };
                if (this.asks.of(n as ts.Expression, isHanded)) add(n, family);
            }
            ts.forEachChild(n, visit);
        };
        for (const file of this.files) visit(file);
        const loose = new Set<ts.Node>(), loosen = (e: ts.Expression): void => {
            for (; isWrapped(e); e = e.expression) if (ts.isNonNullExpression(e)) loose.add(e);
            if (ts.isConditionalExpression(e)) [e.whenTrue, e.whenFalse].forEach(loosen);
            else if (ts.isBinaryExpression(e) && [ts.SyntaxKind.QuestionQuestionToken, ts.SyntaxKind.BarBarToken].includes(e.operatorToken.kind)) loosen(e.right);
            const made = ts.isIdentifier(e) ? this.checker.getSymbolAtLocation(e)?.valueDeclaration : undefined;
            if (made && ts.isVariableDeclaration(made) && !made.type && made.initializer && made.end <= e.pos) loosen(made.initializer);
        };
        for (const family of families) for (const m of family) if (isBodied(m) || isFunction(m)) returnsOf(m).forEach(loosen);
        const variables = new Set<ts.VariableDeclaration>();
        for (const place of places) this.asks.having(place as ts.Expression, variables);
        return this.asked = { families, places, loose, variables, names: new Set([...variables].map(v => (v.name as ts.Identifier).text)) };
    }
}

const NOTHING = ts.TypeFlags.Any | ts.TypeFlags.Unknown | ts.TypeFlags.Void | ts.TypeFlags.Undefined | ts.TypeFlags.Null | ts.TypeFlags.Never;

function isBodied(m: ts.Node): m is Bodied {
    return ts.isMethodDeclaration(m) || ts.isGetAccessorDeclaration(m);
}

function isFunction(m: ts.Node): m is Func {
    return ts.isArrowFunction(m) || ts.isFunctionExpression(m) || ts.isFunctionDeclaration(m);
}

function isAsync(f: Bodied | Func): boolean {
    return !!f.modifiers?.some(m => m.kind === ts.SyntaxKind.AsyncKeyword);
}

function isPromised(type: ts.TypeNode): boolean {
    return ts.isTypeReferenceNode(type) && type.typeName.getText() === "Promise";
}

/** Whether `e` is another expression in brackets, with a `!` or with a type. */
function isWrapped(e: ts.Expression): e is ts.ParenthesizedExpression | ts.NonNullExpression | ts.AsExpression | ts.SatisfiesExpression {
    return ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e) || ts.isSatisfiesExpression(e);
}
