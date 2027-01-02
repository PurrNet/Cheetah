/**
 * Objects whose type has no name: `spots: { x: number; y: number }[]`, `const best = { of: null, far: 9 }`, `return { min, max };`.
 * The match's structs have names, so the lowering reads each such type as one that is declared (rewritten.ts), `Object_x_y`.
 * Objects that the code gives to each other have one type, which TypeScript tells: the type of a value has the `{ ... }` that made
 * it. One that is given to a type of the game's own is of that type, and a field is a whole number where all that it gets is.
 */
import ts from "@typescript/typescript6";
import { outer } from "./changes.js";
import { FRAMEWORK, libraryType } from "./helpers.js";
import { isReplaced, returnsOf } from "./sharing.js";
import { Whole, WHOLE, type Filled } from "./whole.js";

const I32 = 'import("@purrnet/cheetah").i32';
const KEPT: ReadonlySet<ts.SyntaxKind> = new Set([ts.SyntaxKind.EqualsToken, ts.SyntaxKind.PlusEqualsToken, ts.SyntaxKind.MinusEqualsToken, ts.SyntaxKind.AsteriskEqualsToken]);
const SAME: ReadonlySet<ts.SyntaxKind> = new Set([ts.SyntaxKind.EqualsEqualsToken, ts.SyntaxKind.EqualsEqualsEqualsToken, ts.SyntaxKind.ExclamationEqualsToken, ts.SyntaxKind.ExclamationEqualsEqualsToken]);
const EITHER: ReadonlySet<ts.SyntaxKind> = new Set([ts.SyntaxKind.QuestionQuestionToken, ts.SyntaxKind.BarBarToken, ts.SyntaxKind.AmpersandAmpersandToken]);
/** The types that hold others, which `text` can write with the names of those. */
const HOLDS = /^(?:Readonly)?(?:Map|Set)$/;

/** A field of such a type: what it's written as, and by whom. */
interface Field {
    readonly name: string;
    readonly text: string;
    readonly maybe: boolean;
    readonly from: ts.Node;
}

/** Such a type, declared at the end of the first file that has one. */
export interface Shape {
    readonly name: string;
    readonly file: ts.SourceFile;
    /** What is said of it. */
    readonly said: string;
    readonly fields: readonly Field[];
    /** The game's own type that it is. */
    readonly own?: ts.Type;
}

type Nameless = ts.ObjectLiteralExpression | ts.TypeLiteralNode;

/** Objects and written types that the code gives to each other. */
interface Group {
    in: Group | null;
    readonly made: ts.ObjectLiteralExpression[];
    readonly types: ts.TypeLiteralNode[];
    /** The game's own types that one of them is given to. */
    readonly asked: Set<ts.Type>;
    /** ...and those that one is a copy of, with other values: `{ ...slot, count: 1 }`. */
    readonly like: Set<ts.Type>;
    /** Whether one is given to a library's, or has what no struct has: `{ get n() { ... } }`. */
    theirs: boolean;
    /** What each field gets: where it's made, and what is written to it later. Null for one that something untold is written to. */
    readonly values: Map<string, Filled | null>;
    shape: Shape | null | undefined;
}

export class Objects {
    private readonly shapes = new Map<string, Shape>();
    private readonly nodes = new Map<ts.TypeLiteralNode, Shape | null>();
    private readonly groups = new Map<Nameless, Group>();
    private readonly linked = new Map<ts.Type, Set<ts.Type>>();
    private readonly whole: Whole;
    /** The constants outside the classes that the match reads, and what of them it reads by a key, and whole. */
    private readonly outer = new Set<ts.Node>();
    private readonly tables = new Set<ts.Node>();
    private readonly wholes = new Set<ts.Node>();
    /** The object types with no name that the match's code says, and the types of the game's that it names. */
    private readonly asked = new Set<ts.TypeLiteralNode>();
    private readonly named = new Set<ts.Node>();
    private looked = false;

    /** `files`: those that are read so. `isMatchs`: whether a place in them is the match's, and `isPages` whether it begins what is the page's. */
    constructor(private readonly checker: ts.TypeChecker, private readonly files: ReadonlySet<ts.SourceFile>, private readonly isMatchs: (node: ts.Node) => boolean,
                private readonly isPages: (node: ts.Node) => boolean, private readonly isTaken: (name: string) => boolean) {
        this.whole = new Whole(checker, undefined, undefined, undefined, field => this.filled(field));
    }

    // ---------------------------------------------------------------------------------------------------- what is given to what

    /** Every object and type of those files, before the first is written. */
    private look(): void {
        if (this.looked) return;
        this.looked = true;
        const later: ts.VariableDeclaration[] = [], sets: [ts.PropertyAccessExpression, ts.Expression | null][] = [];
        const visit = (n: ts.Node, mine: boolean): void => {
            if (this.isPages(n)) mine = false;
            else if (!mine && (ts.isClassLike(n) || ts.isFunctionLike(n) && this.isMatchs(n))) mine = true;
            if (mine) this.linksOf(n, sets, later);
            ts.forEachChild(n, child => visit(child, mine));
        };
        for (const file of this.files) visit(file, false);
        for (const { type, initializer } of later) { // (Which grows as it goes)
            if (type) visit(type, true);
            if (!this.isMade(initializer!)) visit(initializer!, true);
        }
        for (const [place, value] of sets) {
            for (const of of this.namelessIn(this.checker.getTypeAtLocation(place.expression))) this.put(of, place.name.text, value);
        }
        for (const made of this.tables) { // (Its objects have one type, as each may be read there)
            const start = ts.isVariableDeclaration(made) || ts.isPropertyAssignment(made) ? this.tableOf(made.initializer) : null;
            for (const p of start?.properties ?? []) this.link(this.checker.getTypeAtLocation((start!.properties[0] as ts.PropertyAssignment).initializer), this.checker.getTypeAtLocation((p as ts.PropertyAssignment).initializer));
        }
        for (const node of this.asked) this.typed(node);
        for (const group of [...this.groups.values()]) this.shapeOf(group);
    }

