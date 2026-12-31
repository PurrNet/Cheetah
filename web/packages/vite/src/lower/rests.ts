/**
 * `add(first: i32, ...more: i32[])` is read as `add(first: i32, more: i32[])`, and `this.add(1, 2, 3)` as `this.add(1, [2, 3])`:
 * a function of the match takes a list as it is, and JavaScript makes a new one for each call too (rewritten.ts).
 */
import ts from "@typescript/typescript6";
import { listed } from "./literals.js";

/** What follows a call's own arguments, or is around the last of them, as a list. */
export interface Rest {
    /** Which argument is the list's first. */
    readonly from: number;
    /** How many before it the call leaves out: `f()` of `f(a?: i32, ...more: i32[])`. */
    readonly without: number;
}

type Method = ts.MethodDeclaration | ts.MethodSignature;

export class Rests {
    /** Every method of the files by its name, looked for once. */
    private named: Map<string, Method[]> | null = null;
    /** Of each name that was asked for: what each method of it is one of (families). */
    private readonly families = new Map<string, ReadonlyMap<Method, ReadonlySet<Method>>>();

    /** `files`: those written again for the match. `isRead`: whether the function `f` in one is, with all its calls. */
    constructor(private readonly checker: ts.TypeChecker, private readonly files: ReadonlySet<ts.SourceFile>, private readonly isRead: (f: ts.Node) => boolean) {}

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
        const from = (m: Method): number => m.parameters.at(-1)?.dotDotDotToken ? m.parameters.length : 0, name = f.name.getText();
        let families = this.families.get(name);
        if (!families) this.families.set(name, families = this.familiesOf(this.methods(name)));
        return [...families.get(f) ?? []].every(m => from(m) === from(f));
    }

    /** Those of `all`, methods of one name, that stand in for each other, in one set each. */
    private familiesOf(all: readonly Method[]): ReadonlyMap<Method, ReadonlySet<Method>> {
        const of = new Map<ts.Node, Method[]>(), family = new Map<Method, Set<Method>>();
        for (const m of all) {
            of.set(m.parent, [...of.get(m.parent) ?? [], m]);
            family.set(m, new Set([m]));
        }
        for (const m of all) for (const up of this.above(m.parent)) for (const other of of.get(up) ?? []) {
            const one = family.get(m)!, more = family.get(other)!, [into, from] = one.size < more.size ? [more, one] : [one, more];
            if (one !== more) for (const each of from) family.set(each, into.add(each));
        }
        return family;
    }

    private methods(name: string): readonly Method[] {
        if (!this.named) {
            const named = this.named = new Map<string, Method[]>(), visit = (n: ts.Node): void => {
                if (ts.isMethodDeclaration(n) || ts.isMethodSignature(n)) {
                    const own = n.name.getText(), had = named.get(own);
                    if (had) had.push(n);
                    else named.set(own, [n]);
                }
                ts.forEachChild(n, visit);
            };
            for (const file of this.files) visit(file);
        }
        return this.named.get(name) ?? [];
    }

    /** What the class or interface `of` is one of too: all that it extends and implements. */
    private above(of: ts.Node, found = new Set<ts.Node>()): ReadonlySet<ts.Node> {
        for (const h of (of as ts.ClassLikeDeclaration | ts.InterfaceDeclaration).heritageClauses ?? []) for (const { expression } of h.types) {
            let symbol = this.checker.getSymbolAtLocation(expression);
            if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
            for (const d of symbol?.declarations ?? []) if (!found.has(d)) this.above(d, found.add(d));
        }
        return found;
    }

    private isOverloaded(f: ts.SignatureDeclaration): boolean {
        const symbol = ts.isConstructorDeclaration(f) ? undefined : f.name && this.checker.getSymbolAtLocation(f.name);
        return (ts.isConstructorDeclaration(f) ? f.parent.members.filter(ts.isConstructorDeclaration) : symbol?.declarations ?? []).length > 1;
    }
}
