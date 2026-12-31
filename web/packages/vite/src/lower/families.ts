// Plain classes under a base class or an interface (`abstract class WolfState`, with a class for each state): which are of
// one family, whose objects the match keeps as one struct, and which of their methods a call runs for which of them.

import ts from "@typescript/typescript6";

/** A class, or an interface classes implement. */
export type Declared = ts.ClassDeclaration | ts.InterfaceDeclaration;
/** A method or a getter with its code. */
export type Bodied = ts.MethodDeclaration | ts.GetAccessorDeclaration;

export interface Group {
    /** Its classes and interfaces, each after those above it. */
    readonly nodes: readonly Declared[];
    /** What it's named for: the interface they implement, or the topmost class. */
    readonly root: Declared;
    /** The classes one can be made of, in the files' order: which one a value is of is its place here from 1, and 0 is null. */
    readonly kinds: readonly ts.ClassDeclaration[];
}

/** What a name after a dot runs of a plain class's: a method called, or a getter read. */
export interface Runs {
    /** What TypeScript says it is: a body, an abstract method, or an interface's. */
    readonly declared: ts.Node;
    /** The class or the interface of the family it's found in: where `declared` is, or what extends that interface. */
    readonly within: ts.Node;
    /** Each body it may run and the kinds that run it (none are named where the class is of no family). */
    readonly cases: readonly { readonly body: Bodied; readonly kinds: readonly number[] }[];
    /** A kind it may be of has none: an interface's `exit?()`. */
    readonly missing: boolean;
    /** The kinds that have a field of the name, where others have a getter. */
    readonly fields: readonly number[];
}

export class Families {
    private groups: Map<ts.Node, Group> | null = null;
    private readonly ups = new Map<ts.Node, ts.ClassDeclaration | null>();
    private readonly found = new Map<ts.Node, Runs | null>();
    private readonly typed = new Map<ts.Type, Map<Group, readonly number[]>>();

    /** `own`: the declaration of the game's own a symbol is, that the match may keep; `simulated`: the simulated classes. */
    constructor(private readonly checker: ts.TypeChecker, private readonly own: (symbol: ts.Symbol | undefined) => ts.Node | undefined,
                private readonly simulated: () => Iterable<ts.ClassDeclaration>, private readonly sources: readonly ts.SourceFile[]) {}

    /** The family of a class or an interface, or undefined for a class alone. */
    of(node: ts.Node | undefined): Group | undefined {
        if (!node) return undefined;
        return (this.groups ??= this.find()).get(node);
    }

    /** The plain class `node` extends. */
    above(node: ts.Node): ts.ClassDeclaration | undefined {
        if (!ts.isClassDeclaration(node)) return undefined;
        let up = this.ups.get(node);
        if (up === undefined) {
            const written = heritage(node, ts.SyntaxKind.ExtendsKeyword)[0];
            const to = written && this.own(this.checker.getSymbolAtLocation(written.expression));
            this.ups.set(node, up = to && ts.isClassDeclaration(to) && to !== node ? to : null);
        }
        return up ?? undefined;
    }

    /** `node` and the classes above it. */
    chain(node: ts.ClassDeclaration): ts.ClassDeclaration[] {
        const out: ts.ClassDeclaration[] = [];
        for (let at: ts.ClassDeclaration | undefined = node; at && !out.includes(at); at = this.above(at)) out.push(at);
        return out;
    }

    /** The kinds of `group` that are `node` or a class under it. */
    kindsUnder(node: ts.Node, group: Group): number[] {
        return group.kinds.flatMap((kind, i) => this.chain(kind).includes(node as ts.ClassDeclaration) ? [i + 1] : []);
    }

    /** What the name `name` (`tick`, in `this.state.tick(this)`) runs, or undefined where it is no method or getter of a plain class. */
    runs(name: ts.Node): Runs | undefined {
        let runs = this.found.get(name);
        if (runs === undefined) this.found.set(name, runs = this.look(name) ?? null);
        return runs ?? undefined;
    }