    /** What `n`, which is the match's, gives to what. `later`: the constants outside the classes that it reads. */
    private linksOf(n: ts.Node, sets: [ts.PropertyAccessExpression, ts.Expression | null][], later: ts.VariableDeclaration[]): void {
        const { checker } = this, typeOf = (e: ts.Node): ts.Type => checker.getTypeAtLocation(e);
        if (ts.isTypeNode(n)) this.typesIn(n);
        if (ts.isIdentifier(n)) this.reads(n, later);
        if (ts.isFunctionLike(n) && !n.type && "body" in n && n.body) for (const e of returnsOf(n)) this.link(checker.getSignatureFromDeclaration(n)!.getReturnType(), typeOf(e));
        if (ts.isClassLike(n)) this.inherits(n);
        if (!ts.isExpression(n) || ts.isIdentifier(n) && (n.parent as ts.NamedDeclaration).name === n && !ts.isShorthandPropertyAssignment(n.parent)) return;
        if (ts.isObjectLiteralExpression(n)) {
            if (isPattern(n)) return;
            if (n.properties.length) this.takes(n);
        } else if (ts.isConditionalExpression(n)) this.link(typeOf(n), typeOf(n.whenTrue)).link(typeOf(n), typeOf(n.whenFalse));
        else if (ts.isArrayLiteralExpression(n)) {
            const of = this.itemOf(typeOf(n));
            if (of) for (const e of n.elements) this.link(of, ts.isSpreadElement(e) ? this.itemOf(typeOf(e.expression)) ?? of : typeOf(e));
        } else if (ts.isBinaryExpression(n)) {
            const { left, right, operatorToken: { kind } } = n;
            if (SAME.has(kind)) this.link(typeOf(left), typeOf(right));
            else if (EITHER.has(kind)) this.link(typeOf(n), typeOf(right)).link(typeOf(n), typeOf(left));
            else if (kind >= ts.SyntaxKind.FirstAssignment && kind <= ts.SyntaxKind.LastAssignment) this.setsIn(left, KEPT.has(kind) ? right : null, sets);
        }
        // (TypeScript gives the `slot` of `{ ...slot, n: 1 }` the type of the whole)
        const asked = ts.isExpressionStatement(n.parent) || ts.isPropertyAccessExpression(n.parent) || ts.isSpreadAssignment(n.parent) || ts.isSpreadElement(n.parent) ? undefined : checker.getContextualType(n);
        if (asked) this.link(typeOf(n), asked);
    }

    /** The object types in `node`, which the match says, and in what the types of the game's that it names are. */
    private typesIn(node: ts.Node): void {
        if (ts.isTypeLiteralNode(node)) this.asked.add(node);
        let symbol = ts.isTypeReferenceNode(node) ? this.checker.getSymbolAtLocation(node.typeName) : ts.isExpressionWithTypeArguments(node) ? this.checker.getSymbolAtLocation(node.expression) : undefined;
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        for (const made of symbol?.declarations ?? []) {
            if (!ts.isInterfaceDeclaration(made) && !ts.isTypeAliasDeclaration(made) || this.named.has(made) || !this.files.has(made.getSourceFile())) continue;
            this.named.add(made);
            this.typesIn(made);
        }
        ts.forEachChild(node, n => this.typesIn(n));
    }

    /** Whether `start` is what one of our functions makes of what it's given: `defineEntity({ state: Runner })`. */
    private isMade(start: ts.Expression): boolean {
        const runs = ts.isCallExpression(start) ? this.checker.getResolvedSignature(start)?.declaration : undefined;
        return !!runs && FRAMEWORK.test(runs.getSourceFile().fileName);
    }

    /** The constant outside the classes that `name` reads is the match's too, and what it starts as. */
    private reads(name: ts.Identifier, later: ts.VariableDeclaration[]): void {
        let symbol = ts.isShorthandPropertyAssignment(name.parent) ? this.checker.getShorthandAssignmentValueSymbol(name.parent) : this.checker.getSymbolAtLocation(name);
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        const made = symbol?.valueDeclaration;
        if (!made || !ts.isVariableDeclaration(made) || !made.initializer || !ts.isVariableStatement(made.parent.parent) || !this.files.has(made.getSourceFile())) return;
        for (let up: ts.Node = made.parent; !ts.isSourceFile(up); up = up.parent) if (ts.isFunctionLike(up) || ts.isClassLike(up)) return;
        // (STATS[kind] and CONFIG.stats[kind], and `const limits = LIMITS;`)
        let at: ts.Node = name, whole: ts.Node | undefined = made;
        while (ts.isPropertyAccessExpression(at.parent) && at.parent.expression === at) whole = this.checker.getSymbolAtLocation((at = at.parent as ts.PropertyAccessExpression).name)?.valueDeclaration;
        const { parent: by } = at;
        if (whole && ts.isElementAccessExpression(by) && by.expression === at && !ts.isStringLiteralLike(by.argumentExpression) && !ts.isNumericLiteral(by.argumentExpression)
            && !ts.isPropertyAccessExpression(outer(by).parent)) this.tables.add(whole);
        const isPart = ts.isPropertyAccessExpression(by) || ts.isElementAccessExpression(by) || ts.isSpreadAssignment(by) || ts.isTypeQueryNode(by) || ts.isVariableDeclaration(by) && !ts.isIdentifier(by.name);
        if (whole && !isPart) this.wholes.add(whole);
        if (this.outer.has(made)) return;
        this.outer.add(made);
        later.push(made);
    }

