/**
 * `add(first: i32, ...more: i32[])` is read as `add(first: i32, more: i32[])`, and `this.add(1, 2, 3)` as `this.add(1, [2, 3])`:
 * a function of the match takes a list as it is, and JavaScript makes a new one for each call too (rewritten.ts).
 */
import ts from "@typescript/typescript6";
import { listed } from "./literals.js";
import { type Overridden, type Overrides } from "./overrides.js";

/** What follows a call's own arguments, or is around the last of them, as a list. */
export interface Rest {
    /** Which argument is the list's first. */
    readonly from: number;
    /** How many before it the call leaves out: `f()` of `f(a?: i32, ...more: i32[])`. */
    readonly without: number;
}

type Method = ts.MethodDeclaration | ts.MethodSignature;

export class Rests {
    /** `files`: those written again for the match. `isRead`: whether the function `f` in one is, with all its calls. */
    constructor(private readonly checker: ts.TypeChecker, private readonly files: ReadonlySet<ts.SourceFile>, private readonly overrides: Overrides, private readonly isRead: (f: ts.Node) => boolean) {}

    /** The last parameter of `f`, where it's one that is read as a list. */
    of(f: ts.Node | undefined): ts.ParameterDeclaration | null {
        if (!f || !ts.isFunctionLike(f) || ts.isFunctionTypeNode(f) || !f.parameters.at(-1)?.dotDotDotToken || !this.files.has(f.getSourceFile()) || !this.isRead(f)) return null;
        const last = f.parameters.at(-1)!;
        if (!ts.isIdentifier(last.name) || !last.type || !listed(last.type)) return null;
        // (One with a decorator is called as it's written: by the page, or for another machine)
        if (ts.canHaveDecorators(f) && ts.getDecorators(f)?.length || this.isOverloaded(f)) return null;
        return (ts.isMethodDeclaration(f) || ts.isMethodSignature(f)) && !this.isEach(f) ? null : last;
    }

    /** What of the arguments of `call` is such a parameter's. Null where it takes none, or `...list` may be more than that. */
    in(call: ts.CallExpression | ts.NewExpression): Rest | null {
        const f = this.checker.getResolvedSignature(call)?.declaration, given = call.arguments ?? [];
        if (!f || ts.isJSDocSignature(f) || !this.of(f)) return null;
        const from = f.parameters.length - 1;
        return given.slice(0, from).some(ts.isSpreadElement) ? null : { from: Math.min(from, given.length), without: Math.max(0, from - given.length) };
    }

    /** Whether each method that `f` stands in for, or that stands in for it, has its list from the same place on: a call may run any of them. */
    private isEach(f: Method): boolean {
        const from = (m: Overridden): number => (ts.isMethodDeclaration(m) || ts.isMethodSignature(m)) && m.parameters.at(-1)?.dotDotDotToken ? m.parameters.length : 0;
        return [...this.overrides.of(f)].every(m => from(m) === from(f));
    }

    private isOverloaded(f: ts.SignatureDeclaration): boolean {
        const symbol = ts.isConstructorDeclaration(f) ? undefined : f.name && this.checker.getSymbolAtLocation(f.name);
        return (ts.isConstructorDeclaration(f) ? f.parent.members.filter(ts.isConstructorDeclaration) : symbol?.declarations ?? []).length > 1;
    }
}