    private look(name: ts.Node): Runs | undefined {
        const all = this.checker.getSymbolAtLocation(name)?.declarations ?? [];
        const isMethod = (d: ts.Node): d is Bodied | ts.MethodSignature => ts.isMethodDeclaration(d) || ts.isGetAccessor(d) || ts.isMethodSignature(d);
        const declared = all.find(d => isMethod(d) && !ts.isMethodSignature(d) && !!d.body) ?? all.find(isMethod)
            ?? all.find(d => ts.isPropertySignature(d) || ts.isPropertyDeclaration(d) && has(d, ts.ModifierFlags.Abstract));
        if (!declared || !ts.isClassDeclaration(declared.parent) && !ts.isInterfaceDeclaration(declared.parent)) return undefined;
        const alone = (): Runs | undefined => bodied(declared) ? { declared, within: declared.parent, cases: [{ body: declared, kinds: [] }], missing: false, fields: [] } : undefined;
        const on = ts.isPropertyAccessExpression(name.parent) && name.parent.name === name ? bare(name.parent.expression) : undefined;
        let within: ts.Node = declared.parent, group = this.of(within);
        if (!group && on && ts.isInterfaceDeclaration(within)) { // interface Step extends Named, whose title() Named has
            const to = this.own(this.checker.getNonNullableType(this.checker.getTypeAtLocation(on)).getSymbol());
            if (to && ts.isInterfaceDeclaration(to) && this.faces(to).has(within)) group = this.of(within = to);
        }
        if (!group || has(declared as ts.Declaration, ts.ModifierFlags.Static)) return alone();
        if (on?.kind === ts.SyntaxKind.SuperKeyword) return alone();
        const kinds = !on ? group.kinds.map((_, i) => i + 1) : on.kind === ts.SyntaxKind.ThisKeyword ? this.kindsUnder(classAround(on) ?? declared.parent, group)
            : this.kindsOf(this.checker.getTypeAtLocation(on), group);
        const called = (name as ts.Identifier).text, bodies = new Map<Bodied, number[]>();
        const fields: number[] = [];
        let missing = false;
        for (const kind of kinds) {
            const member = this.member(group.kinds[kind - 1]!, called);
            if (bodied(member)) bodies.set(member, [...bodies.get(member) ?? [], kind]);
            else if (member) fields.push(kind);
            else missing = true;
        }
        if (!isMethod(declared) && !bodies.size) return undefined; // Each has it as a field
        return { declared, within, cases: [...bodies].map(([body, kinds]) => ({ body, kinds })), missing, fields };
    }

    /** What an object of `kind` has as `name`: a method, a getter or a field, its own or the nearest above it. */
    private member(kind: ts.ClassDeclaration, name: string): ts.ClassElement | ts.ParameterDeclaration | undefined {
        for (const at of this.chain(kind)) {
            for (const m of at.members) {
                if (ts.isConstructorDeclaration(m)) {
                    const kept = m.parameters.find(p => ts.isIdentifier(p.name) && p.name.text === name && ts.getModifiers(p)?.length);
                    if (kept) return kept;
                } else if (m.name && ts.isIdentifier(m.name) && m.name.text === name && !has(m, ts.ModifierFlags.Static | ts.ModifierFlags.Abstract)
                    && !((ts.isMethodDeclaration(m) || ts.isGetAccessor(m)) && !m.body) && !ts.isSetAccessor(m)) return m;
            }
        }
        return undefined;
    }

    /**
     * The kinds of `group` a value of TypeScript's `type` may be of: those under its class, and any TypeScript takes for
     * one, as it does a class with the same members.
     */
    private kindsOf(type: ts.Type, group: Group): readonly number[] {
        type = this.checker.getNonNullableType(type);
        let known = this.typed.get(type);
        if (!known) this.typed.set(type, known = new Map());
        let kinds = known.get(group);
        if (!kinds) {
            known.set(group, kinds = group.kinds.flatMap((kind, i) =>
                this.checker.isTypeAssignableTo(this.checker.getTypeAtLocation(kind), type) ? [i + 1] : []));
        }
        return kinds;
    }