    /** `{ rat: { hp: 3 }, orc: { hp: 9 } }`, where each has the same fields. */
    private tableOf(start: ts.Expression | undefined): ts.ObjectLiteralExpression | null {
        if (!start || !ts.isObjectLiteralExpression(start) || !start.properties.length) return null;
        const fields = (o: ts.ObjectLiteralExpression): string => o.properties.map(p => p.name?.getText() ?? "...").sort().join();
        const all = start.properties.map(p => ts.isPropertyAssignment(p) && !ts.isComputedPropertyName(p.name) && ts.isObjectLiteralExpression(p.initializer) ? fields(p.initializer) : null);
        return all[0] && all.every(f => f === all[0]) ? start : null;
    }

    /** What a class's own members give in place of those above it. */
    private inherits(cls: ts.ClassLikeDeclaration): void {
        for (const above of cls.heritageClauses?.flatMap(h => h.types) ?? []) {
            const of = this.checker.getTypeAtLocation(above);
            for (const m of cls.members) {
                const name = m.name && (ts.isIdentifier(m.name) || ts.isPrivateIdentifier(m.name)) ? m.name.text : null, theirs = name && of.getProperty(name);
                if (theirs) this.link(this.checker.getTypeAtLocation(m), this.checker.getTypeOfSymbolAtLocation(theirs, m));
            }
        }
    }

    private itemOf(type: ts.Type): ts.Type | null {
        type = this.checker.getNonNullableType(type);
        return this.checker.isArrayType(type) ? this.checker.getTypeArguments(type as ts.TypeReference)[0]! : null;
    }

    /** One of `a` is given to `b`, or both to one: what each has at one place is of one type. */
    private link(a: ts.Type, b: ts.Type): this {
        a = this.checker.getNonNullableType(a);
        b = this.checker.getNonNullableType(b);
        if (isPromise(a) !== isPromise(b)) { // (What an async method returns)
            const [of] = this.partsOf(isPromise(a) ? a : b);
            return of ? this.link(of, isPromise(a) ? b : a) : this;
        }
        const PLAIN = ts.TypeFlags.Any | ts.TypeFlags.Unknown | ts.TypeFlags.Never | ts.TypeFlags.TypeParameter | ts.TypeFlags.StringLike | ts.TypeFlags.NumberLike | ts.TypeFlags.BooleanLike | ts.TypeFlags.Void;
        if (a === b || (a.flags | b.flags) & PLAIN) return this;
        const had = this.linked.get(a) ?? new Set<ts.Type>();
        if (had.has(b)) return this;
        this.linked.set(a, had.add(b));
        if (a.isUnion() || b.isUnion()) {
            for (const one of a.isUnion() ? a.types : [a]) for (const other of b.isUnion() ? b.types : [b]) this.link(one, other);
            return this;
        }
        const nodes = [this.nodeOf(a), this.nodeOf(b)], [one, other] = nodes;
        if (one && other) this.join(one, other);
        else if (one || other) {
            const node = (one ?? other)!, by = one ? b : a, made = (by.aliasSymbol ?? by.getSymbol())?.declarations?.[0];
            if (this.isGames(by)) this.groupOf(node).asked.add(by);
            else if (made && (ts.isInterfaceDeclaration(made) || ts.isTypeAliasDeclaration(made))) return this.isTheirs(one ? a : b);
        } else {
            const theirs = this.partsOf(b);
            this.partsOf(a).forEach((t, i) => theirs[i] && this.link(t, theirs[i]!));
            const [f, g] = [a.getCallSignatures()[0], b.getCallSignatures()[0]];
            if (f && g) {
                this.link(f.getReturnType(), g.getReturnType());
                f.parameters.forEach((p, i) => { const q = g.parameters[i]; if (q?.valueDeclaration && p.valueDeclaration) this.link(this.checker.getTypeOfSymbol(p), this.checker.getTypeOfSymbol(q)); });
            }
            return this;
        }
        for (const p of a.getProperties()) {
            const q = b.getProperty(p.name);
            if (q) this.link(this.checker.getTypeOfSymbol(p), this.checker.getTypeOfSymbol(q));
        }
        return this;
    }

    /** What a list, a Map or a Promise holds. */
    private partsOf(type: ts.Type): readonly ts.Type[] {
        const isOne = this.checker.isArrayType(type) || HOLDS.test(type.getSymbol()?.name ?? "") || isPromise(type);
        return isOne ? this.checker.getTypeArguments(type as ts.TypeReference) : [];
    }

    /** `type`, and every nameless one in it, is a library's to read. */
    private isTheirs(type: ts.Type): this {
        for (const node of this.namelessIn(type)) {
            const group = this.groupOf(node);
            if (group.theirs) continue;
            group.theirs = true;
            for (const p of type.getProperties()) this.isTheirs(this.checker.getTypeOfSymbol(p));
        }
        return this;
    }

    private groupOf(node: Nameless): Group {
        let group = this.groups.get(node);
        if (!group) this.groups.set(node, group = { in: null, made: [], types: ts.isTypeLiteralNode(node) ? [node] : [], asked: new Set(), like: new Set(), theirs: false, values: new Map(), shape: undefined });
        while (group.in) group = group.in;
        return group;
    }

