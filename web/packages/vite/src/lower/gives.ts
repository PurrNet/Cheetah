/**
 * What a method or a getter that says no type gives, as TypeScript has it: `area() { return this.w * this.h; }` is read as
 * `area(): number { ... }` (rewritten.ts). Those that stand in for each other give one type, as a call may run any of them.
 */
import ts from "@typescript/typescript6";
import { type LocalFunctions } from "./lifted.js";
import { type Overridden, type Overrides } from "./overrides.js";
import { returnsOf } from "./sharing.js";
import { WHOLE } from "./whole.js";

type Bodied = ts.MethodDeclaration | ts.GetAccessorDeclaration;
type Family = ReadonlySet<Overridden>;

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
    private asked: { readonly families: ReadonlySet<Family>; readonly places: ReadonlySet<ts.Node> } | null = null;

    /** `isRead`: whether a member of one of the files is the match's. */
    constructor(private readonly checker: ts.TypeChecker, private readonly files: ReadonlySet<ts.SourceFile>, private readonly overrides: Overrides, private readonly isRead: (f: ts.Node) => boolean) {}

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
        if (held) text = functions.saidIn(held.getText(), f) ?? functions.written(this.checker.getTypeFromTypeNode(held), f);
        else {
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

    /** Whether one of `family` may give what a list hasn't, `return this.words[i];`, where TypeScript's type for it doesn't say so. */
    private mayBeNone(family: Family): boolean {
        let may = this.nones.get(family);
        if (may !== undefined) return may;
        this.nones.set(family, false); // (One that calls itself gives what the rest of it does)
        this.nones.set(family, may = [...family].some(m => isBodied(m) && returnsOf(m).some(e => this.isNone(e))));
        return may;
    }

    private isNone(e: ts.Expression): boolean {
        e = bare(e);
        if (ts.isElementAccessExpression(e)) return true;
        if (ts.isConditionalExpression(e)) return this.isNone(e.whenTrue) || this.isNone(e.whenFalse);
        if (ts.isBinaryExpression(e)) return [ts.SyntaxKind.QuestionQuestionToken, ts.SyntaxKind.BarBarToken].includes(e.operatorToken.kind) && this.isNone(e.right);
        if (ts.isIdentifier(e)) {
            const made = this.checker.getSymbolAtLocation(e)?.valueDeclaration;
            return !!made && ts.isVariableDeclaration(made) && !made.type && !!made.initializer && made.end <= e.pos && this.isNone(made.initializer);
        }
        const runs = ts.isCallExpression(e) ? this.checker.getResolvedSignature(e)?.declaration : ts.isPropertyAccessExpression(e) ? this.checker.getSymbolAtLocation(e.name)?.valueDeclaration : undefined;
        return !!runs && isBodied(runs) && !runs.type && this.files.has(runs.getSourceFile()) && this.mayBeNone(this.overrides.of(runs));
    }

    /** Whether the place `e`, a call or a getter's name, is one that asks if what it gives is there, or hands that on to one that does. Null where it always is. */
    isAskedAt(e: ts.Expression, functions: LocalFunctions): boolean | null {
        const made = this.made(e), family = made && this.mayBeNone(this.overrides.of(made)) ? this.overrides.of(made) : null;
        if (!family || !this.askedIn(functions).families.has(family)) return null;
        return this.askedIn(functions).places.has(e);
    }

    /** The method with no type that `e` calls, or the getter it reads. */
    private made(e: ts.Expression): Bodied | null {
        const name = ts.isCallExpression(e) ? ts.isPropertyAccessExpression(e.expression) ? e.expression.name : null : ts.isPropertyAccessExpression(e) ? e.name : null;
        const made = name && this.checker.getSymbolAtLocation(name)?.valueDeclaration;
        return made && isBodied(made) && ts.isMethodDeclaration(made) === ts.isCallExpression(e) && !made.type && this.files.has(made.getSourceFile()) ? made : null;
    }

    /** All that may be missing and is asked about, `this.first() ?? "none"`, and where: looked for once. */
    private askedIn(functions: LocalFunctions): { readonly families: ReadonlySet<Family>; readonly places: ReadonlySet<ts.Node> } {
        if (this.asked) return this.asked;
        const families = new Set<Family>(), places = new Set<ts.Node>(), handed = new Map<Family, [ts.Node, Family][]>();
        const add = (place: ts.Node, family: Family): void => {
            places.add(place);
            if (families.has(family)) return;
            families.add(family);
            for (const [from, inner] of handed.get(family) ?? []) add(from, inner); // (`peek() { return this.first(); }`)
        };
        const visit = (n: ts.Node): void => {
            const made = ts.isExpression(n) ? this.made(n) : null, family = made && this.mayBeNone(this.overrides.of(made)) ? this.overrides.of(made) : null;
            if (family) {
                const f = ts.findAncestor(n, ts.isFunctionLike), outer = f && isBodied(f) && !f.type ? this.overrides.of(f) : null;
                const isHanded = (): void => {
                    if (!outer) return;
                    handed.set(outer, [...handed.get(outer) ?? [], [n, family]]);
                    if (families.has(outer)) add(n, family);
                };
                if (functions.isAskedIfNone(n as ts.Expression, f ?? n.getSourceFile(), isHanded)) add(n, family);
            }
            ts.forEachChild(n, visit);
        };
        for (const file of this.files) visit(file);
        return this.asked = { families, places };
    }
}

const NOTHING = ts.TypeFlags.Any | ts.TypeFlags.Unknown | ts.TypeFlags.Void | ts.TypeFlags.Undefined | ts.TypeFlags.Null | ts.TypeFlags.Never;

function isBodied(m: ts.Node): m is Bodied {
    return ts.isMethodDeclaration(m) || ts.isGetAccessorDeclaration(m);
}

function isAsync(f: Bodied): boolean {
    return !!f.modifiers?.some(m => m.kind === ts.SyntaxKind.AsyncKeyword);
}

function bare(e: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) e = e.expression;
    return e;
}
