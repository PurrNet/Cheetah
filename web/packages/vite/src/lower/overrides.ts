/** Which members of the classes and interfaces stand in for each other: a call may run any of them, so they take and give the same. */
import ts from "@typescript/typescript6";

export type Overridden = ts.MethodDeclaration | ts.MethodSignature | ts.GetAccessorDeclaration | ts.PropertyDeclaration | ts.PropertySignature;

export class Overrides {
    /** Every member of the files by its name, looked for once. */
    private named: Map<string, Overridden[]> | null = null;
    /** Of each name that was asked for: what each member of it is one of. */
    private readonly families = new Map<string, ReadonlyMap<Overridden, ReadonlySet<Overridden>>>();
    private readonly ups = new Map<ts.Node, ReadonlySet<ts.Node>>();

    constructor(private readonly checker: ts.TypeChecker, private readonly files: ReadonlySet<ts.SourceFile>) {}

    /** `m`, and all that it stands in for or that stand in for it. */
    of(m: Overridden): ReadonlySet<Overridden> {
        const name = nameOf(m);
        let families = this.families.get(name);
        if (!families) this.families.set(name, families = this.familiesOf(this.members(name)));
        return families.get(m) ?? new Set([m]);
    }

    /** The one of them that stands in for no other. */
    top(m: Overridden): Overridden {
        const all = [...this.of(m)], up = this.above(m.parent);
        return all.find(o => up.has(o.parent) && !all.some(p => this.above(o.parent).has(p.parent))) ?? m;
    }

    /** Those of `all`, members of one name, that stand in for each other, in one set each. */
    private familiesOf(all: readonly Overridden[]): ReadonlyMap<Overridden, ReadonlySet<Overridden>> {
        const of = new Map<ts.Node, Overridden[]>(), family = new Map<Overridden, Set<Overridden>>();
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

    private members(name: string): readonly Overridden[] {
        if (!this.named) {
            const named = this.named = new Map<string, Overridden[]>(), visit = (n: ts.Node): void => {
                if (ts.isMethodDeclaration(n) || ts.isMethodSignature(n) || ts.isGetAccessorDeclaration(n) || ts.isPropertyDeclaration(n) || ts.isPropertySignature(n)) {
                    const own = nameOf(n), had = named.get(own);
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
    private above(of: ts.Node): ReadonlySet<ts.Node> {
        let found = this.ups.get(of);
        if (!found) this.ups.set(of, found = this.find(of, new Set<ts.Node>()));
        return found;
    }

    private find(of: ts.Node, found: Set<ts.Node>): ReadonlySet<ts.Node> {
        for (const h of (of as ts.ClassLikeDeclaration | ts.InterfaceDeclaration).heritageClauses ?? []) for (const { expression } of h.types) {
            let symbol = this.checker.getSymbolAtLocation(expression);
            if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
            for (const d of symbol?.declarations ?? []) if (!found.has(d)) this.find(d, found.add(d));
        }
        return found;
    }
}

/** Its name, and whether it's the class's own: `static make()` stands in for no `make()`. */
function nameOf(m: Overridden): string {
    return `${ts.canHaveModifiers(m) && ts.getCombinedModifierFlags(m) & ts.ModifierFlags.Static ? "static " : ""}${m.name.getText()}`;
}