    private join(one: Nameless, other: Nameless): void {
        const a = this.groupOf(one), b = this.groupOf(other);
        if (a === b) return;
        b.in = a;
        a.made.push(...b.made);
        a.types.push(...b.types);
        for (const type of b.asked) a.asked.add(type);
        for (const type of b.like) a.like.add(type);
        a.theirs ||= b.theirs;
        for (const [name, all] of b.values) {
            const had = a.values.get(name);
            a.values.set(name, had === undefined ? all : had && all && [...had, ...all]);
        }
    }

    /** The field `name` of `of` gets `value`: null for what isn't told. */
    private put(of: Nameless, name: string, value: ts.Expression | ts.Symbol | null): void {
        const { values } = this.groupOf(of), had = values.get(name);
        values.set(name, value === null || had === null ? null : [...had ?? [], value]);
    }

    /** The fields that `place = value` sets, each with what it gets: null for one that isn't told. */
    private setsIn(place: ts.Expression, value: ts.Expression | null, sets: [ts.PropertyAccessExpression, ts.Expression | null][]): void {
        while (ts.isParenthesizedExpression(place) || ts.isNonNullExpression(place)) place = place.expression;
        if (ts.isPropertyAccessExpression(place)) sets.push([place, value]);
        else if (ts.isArrayLiteralExpression(place)) for (const e of place.elements) this.setsIn(ts.isSpreadElement(e) ? e.expression : e, null, sets);
        else if (ts.isObjectLiteralExpression(place)) for (const p of place.properties) if (ts.isPropertyAssignment(p)) this.setsIn(p.initializer, null, sets);
    }

    /** What the object `node` gives its fields. */
    private takes(node: ts.ObjectLiteralExpression): void {
        this.groupOf(node).made.push(node);
        for (const p of node.properties) {
            if (ts.isSpreadAssignment(p)) {
                const of = this.checker.getNonNullableType(this.checker.getTypeAtLocation(p.expression));
                if (this.isGames(of)) this.groupOf(node).like.add(of);
                for (const f of of.getProperties()) if (!isReplaced(p, f.name)) this.put(node, f.name, f);
            }
            else if (ts.isComputedPropertyName(p.name!) || ts.isAccessor(p) || ts.isMethodDeclaration(p)) this.groupOf(node).theirs = true;
            else this.put(node, (p.name as ts.Identifier).text, ts.isPropertyAssignment(p) ? p.initializer : ts.isShorthandPropertyAssignment(p) ? this.checker.getShorthandAssignmentValueSymbol(p) ?? null : null);
        }
    }

    /** What the field `field` gets, where it's one of an object's that says no type. */
    private filled(field: ts.Symbol): Filled | null {
        const node = field.valueDeclaration?.parent;
        if (!this.looked || !node || !ts.isObjectLiteralExpression(node)) return null;
        const group = this.groupOf(node);
        return group.asked.size || group.types.length ? null : group.values.get(field.name) ?? null;
    }

    // ---------------------------------------------------------------------------------------------------- what they are read as

    /** The object or the written type that `type`, which has no name, is of. */
    private nodeOf(type: ts.Type): Nameless | null {
        const made = type.getSymbol()?.declarations?.[0];
        if (type.aliasSymbol || !made || !(ts.isObjectLiteralExpression(made) || ts.isTypeLiteralNode(made)) || made.getSourceFile().isDeclarationFile) return null;
        const isOther = type.getCallSignatures().length || type.getStringIndexType() || type.getNumberIndexType() || !type.getProperties().length;
        return isOther || ts.isTypeLiteralNode(made) && (ts.isTypeAliasDeclaration(above(made)) || isOneOf(made)) ? null : made;
    }

    private namelessIn(type: ts.Type): Nameless[] {
        type = this.checker.getNonNullableType(type);
        return (type.isUnion() ? type.types : [type]).flatMap(t => this.nodeOf(t) ?? []);
    }

    /** What the type `node` is read as: null where it's the alias's that names it, or none that the match can have. */
    typed(node: ts.TypeLiteralNode): Shape | null {
        this.look();
        let shape = this.nodes.get(node);
        if (shape !== undefined) return shape;
        this.nodes.set(node, null);
        if (!this.asked.has(node)) return null;
        const up = above(node);
        if (ts.isTypeAliasDeclaration(up) || ts.isIntersectionTypeNode(up) || isOneOf(node) || !node.members.length) return null;
        const fields = this.fieldsOf(node);
        if (!fields) return null;
        // (The game's own type that it's given to, where that one says the same)
        const same = [...this.groups.has(node) ? this.groupOf(node).asked : []].find(t => {
            const made = t.getSymbol()?.declarations?.[0], theirs = made && (ts.isTypeLiteralNode(made) || ts.isInterfaceDeclaration(made)) && !(made as ts.InterfaceDeclaration).heritageClauses && this.fieldsOf(made);
            return theirs && this.keyOf(theirs) === this.keyOf(fields);
        });
        this.nodes.set(node, shape = same ? this.own(same) : this.shape(fields, node.getSourceFile()));
        return shape;
    }

    /** What the type `node` says of its fields, each in its own words. Null where one is nothing that a struct has. */
    private fieldsOf(node: ts.TypeLiteralNode | ts.InterfaceDeclaration): Field[] | null {
        const fields: Field[] = [];
        for (const m of node.members) {
            const text = ts.isPropertySignature(m) && m.type && ts.isIdentifier(m.name) && !ts.isFunctionTypeNode(m.type) && !this.isNone(m.type) ? this.textOfNode(m.type) : null;
            if (text === null) return null;
            fields.push({ name: (m.name as ts.Identifier).text, text, maybe: !!m.questionToken, from: m });
        }
        return fields;
    }