    /** The interfaces `node` names after `implements`, or after an interface's `extends`, and those above them. */
    faces(node: Declared, out = new Set<ts.InterfaceDeclaration>()): Set<ts.InterfaceDeclaration> {
        for (const written of heritage(node, ts.isClassDeclaration(node) ? ts.SyntaxKind.ImplementsKeyword : ts.SyntaxKind.ExtendsKeyword)) {
            const to = this.own(this.checker.getSymbolAtLocation(written.expression));
            if (!to || !ts.isInterfaceDeclaration(to) || out.has(to)) continue;
            out.add(to);
            this.faces(to, out);
        }
        return out;
    }

    /** The interfaces that some object literal is one of, and those above them. */
    private written(files: readonly ts.SourceFile[]): ReadonlySet<ts.Node> {
        const found = new Set<ts.Node>(), visit = (n: ts.Node): void => {
            const type = ts.isObjectLiteralExpression(n) ? this.checker.getContextualType(n) : undefined, one = type && this.checker.getNonNullableType(type);
            for (const t of one ? one.isUnion() ? one.types : [one] : []) {
                const face = this.own(t.getSymbol());
                if (face && ts.isInterfaceDeclaration(face)) for (const f of [face, ...this.faces(face)]) found.add(f);
            }
            ts.forEachChild(n, visit);
        };
        files.forEach(visit);
        return found;
    }