    /** `node` as another file can have it: its own words, with a name for each object type in it. */
    private textOfNode(node: ts.TypeNode): string | null {
        const file = node.getSourceFile();
        let at = node.getStart(file), text = "", fails = false;
        const visit = (n: ts.Node): void => {
            const shape = ts.isTypeLiteralNode(n) ? this.typed(n) : undefined;
            if (shape === null) fails = true;
            if (shape) {
                text += file.text.slice(at, n.getStart(file)) + this.nameIn(shape, file);
                at = n.end;
            } else ts.forEachChild(n, visit);
        };
        visit(node);
        return fails ? null : (text + file.text.slice(at, node.end)).replace(/\s*\n\s*/g, " ");
    }

    /** Whether `node` names a type parameter, or a library's type, which no struct has. */
    private isNone(node: ts.Node): boolean {
        return ts.isTypeReferenceNode(node) && (!!this.checker.getTypeAtLocation(node).isTypeParameter() || !!libraryType(this.checker, node)) || !!ts.forEachChild(node, n => this.isNone(n));
    }

    /** What makes two such types one: their fields in the order of their names, and where the types of those are from. */
    private keyOf(fields: readonly Field[]): string {
        const from = (f: Field): string => {
            const ids: string[] = [], visit = (n: ts.Node): void => {
                if (ts.isTypeReferenceNode(n)) {
                    let symbol = this.checker.getSymbolAtLocation(n.typeName);
                    if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
                    const made = symbol?.declarations?.[0];
                    if (made && !made.getSourceFile().isDeclarationFile) ids.push(`${made.getSourceFile().fileName}:${made.pos}`);
                }
                ts.forEachChild(n, visit);
            };
            if (ts.isPropertySignature(f.from)) visit(f.from);
            else if (/\b(?!number\b|string\b|boolean\b|null\b|undefined\b|import\b|purrnet\b|cheetah\b|i32\b|purr\b|whole\b|Object_)[A-Za-z_]\w*/.test(f.text)) ids.push(f.from.getSourceFile().fileName);
            return ids.join();
        };
        return fields.map(f => `${f.name}${f.maybe ? "?" : ""}: ${wordsIn(f.text)} ${from(f)}`).sort().join("; ");
    }

    private shape(fields: readonly Field[], file: ts.SourceFile): Shape {
        const key = this.keyOf(fields);
        let shape = this.shapes.get(key);
        if (!shape) {
            const base = `Object_${fields.slice(0, 3).map(f => f.name).join("_")}`.replace(/[^\w]/g, "");
            let name = base;
            for (let i = 2; this.isTaken(name); i++) name = `${base}${i}`;
            this.shapes.set(key, shape = { name, file, said: `{ ${fields.map(f => f.name).join(", ")} }`, fields });
        }
        return shape;
    }

    /** The game's own type `type`, as the shape of what is given to it. */
    private own(type: ts.Type): Shape {
        const symbol = type.aliasSymbol ?? type.getSymbol()!;
        return { name: symbol.name, file: symbol.declarations![0]!.getSourceFile(), said: "", fields: [], own: type };
    }

    /** How a line of `file` names it. */
    nameIn(shape: Shape, file: ts.SourceFile): string {
        if (shape.own) return this.text(shape.own, file)!;
        return shape.file === file ? shape.name : `import(${JSON.stringify(shape.file.fileName)}).${shape.name}`;
    }

    all(): Iterable<Shape> {
        return this.shapes.values();
    }

    /** Those that `file` declares. */
    of(file: ts.SourceFile): readonly Shape[] {
        this.look();
        return [...this.shapes.values()].filter(s => s.file === file);
    }

    /** The type `type` as a line can write it, with a name for each object type in it: null where it can't. */
    text(type: ts.Type, at: ts.Node): string | null {
        if (type.flags & (ts.TypeFlags.Any | ts.TypeFlags.Unknown | ts.TypeFlags.Never | ts.TypeFlags.Null | ts.TypeFlags.Undefined | ts.TypeFlags.Void)) return null;
        if (type.flags & ts.TypeFlags.BooleanLike) return "boolean";
        if (type.isTypeParameter()) type = this.checker.getBaseConstraintOfType(type) ?? type; // (this)
        if (!type.isUnion()) type = this.checker.getBaseTypeOfLiteralType(type);
        const none = type.isUnion() ? type.types.filter(t => t.flags & (ts.TypeFlags.Null | ts.TypeFlags.Undefined)) : [];
        if (none.length) {
            const of = this.text(this.checker.getNonNullableType(type), at);
            return of && `${of}${none.some(t => t.flags & ts.TypeFlags.Null) ? " | null" : ""}${none.some(t => t.flags & ts.TypeFlags.Undefined) ? " | undefined" : ""}`;
        }
        const item = this.itemOf(type);
        if (item) {
            const of = this.text(item, at);
            return of && (/[|&]/.test(of) ? `(${of})[]` : `${of}[]`);
        }
        const nodes = this.namelessIn(type);
        if (nodes.length && nodes.length === (type.isUnion() ? type.types.length : 1)) {
            const names = new Set(nodes.map(n => this.nameAt(n, at)));
            return names.size === 1 ? [...names][0]! : null;
        }
        const held = HOLDS.test(type.getSymbol()?.name ?? "") ? this.checker.getTypeArguments(type as ts.TypeReference).map(t => this.text(t, at)) : [];
        if (held.length) return held.includes(null) ? null : `${type.getSymbol()!.name}<${held.join(", ")}>`;
        const node = this.checker.typeToTypeNode(type, at, ts.NodeBuilderFlags.NoTruncation);
        const has = (n: ts.Node): boolean => ts.isTypeLiteralNode(n) || n.kind === ts.SyntaxKind.AnyKeyword || ts.isFunctionTypeNode(n) || !!ts.forEachChild(n, has);
        return !node || has(node) ? null : ts.createPrinter({ removeComments: true }).printNode(ts.EmitHint.Unspecified, node, at.getSourceFile()).replace(/\s*\n\s*/g, " ");
    }

    /** What the object or the type `node`, which has no name, is called in the file of `at`. */
    private nameAt(node: Nameless, at: ts.Node): string | null {
        this.look();
        const shape = ts.isTypeLiteralNode(node) ? this.typed(node) : this.groups.has(node) ? this.shapeOf(this.groupOf(node)) : null;
        return shape && this.nameIn(shape, at.getSourceFile());
    }

    private shapeOf(group: Group): Shape | null {
        while (group.in) group = group.in;
        if (group.shape !== undefined) return group.shape;
        group.shape = null; // (One that holds its own kind has no such type)
        const [asked] = group.asked, [type] = group.types, [first] = group.made;
        if (asked) return group.shape = this.own(asked);
        if (type) return group.shape = this.typed(type);
        if (!first || group.theirs) return null;
        const fields: Field[] = [];
        for (const p of this.checker.getTypeAtLocation(first).getProperties()) {
            const made = p.valueDeclaration, values = group.values.get(p.name), maybe = !!(p.flags & ts.SymbolFlags.Optional) || group.made.some(o => !this.checker.getTypeAtLocation(o).getProperty(p.name));
            let text = /^[A-Za-z_]\w*$/.test(p.name) && made ? this.textOf(group, p, first) : null;
            if (!text) return null;
            const list = text === "number[]";
            if ((text === "number" || list) && values?.length && values.every(v => this.whole.fills(v, list))) {
                text = values.some(v => this.whole.fillsI32(v)) ? `${I32}${list ? "[]" : ""}` : list ? text : `${text}${WHOLE}`;
            }
            fields.push({ name: p.name, text, maybe, from: made!.getSourceFile() === first.getSourceFile() ? made! : first });
        }
        if (group.made.some(o => this.checker.getTypeAtLocation(o).getProperties().some(p => !fields.some(f => f.name === p.name)))) return null;
        if (!fields.length) return null; // ({ [this.name]: 1 })
        const like = [...group.like].find(t => this.isLike(fields, t));
        return group.shape = like ? this.own(like) : this.shape(fields, first.getSourceFile());
    }

    /** Whether the game's own `type` has just these fields, and an i32 for none that may be a fraction. */
    private isLike(fields: readonly Field[], type: ts.Type): boolean {
        const made = type.getSymbol()?.declarations?.[0], theirs = made && (ts.isTypeLiteralNode(made) || ts.isInterfaceDeclaration(made)) && !(made as ts.InterfaceDeclaration).heritageClauses ? this.fieldsOf(made) : null;
        const words = (f: Field): string => wordsIn(f.text).replace(WHOLE, "");
        return theirs?.length === fields.length && fields.every(f => theirs.some(t => t.name === f.name && t.maybe === f.maybe && words(t) === words(f)));
    }

    /** What the field `p` is in all of `group`: `T | null` where one gives it null. */
    private textOf(group: Group, p: ts.Symbol, at: ts.Node): string | null {
        const { checker } = this, types = group.made.flatMap(o => { const f = checker.getTypeAtLocation(o).getProperty(p.name); return f ? [checker.getTypeOfSymbolAtLocation(f, o)] : []; });
        const of = new Set<string>();
        let isNull = false, isUnset = false;
        for (const type of types) {
            for (const t of type.isUnion() ? type.types : [type]) {
                if (t.flags & ts.TypeFlags.Null) isNull = true;
                else if (t.flags & ts.TypeFlags.Undefined) isUnset = true;
            }
            const some = checker.getNonNullableType(type), item = this.itemOf(some);
            if (some.flags & ts.TypeFlags.Never || item && item.flags & ts.TypeFlags.Never) continue; // (null alone, and [])
            const text = this.text(some, at);
            if (!text) return null;
            of.add(text);
        }
        const [one] = of, words = one && /\bnumber\b/.test(one.replace(/^number(\[\])?$/, "")) ? new Set(group.values.get(p.name)?.map(v => this.wordsOf(v, at.getSourceFile())) ?? [null]) : null;
        if (words?.size === 1 && !words.has(null)) return `${[...words][0]!}${isNull ? " | null" : ""}${isUnset ? " | undefined" : ""}`; // (TypeScript's own has a number where an i32 is said)
        return of.size === 1 ? `${[...of][0]!}${isNull ? " | null" : ""}${isUnset ? " | undefined" : ""}` : null;
    }

    /** The type that `value` says, in its own words: `new Map<i32, string>()`, `[] as i32[]`, a field with one. Null where `file` can't have those. */
    private wordsOf(value: ts.Expression | ts.Symbol, file: ts.SourceFile): string | null {
        const words = (node: ts.TypeNode): string | null => {
            if (ts.isUnionTypeNode(node)) return node.types.filter(t => !isNone(t)).length === 1 ? words(node.types.find(t => !isNone(t))!) : null;
            return node.getSourceFile() === file ? this.textOfNode(node) : null;
        };
        let made: ts.Node | undefined;
        if ("escapedName" in value) made = value.valueDeclaration;
        else {
            while (ts.isParenthesizedExpression(value) || ts.isNonNullExpression(value)) value = value.expression;
            if (ts.isAsExpression(value) || ts.isSatisfiesExpression(value)) return isConst(value) ? null : words(value.type);
            if (ts.isNewExpression(value) && value.typeArguments) {
                const held = value.typeArguments.map(words);
                return held.includes(null) ? null : `${value.expression.getText()}<${held.join(", ")}>`;
            }
            if (ts.isIdentifier(value) || ts.isPropertyAccessExpression(value)) made = this.checker.getSymbolAtLocation(ts.isIdentifier(value) ? value : value.name)?.valueDeclaration;
        }
        if (!made || !(ts.isVariableDeclaration(made) || ts.isPropertyDeclaration(made) || ts.isPropertySignature(made) || ts.isParameter(made))) return null;
        return made.type ? words(made.type) : ts.isPropertySignature(made) || !made.initializer ? null : this.wordsOf(made.initializer, file);
    }