    /**
     * Every family: classes that extend one another, or implement an interface that the match's code names as a type (one
     * only the page's code names is no reason to keep its classes as one); and a class alone that may be null
     * (`shape: Shape | null`), which needs to say so as they do. An interface with no methods that an object is written
     * for, `{ area: 1 }`, is a struct's fields, and no family.
     */
    private find(): Map<ts.Node, Group> {
        const groups = new Map<ts.Node, Group>();
        const files = this.sources.filter(f => !f.isDeclarationFile).sort((a, b) => a.fileName < b.fileName ? -1 : a.fileName > b.fileName ? 1 : 0);
        const classes: ts.ClassDeclaration[] = [], faces: ts.InterfaceDeclaration[] = [], names = new Set<string>();
        for (const file of files) {
            for (const node of file.statements) {
                if (!ts.isClassDeclaration(node) && !ts.isInterfaceDeclaration(node) || !node.name || this.own(this.checker.getSymbolAtLocation(node.name)) !== node) continue;
                if (ts.isClassDeclaration(node)) classes.push(node);
                else faces.push(node);
            }
        }
        if (!classes.length) return groups;
        const said = new Set(classes.flatMap(c => [...this.faces(c)])), data = new Set(faces.filter(f => ![f, ...this.faces(f)].some(n => n.members.some(ts.isMethodSignature))));
        const written = [...data].some(face => said.has(face)) ? this.written(files) : data;
        for (const face of data) if (!said.has(face) || written.has(face)) faces.splice(faces.indexOf(face), 1);
        for (const node of [...classes, ...faces]) names.add(node.name!.text);
        for (const file of files) {
            for (const node of file.statements) {
                if (!ts.isImportDeclaration(node) || !node.importClause) continue; // import { WolfState as State }, or its default by any name
                if (node.importClause.name) names.add(node.importClause.name.text);
                const named = node.importClause.namedBindings;
                if (named && ts.isNamedImports(named)) for (const e of named.elements) if (e.propertyName) names.add(e.name.text);
            }
        }
        const under = new Map<ts.Node, ts.ClassDeclaration[]>();
        for (const cls of classes) {
            for (const up of [this.above(cls), ...this.faces(cls)]) if (up) under.set(up, [...under.get(up) ?? [], cls]);
        }
        // What the match's code names, itself or through the classes it names
        const reached = new Set<ts.Node>(), held = new Set<ts.Node>(), nullable = new Set<ts.Node>(), next: ts.Node[] = [...this.simulated()];
        const reach = (node: ts.Node): void => {
            if (reached.has(node)) return;
            reached.add(node);
            if (ts.isClassDeclaration(node)) next.push(node);
            const up = this.above(node);
            if (up) reach(up);
            for (const cls of under.get(node) ?? []) reach(cls);
        };
        const visit = (n: ts.Node): void => {
            if (ts.isHeritageClause(n)) return;
            if (ts.isIdentifier(n)) {
                const to = names.has(n.text) ? this.own(this.checker.getSymbolAtLocation(n)) : undefined;
                if (!to || !ts.isClassDeclaration(to) && !ts.isInterfaceDeclaration(to)) return;
                if (ts.isInterfaceDeclaration(to)) held.add(to);
                reach(to);
                return;
            }
            if (ts.isUnionTypeNode(n) && n.types.some(isNull)) {
                for (const t of n.types) {
                    const to = ts.isTypeReferenceNode(t) ? this.own(this.checker.getSymbolAtLocation(t.typeName)) : undefined;
                    if (to && ts.isClassDeclaration(to)) nullable.add(to);
                }
            }
            ts.forEachChild(n, visit);
        };
        for (let at = next.pop(); at; at = next.pop()) ts.forEachChild(at, visit);

        const sets = new Map<Declared, Set<Declared>>();
        const join = (a: Declared, b: Declared): void => {
            const into = sets.get(a) ?? new Set([a]), from = sets.get(b) ?? new Set([b]);
            for (const n of from) into.add(n);
            for (const n of into) sets.set(n, into);
        };
        for (const cls of classes) {
            const up = this.above(cls);
            if (up) join(up, cls);
            for (const face of this.faces(cls)) if (held.has(face) && faces.includes(face)) join(face, cls);
            if (nullable.has(cls) && !sets.has(cls)) sets.set(cls, new Set([cls]));
        }
        const order = new Map<ts.Node, number>([...faces, ...classes].map((n, i) => [n, i]));
        const depth = (n: Declared) => ts.isClassDeclaration(n) ? this.chain(n).length : 0;
        for (const set of new Set(sets.values())) {
            const nodes = [...set].sort((a, b) => depth(a) - depth(b) || order.get(a)! - order.get(b)!);
            const group: Group = {
                nodes, root: nodes.find(n => ts.isInterfaceDeclaration(n) && ![...this.faces(n)].some(f => set.has(f))) ?? nodes[0]!,
                kinds: classes.filter(c => set.has(c) && !has(c, ts.ModifierFlags.Abstract)),
            };
            for (const n of nodes) groups.set(n, group);
        }
        return groups;
    }
}

/** The types after a class's `extends` or `implements`. */
function heritage(node: Declared, token: ts.SyntaxKind): readonly ts.ExpressionWithTypeArguments[] {
    return node.heritageClauses?.find(h => h.token === token)?.types ?? [];
}

/** `null` as a type. */
export function isNull(node: ts.TypeNode): boolean {
    return ts.isLiteralTypeNode(node) && node.literal.kind === ts.SyntaxKind.NullKeyword;
}

function has(node: ts.Declaration, flags: ts.ModifierFlags): boolean {
    return (ts.getCombinedModifierFlags(node) & flags) !== 0;
}

function bodied(node: ts.Node | undefined): node is Bodied {
    return !!node && (ts.isMethodDeclaration(node) || ts.isGetAccessor(node)) && !!node.body;
}

function bare(node: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(node) || ts.isNonNullExpression(node)) node = node.expression;
    return node;
}

/** The class whose method `node` is written in. */
function classAround(node: ts.Node): ts.ClassDeclaration | undefined {
    while (node && !ts.isClassDeclaration(node)) node = node.parent;
    return node;
}