    // ---------------------------------------------------------------------------------------------------- where they are written

    /** The type that is written after the name `made` declares, `const best: Object_of_far = { ... }`: null where TypeScript needs none. */
    declared(made: ts.VariableDeclaration | ts.PropertyDeclaration | ts.ParameterDeclaration): string | null {
        if (made.type || !made.initializer || !ts.isIdentifier(made.name) && !ts.isPrivateIdentifier(made.name)) return null;
        this.look();
        const isOuter = this.outer.has(made);
        if (!isOuter && !this.isMatchs(made)) return null;
        let of: ts.Expression = made.initializer;
        while (ts.isParenthesizedExpression(of) || !isOuter && isConst(of)) of = of.expression;
        return this.allOf(of, made) ?? (ts.isObjectLiteralExpression(of) && of.properties.length && (!isOuter || this.wholes.has(made)) ? this.nameAt(of, made) : null);
    }

    /** `Object_n_gap[]` for a list of such objects, and `Record<"rat" | "orc", Object_hp>` for one that has one for each name, which `made` starts as. */
    private allOf(of: ts.Expression, made: ts.Node): string | null {
        const table = this.tables.has(made) ? this.tableOf(of) : null, all = table ? table.properties.map(p => (p as ts.PropertyAssignment).initializer) : ts.isArrayLiteralExpression(of) ? of.elements : [];
        const names = all.length && all.every(ts.isObjectLiteralExpression) ? new Set(all.map(e => this.nameAt(e as ts.ObjectLiteralExpression, of))) : new Set<string | null>(), [name] = names;
        if (!name || names.size > 1) return null;
        return table ? `Record<${table.properties.map(p => JSON.stringify((p.name as ts.Identifier).text)).join(" | ")}, ${name}>` : `${name}[]`;
    }

    /** What `[ ... ] as Object_n_gap[]` says, for a list or a table of such objects in a constant outside the classes: `const CONFIG = { waves: [ ... ] };`. */
    within(node: ts.ObjectLiteralExpression | ts.ArrayLiteralExpression): string | null {
        if (!ts.isPropertyAssignment(node.parent) || !this.outer.size) return null;
        let up: ts.Node = node.parent;
        while (ts.isPropertyAssignment(up) || ts.isObjectLiteralExpression(up)) up = up.parent;
        return ts.isVariableDeclaration(up) && !up.type && this.outer.has(up)
            ? this.allOf(node, node.parent) ?? (ts.isObjectLiteralExpression(node) && node.properties.length && this.wholes.has(node.parent) ? this.nameAt(node, node) : null) : null;
    }

    /** Whether `type` is an object's that the game itself has a name for. */
    private isGames(type: ts.Type): boolean {
        const made = (type.aliasSymbol ?? type.getSymbol())?.declarations?.[0], given = type.aliasSymbol ? type.aliasTypeArguments : ts.isInterfaceDeclaration(made ?? type as never) ? this.checker.getTypeArguments(type as ts.TypeReference) : [];
        return !!made && !given?.length && (ts.isInterfaceDeclaration(made) || ts.isTypeAliasDeclaration(made) && ts.isTypeLiteralNode(made.type)) && !made.getSourceFile().isDeclarationFile;
    }

    /** The type that `{ ... } as Object_min_max` says, for one that nothing around it gives one: `return { min, max };`. */
    said(node: ts.ObjectLiteralExpression | ts.ArrayLiteralExpression): string | null {
        const within = this.within(node);
        if (within || !ts.isObjectLiteralExpression(node)) return within;
        if (isPattern(node) || !node.properties.length || !this.isMatchs(node)) return null;
        const asked = this.checker.getContextualType(node);
        let up: ts.Node = node.parent;
        while (ts.isParenthesizedExpression(up) || ts.isArrayLiteralExpression(up) || ts.isConditionalExpression(up)) up = up.parent;
        const isApart = ts.isVariableDeclaration(up) && !ts.isIdentifier(up.name) && !up.type // const { x, y } = { ... }, and ({ x: this.x } = { ... })
            || ts.isBinaryExpression(up) && up.operatorToken.kind === ts.SyntaxKind.EqualsToken && ts.isObjectLiteralExpression(up.left);
        if (asked && !isApart && !asksNone(asked, node)) return null;
        if ((ts.isVariableDeclaration(up) || ts.isPropertyDeclaration(up) || ts.isParameter(up)) && this.declared(up) || ts.isAsExpression(up) || ts.isExpressionStatement(up)) return null;
        return this.nameAt(node, node);
    }

    /** What `f` gives back, where that is such an object each time. */
    given(f: ts.FunctionLikeDeclaration): string | null {
        if (f.type || !this.isMatchs(f)) return null;
        const type = this.checker.getSignatureFromDeclaration(f)!.getReturnType(), of = isPromise(type) ? this.checker.getTypeArguments(type as ts.TypeReference)[0]! : type;
        if (!this.namelessIn(this.itemOf(of) ?? of).length || !returnsOf(f).length) return null;
        const text = this.text(of, f);
        return text && (of === type ? text : `Promise<${text}>`);
    }

    /** `type Object_x_y = { x: number; y: number }`, each part of it at the place that it's from. */
    declares(shape: Shape): readonly { readonly text: string; readonly at: ts.Node }[] {
        const { fields } = shape;
        return [{ text: ` export type ${shape.name} = {`, at: fields[0]!.from },
            ...fields.map(f => ({ text: ` ${f.name}${f.maybe ? "?" : ""}: ${f.text};`, at: f.from })), { text: " };", at: fields[0]!.from }];
    }
}

/** Why the match can't have the object or the type `node`, which has no name, and what to write. */
export function whyNameless(checker: ts.TypeChecker, node: ts.Node): string {
    if (ts.isMappedTypeNode(node)) return `The match can't have [${node.typeParameter.getText().replace(/\s+/g, " ")}] in an object. Use a Map.`;
    const all: readonly ts.Node[] = ts.isObjectLiteralExpression(node) ? node.properties : ts.isTypeLiteralNode(node) ? node.members : [];
    if (!all.length && (ts.isObjectLiteralExpression(node) || ts.isTypeLiteralNode(node))) return "{} has no fields. Use a Map.";
    for (const p of all) {
        const name = (p as ts.NamedDeclaration).name, called = name?.getText() ?? "", value = ts.isPropertyAssignment(p) ? p.initializer : undefined;
        if (ts.isIndexSignatureDeclaration(p)) return `The match can't have [${p.parameters[0]!.getText()}] in an object. Use a Map.`;
        if (ts.isMethodDeclaration(p) || ts.isMethodSignature(p) || value && (ts.isArrowFunction(value) || ts.isFunctionExpression(value)) || ts.isPropertySignature(p) && p.type && ts.isFunctionTypeNode(p.type)) {
            return `The match can't keep the function ${called} in an object. Call a method instead.`;
        }
        if (ts.isAccessor(p)) return `An object can't have ${ts.isGetAccessor(p) ? "get" : "set"} ${called} here. Write ${called}: value.`;
        if (ts.isSpreadAssignment(p)) return `The match can't spread ${p.expression.getText()} here. Write each field as field: value.`;
        if (name && !ts.isIdentifier(name) && !ts.isComputedPropertyName(name) && !/^["']?[A-Za-z_]\w*["']?$/.test(called)) return `The match can't have ${called} as a field. Write the object outside the class, as a const.`;
        if (name && ts.isComputedPropertyName(name)) return `The match can't tell which field ${called} is. Use a Map.`;
        const type = value && checker.getTypeAtLocation(value), none = type && (type.flags & (ts.TypeFlags.Null | ts.TypeFlags.Undefined | ts.TypeFlags.Any) || value && ts.isArrayLiteralExpression(value) && !value.elements.length);
        if (none) return `The match can't tell the type of ${called}. Give the object one: const spot: Spot = { ... }.`;
    }
    return ts.isTypeLiteralNode(node) ? "The match can't have this type. Declare it with a name: type Spot = { x: f32 }." : "The match can't tell the type of this object. Give it one: const spot: Spot = { ... }.";
}

/** Whether what is around `node` takes any type, so that this is its own: `list.map(n => ({ n }))`. */
function asksNone(asked: ts.Type, node: ts.Node): boolean {
    return !!(asked.flags & (ts.TypeFlags.TypeParameter | ts.TypeFlags.Unknown)) || (asked.isUnion() ? asked.types : [asked]).some(t => t.getSymbol()?.declarations?.includes(node as ts.Declaration));
}

/** `{ ... } as const`. */
function isConst(e: ts.Expression): e is ts.AsExpression {
    return ts.isAsExpression(e) && ts.isTypeReferenceNode(e.type) && e.type.getText() === "const";
}

function isNone(t: ts.TypeNode): boolean {
    return t.kind === ts.SyntaxKind.UndefinedKeyword || ts.isLiteralTypeNode(t) && t.literal.kind === ts.SyntaxKind.NullKeyword;
}

/** Whether `node` is no object, and names what one is taken apart into: `({ x, y } = this.at)`. */
function isPattern(node: ts.Expression): boolean {
    let at: ts.Node = node;
    for (; ts.isParenthesizedExpression(at.parent) || ts.isArrayLiteralExpression(at.parent) || ts.isObjectLiteralExpression(at.parent) || ts.isPropertyAssignment(at.parent) && at.parent.initializer === at; at = at.parent);
    const up = at.parent;
    return ts.isBinaryExpression(up) && up.left === at && up.operatorToken.kind === ts.SyntaxKind.EqualsToken || ts.isForOfStatement(up) && up.initializer === at;
}

/** `{ kind: "a" } | { kind: "b" }`. */
function isOneOf(node: ts.TypeLiteralNode): boolean {
    const up = above(node);
    return ts.isUnionTypeNode(up) && up.types.filter(t => !isNone(t)).length > 1;
}

/** What a field's type is, whichever way it's written. */
function wordsIn(text: string): string {
    return text.replaceAll(I32, "i32").replace(/\bf32\b/g, "number");
}

function isPromise(type: ts.Type): boolean {
    return /^Promise(?:Like)?$/.test(type.getSymbol()?.name ?? "");
}

/** What the type `node` is in, without the brackets around it. */
function above(node: ts.Node): ts.Node {
    let up = node.parent;
    while (ts.isParenthesizedTypeNode(up)) up = up.parent;
    return up;
}
