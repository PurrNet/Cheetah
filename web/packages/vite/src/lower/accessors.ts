/**
 * What a class's getters, setters and `#` names are read as (rewritten.ts): a simulated class's `get hp()` as a method
 * hp(), and `unit.hp` as `unit.hp()`; `set hp(v)` as set_hp(v), and `unit.hp = 3;` as `unit.set_hp(3);`; `#hp` as a private
 * _hp. A plain class's getters are the lowering's own to read. What can't be read so is said here.
 */
import ts from "@typescript/typescript6";
import { ownName } from "./classes.js";
import { writesIn } from "./effects.js";
import { callsThreeMath } from "./three-math.js";

/** Before a name that was a getter's, a setter's or a `#` one: the name the page has it by. */
const MARK = /\/\*purr:(get|set|#) ([\w$]+)\*\/\s*$/;
/** After the name where a simulated class's getter was read: `calm`, one that only reads, so reading it twice is as once. */
const READ = "/*purr:get*/()", CALM = "/*purr:calm*/()";
/** ...and after a plain class's that is no calm one, which a line that reads it twice would run twice. */
const RUNS = "/*purr:runs*/";

/** Whether `node` is what a calm getter was read as. */
export function isCalmRead(node: ts.CallExpression): boolean {
    return node.getSourceFile().text.slice(node.expression.end, node.end) === CALM;
}

/** Whether `node` is what any getter was read as. */
export function isRead(node: ts.CallExpression): boolean {
    return isCalmRead(node) || node.getSourceFile().text.slice(node.expression.end, node.end) === READ;
}

/** Whether `node` reads a plain class's getter that runs or changes something. */
export function runsAsRead(node: ts.PropertyAccessExpression): boolean {
    return node.getSourceFile().text.startsWith(RUNS, node.end);
}

/** `said` without what only the lowering reads. */
export function unmarked(said: string): string {
    return said.includes("/*purr:") ? said.replaceAll(READ, "").replaceAll(CALM, "").replace(/\/\*purr:[^*]*\*\//g, "") : said;
}

/** What a member of a class was in the developer's file, where it's read as another here. */
export function wasWritten(member: ts.Node): { readonly as: "get" | "set" | "#"; readonly name: string } | null {
    const name = ts.isClassElement(member) ? member.name : undefined;
    if (!name) return null;
    const found = MARK.exec(name.getSourceFile().text.slice(member.pos, name.getStart()));
    return found ? { as: found[1] as "get" | "set" | "#", name: found[2]! } : null;
}

/** What a line that runs `method` does, as the developer has it: "call fire", or "read hp" and "set hp" of a getter and a setter. */
export function does(method: { readonly node: ts.Node; readonly name: string }): string {
    const was = wasWritten(method.node);
    return was?.as === "get" ? `read ${was.name}` : was?.as === "set" ? `set ${was.name}` : `call ${method.name}`;
}

/** ...said of it: "calls fire", "reads hp". */
export function doesSo(method: { readonly node: ts.Node; readonly name: string }): string {
    return does(method).replace(" ", "s ");
}

/** ...and what to do instead: "Call it", "Read it". */
export function doIt(method: { readonly node: ts.Node; readonly name: string }): string {
    const [verb] = does(method).split(" ");
    return `${verb![0]!.toUpperCase()}${verb!.slice(1)} it`;
}

export function marked(as: "get" | "set" | "#", name: string): string {
    return `/*purr:${as} ${name}*/`;
}

/** What a name reads or sets, where it's a getter's or a setter's. */
export interface Accessor {
    readonly get: boolean;
    readonly set: boolean;
    /** Of a simulated class, whose getter is read as a method. */
    readonly simulated: boolean;
    /** What it's called here, and in the developer's file. */
    readonly name: string;
    readonly own: string;
    /** The class whose it is, or those that have it in an interface's place. */
    readonly of: readonly ts.ClassLikeDeclaration[];
    /** The getter itself, where it's no interface's. */
    readonly getter?: ts.GetAccessorDeclaration | undefined;
    /** Why it can't be set here. */
    readonly mixed?: string;
    /** ...or read: a class under its own has one half of it alone, which in JavaScript hides the other. */
    readonly unread?: string;
}

/** What a list, a map or a text is asked, which changes nothing of it. */
const LOOKS = new Set(["includes", "indexOf", "lastIndexOf", "at", "slice", "concat", "some", "every", "find", "findIndex", "filter", "map", "reduce", "get", "has",
    "startsWith", "endsWith", "charAt", "charCodeAt", "substring", "toUpperCase", "toLowerCase", "trim", "padStart", "padEnd", "repeat", "split", "toFixed", "toString"]);

export interface Said {
    readonly node: ts.Node;
    readonly message: string;
    /** The class it's in, where that is one the match may have or not: the page's alone may do all of this. */
    readonly plain: ts.ClassLikeDeclaration | null;
    /** TypeScript has an error of its own for it. */
    readonly typeScripts: boolean;
}

export class Accessors {
    readonly said: Said[] = [];
    private readonly kinds = new Map<ts.ClassLikeDeclaration, "simulated" | "plain" | null>();
    private readonly hashes = new Map<ts.ClassLikeDeclaration, Map<string, string>>();
    private readonly setters = new Map<string, string>();
    private readonly calm = new Map<ts.Node, boolean>();
    private known: Set<string> | undefined;

    constructor(private readonly checker: ts.TypeChecker, private readonly sources: readonly ts.SourceFile[]) {}

    /** Whether a class is a simulated one, or one the match could keep: what is above it is the game's own too. */
    kindOf(node: ts.ClassLikeDeclaration): "simulated" | "plain" | null {
        let kind = this.kinds.get(node);
        if (kind !== undefined) return kind;
        this.kinds.set(node, null); // (One above itself is no class)
        const base = extended(node), symbol = base && this.symbolOf(base), above = symbol?.valueDeclaration;
        if (node.getSourceFile().isDeclarationFile || /[\\/]node_modules[\\/]/.test(node.getSourceFile().fileName)) kind = null;
        else if (!base) kind = "plain";
        else if (ownName(this.checker, symbol)) kind = "simulated";
        else kind = above && ts.isClassLike(above) ? this.kindOf(above) : null;
        this.kinds.set(node, kind);
        return kind;
    }

    private symbolOf(node: ts.Node): ts.Symbol | undefined {
        const symbol = this.checker.getSymbolAtLocation(node);
        return symbol && symbol.flags & ts.SymbolFlags.Alias ? this.checker.getAliasedSymbol(symbol) : symbol;
    }

    /** The files that have what the classes of `file` extend and implement. */
    above(file: ts.SourceFile): ts.SourceFile[] {
        return file.statements.filter(ts.isClassDeclaration).flatMap(c => c.heritageClauses ?? []).flatMap(h => h.types).flatMap(t => this.symbolOf(t.expression)?.declarations?.map(d => d.getSourceFile()) ?? []);
    }

    private over(node: ts.ClassLikeDeclaration): ts.ClassLikeDeclaration | undefined {
        const base = extended(node);
        if (!base) return undefined;
        let above = this.aboves.get(node);
        if (above === undefined) {
            const found = this.symbolOf(base)?.valueDeclaration;
            this.aboves.set(node, above = found && ts.isClassLike(found) ? found : null);
        }
        return above ?? undefined;
    }

    private readonly aboves = new Map<ts.ClassLikeDeclaration, ts.ClassLikeDeclaration | null>();

    /** The game's classes under `of`, and itself: asked at each line that reads a getter, so not gone through each time. */
    private under(of: ts.ClassLikeDeclaration): readonly ts.ClassLikeDeclaration[] {
        if (!this.unders) {
            this.unders = new Map();
            for (const node of this.allClasses()) {
                for (let at: ts.ClassLikeDeclaration | undefined = node; at && this.kindOf(at); at = this.over(at)) {
                    const those = this.unders.get(at);
                    if (those) those.push(node);
                    else this.unders.set(at, [node]);
                }
            }
        }
        return this.unders.get(of) ?? [];
    }

    private unders: Map<ts.ClassLikeDeclaration, ts.ClassLikeDeclaration[]> | undefined;

    // ---------------------------------------------------------------------------------------------------- names

    /** A name of the game's own that no file has: `wanted`, or with more of `more`. */
    private free(wanted: string, more: (name: string) => string, taken?: ReadonlySet<string>): string {
        this.known ??= new Set(this.sources.flatMap(f => f.text.match(/[A-Za-z_$][\w$]*/g) ?? []));
        while (this.known.has(wanted) || taken?.has(wanted)) wanted = more(wanted);
        return wanted;
    }

    /** What `#hp` is read as, `_hp`, and the class whose it is; null where that is the page's alone. */
    hash(node: ts.PrivateIdentifier): { readonly name: string; readonly of: ts.ClassLikeDeclaration } | null {
        const of = this.checker.getSymbolAtLocation(node)?.declarations?.[0]?.parent;
        return of && ts.isClassLike(of) && this.kindOf(of) ? { name: this.hashesOf(of).get(node.text)!, of } : null;
    }

    private hashesOf(node: ts.ClassLikeDeclaration): Map<string, string> {
        let names = this.hashes.get(node);
        if (names) return names;
        this.hashes.set(node, names = new Map());
        // (A class above it may have one of the same name, which is another field)
        const above = this.over(node), taken = new Set(above ? this.taken(above) : []);
        for (const m of node.members) {
            if (m.name && ts.isPrivateIdentifier(m.name) && !names.has(m.name.text)) names.set(m.name.text, this.free(`_${m.name.text.slice(1)}`, n => `_${n}`, taken));
        }
        return names;
    }

    private taken(node: ts.ClassLikeDeclaration): string[] {
        const above = this.over(node);
        return [...this.hashesOf(node).values(), ...above ? this.taken(above) : []];
    }

    /** A member's name as it's read here: `_hp` for `#hp`. */
    nameOf(name: ts.PropertyName | ts.MemberName): string {
        return ts.isPrivateIdentifier(name) ? this.hash(name)?.name ?? name.text : ts.isIdentifier(name) || ts.isStringLiteralLike(name) || ts.isNumericLiteral(name) ? name.text : name.getText();
    }

    /** What the setter of `name` is called. */
    setter(name: string): string {
        let as = this.setters.get(name);
        if (!as) this.setters.set(name, as = this.free(`set_${name}`, n => `${n}_`));
        return as;
    }

    /** Each setter's name here, and the developer's. */
    settersSaid(): [string, string][] {
        return [...this.setters].map(([name, as]) => [as, name]);
    }

    // ---------------------------------------------------------------------------------------------------- what a name is

    /** The names of every getter and setter there is, which few of a file's names are. */
    get all(): ReadonlySet<string> {
        if (this.names) return this.names;
        const all = this.names = new Set<string>(), look = (n: ts.Node): void => {
            if (ts.isAccessor(n)) all.add(n.name.getText());
            ts.forEachChild(n, look);
        };
        for (const file of this.sources) if (/\b[gs]et\b/.test(file.text)) look(file);
        return all;
    }

    private names: Set<string> | undefined;

    /** `on`: what it's read or set on, where that is known. */
    of(symbol: ts.Symbol | undefined, on?: ts.Type): Accessor | null {
        const all = (symbol?.declarations ?? []).filter((d): d is ts.AccessorDeclaration => ts.isAccessor(d) && ts.isClassLike(d.parent) && !!this.kindOf(d.parent) && !decorated(d));
        if (!all.length) return this.faced(symbol);
        const its = on?.getSymbol()?.valueDeclaration, declared = all[0]!.parent as ts.ClassLikeDeclaration, of = its && ts.isClassLike(its) && this.isUnder(its, declared) ? its : declared, text = all[0]!.name.getText(), halves = this.under(of).filter(c => c !== of).flatMap(c => this.halfOf(c, text));
        const [unset, unread] = ["get", "set"].map(has => halves.find(h => h.has === has)?.of.name?.text), lacks = (name: string, has: string, not: string) => `${name} has ${has} ${text} but not ${not} ${text}. Add it there.`;
        return { ...unset ? { mixed: lacks(unset, "get", "set") } : {}, ...unread ? { unread: lacks(unread, "set", "get") } : {}, get: all.some(ts.isGetAccessor), set: all.some(ts.isSetAccessor), simulated: this.kindOf(all[0]!.parent as ts.ClassLikeDeclaration) === "simulated", name: this.nameOf(all[0]!.name), own: text, of: [of], getter: all.find(ts.isGetAccessor) };
    }

    /** A class that has only a getter, or only a setter, called `name`. */
    private halfOf(of: ts.ClassLikeDeclaration, name: string): readonly { of: ts.ClassLikeDeclaration; has: "get" | "set" }[] {
        const own = of.members.filter(m => ts.isAccessor(m) && ts.isIdentifier(m.name) && m.name.text === name);
        return own.length === 1 ? [{ of, has: ts.isGetAccessor(own[0]!) ? "get" : "set" }] : [];
    }

    private allClasses(): readonly ts.ClassDeclaration[] {
        return this.classes ??= this.sources.flatMap(f => f.statements.filter(ts.isClassDeclaration));
    }

    /** An interface's field that its classes have a getter or a setter for. */
    private faced(symbol: ts.Symbol | undefined): Accessor | null {
        const field = symbol?.declarations?.find((d): d is ts.PropertySignature => ts.isPropertySignature(d) && ts.isInterfaceDeclaration(d.parent) && ts.isIdentifier(d.name));
        if (!field || field.getSourceFile().isDeclarationFile) return null;
        const name = field.name.getText(), all = this.classesOf(field.parent as ts.InterfaceDeclaration).map(of => ({ of, has: this.member(of, name, false) })), sets = all.filter(c => c.has?.set), other = all.find(c => !c.has?.set);
        if (!all.some(c => c.has?.get || c.has?.set)) return null;
        const mixed = sets.length && other ? `${name} has a setter in ${sets[0]!.of.name?.text}, and none in ${other.of.name?.text}. Write it in each.` : undefined;
        return { get: true, set: !!sets.length && !other, simulated: false, name, own: name, of: all.map(c => c.of), ...mixed ? { mixed } : {} };
    }

    /** Whether an interface has `field` set by a method too, as each of its classes has a setter for it. */
    isFaced(field: ts.PropertySignature): boolean {
        return !!field.type && !!this.faced(this.checker.getSymbolAtLocation(field.name))?.set;
    }

    /** The classes the match can keep that say they are `face`, but for the abstract ones. */
    private classesOf(face: ts.InterfaceDeclaration): ts.ClassLikeDeclaration[] {
        let found = this.faces.get(face);
        if (!found) {
            this.faces.set(face, found = this.allClasses().filter(c => this.kindOf(c) === "plain" && !(ts.getCombinedModifierFlags(c) & ts.ModifierFlags.Abstract) && this.isOf(c, face)));
        }
        return found;
    }

    private classes: readonly ts.ClassDeclaration[] | undefined;
    private readonly faces = new Map<ts.InterfaceDeclaration, ts.ClassLikeDeclaration[]>();

    private isOf(node: ts.ClassLikeDeclaration | ts.InterfaceDeclaration, face: ts.InterfaceDeclaration, seen = new Set<ts.Node>()): boolean {
        if (node === face) return true;
        if (seen.has(node)) return false;
        seen.add(node);
        return (node.heritageClauses ?? []).some(h => h.types.some(t => (this.symbolOf(t.expression)?.declarations ?? []).some(d => (ts.isClassLike(d) || ts.isInterfaceDeclaration(d)) && this.isOf(d, face, seen))));
    }

    at(node: ts.PropertyAccessExpression): Accessor | null {
        const of = this.all.has(node.name.text) ? this.of(this.checker.getSymbolAtLocation(node.name), this.checker.getNonNullableType(this.checker.getTypeAtLocation(node.expression))) : null;
        if (!of || node.expression.kind !== ts.SyntaxKind.SuperKeyword) return of;
        const { mixed: _, unread: __, ...own } = of; // (No class under it has a say in that)
        return own;
    }

    /** What is written after a getter's name where it's read. */
    read(of: Accessor): string {
        const calm = this.isCalm(of);
        return of.simulated ? calm ? CALM : READ : calm ? "" : RUNS;
    }

    /** Whether a getter only reads, so that it may be read twice, or later: it, and those the classes under its own have in its place. */
    isCalm({ own: name, of }: Accessor): boolean {
        if (!this.getters) {
            const all = this.getters = new Map<ts.Node, Map<string, ts.GetAccessorDeclaration[]>>(), look = (n: ts.Node): void => {
                const top = ts.isGetAccessor(n) && this.top(n.parent);
                if (top) {
                    const its = all.get(top) ?? new Map<string, ts.GetAccessorDeclaration[]>(), name = n.name.getText();
                    all.set(top, its.set(name, [...its.get(name) ?? [], n]));
                }
                ts.forEachChild(n, look);
            };
            for (const file of this.sources) if (/\bget\b/.test(file.text)) look(file);
        }
        return [...new Set(of.map(o => this.top(o)))].flatMap(top => top && this.getters!.get(top)?.get(name) || []).every(g => !of.some(o => this.isUnder(g.parent, o) || this.isUnder(o, g.parent as ts.ClassLikeDeclaration)) || this.isQuiet(g));
    }

    /**
     * `_items` for a getter that only gives an object a field keeps, `get items() { return this.#items; }`: the match reads
     * that field, as what a method gives it is a copy. Null for any other, and for one that a class under its own has too.
     */
    fieldOf({ getter, own, of: [on] }: Accessor): string | null {
        if (!getter || this.under(on!).some(c => c !== on && c.members.some(m => m.name?.getText() === own))) return null;
        let field = this.fields.get(getter);
        if (field !== undefined) return field;
        this.fields.set(getter, null); // (One that gives itself gives no field)
        const last = getter.body?.statements, line = last?.length === 1 ? last[0]! : undefined, given = line && ts.isReturnStatement(line) ? line.expression : undefined;
        field = given && !isStaticOne(getter) && this.isObject(this.checker.getTypeAtLocation(getter.name)) ? this.path(given) : null;
        this.fields.set(getter, field);
        return field;
    }

    private readonly fields = new Map<ts.GetAccessorDeclaration, string | null>();

    /** `bag.items` of `this.bag.items`, where each is a field. */
    private path(node: ts.Expression): string | null {
        while (ts.isParenthesizedExpression(node)) node = node.expression;
        if (ts.isNonNullExpression(node)) {
            const of = this.path(node.expression);
            return of && `${of}!`;
        }
        if (!ts.isPropertyAccessExpression(node) || node.questionDotToken) return null;
        const field = this.checker.getSymbolAtLocation(node.name)?.valueDeclaration;
        if (!field || !ts.isPropertyDeclaration(field) && !ts.isGetAccessor(field) && !ts.isParameter(field) && !ts.isPropertySignature(field) || field.getSourceFile().isDeclarationFile || isStaticOne(field as ts.ClassElement)) return null;
        const got = this.at(node), name = got ? this.fieldOf(got) : this.nameOf(node.name), on = node.expression.kind === ts.SyntaxKind.ThisKeyword ? "" : this.path(node.expression);
        return on === null || name === null ? null : `${on}${on && "."}${name}`;
    }

    /** Whether TypeScript has a `type` as an object that is the same one wherever it's put, which the match keeps a copy of at each place. */
    private isObject(type: ts.Type): boolean {
        const some = this.checker.getNonNullableType(type), all = some.isUnion() ? some.types : [some];
        return all.every(t => (t.getSymbol()?.declarations ?? []).some(d => ts.isClassLike(d) ? this.kindOf(d) === "plain"
            : d.getSourceFile().isDeclarationFile ? /^(Readonly)?(Array|Map|Set)$/.test(t.getSymbol()!.name) && /[\\/]lib\.[^\\/]*$/.test(d.getSourceFile().fileName)
            : ts.isInterfaceDeclaration(d) || ts.isTypeLiteralNode(d)));
    }

    private isUnder(node: ts.Node, of: ts.ClassLikeDeclaration): boolean {
        for (let at = ts.isClassLike(node) ? node : undefined; at && this.kindOf(at); at = this.over(at)) if (at === of) return true;
        return false;
    }

    /** The class above `node` that has none above it: two of which one is under the other have the same. */
    private top(node: ts.Node): ts.ClassLikeDeclaration | null {
        let top: ts.ClassLikeDeclaration | null = null;
        for (let at = ts.isClassLike(node) ? node : undefined; at && this.kindOf(at); at = this.over(at)) top = at;
        return top;
    }

    /** By the topmost class, and the getter's name. */
    private getters: Map<ts.Node, Map<string, ts.GetAccessorDeclaration[]>> | undefined;

    private isQuiet(getter: ts.GetAccessorDeclaration): boolean {
        let quiet = this.calm.get(getter);
        if (quiet === undefined) {
            this.calm.set(getter, true); // (One that reads itself never ends)
            const runs = (n: ts.Node): boolean => {
                if ((ts.isCallExpression(n) || ts.isNewExpression(n)) && !this.worksOut(n) || ts.isAwaitExpression(n)) return true;
                const of = ts.isPropertyAccessExpression(n) ? this.at(n) : null;
                return !!of && !this.isCalm(of) || !!ts.forEachChild(n, runs);
            };
            this.calm.set(getter, quiet = !getter.body || !writesIn(getter.body) && !runs(getter.body));
        }
        return quiet;
    }

    /** Whether a call gives the same each time, and does nothing else: Math's, a vector's, what looks in a list. */
    private worksOut(n: ts.CallExpression | ts.NewExpression): boolean {
        const on = n.expression;
        if (ts.isNewExpression(n)) return /^(Vec2|Vec3|Quat)$/.test(ownName(this.checker, this.symbolOf(on)) ?? "");
        if (callsThreeMath(this.checker, n as ts.CallExpression)) return true;
        if (!ts.isPropertyAccessExpression(on)) return false;
        const of = this.checker.getSymbolAtLocation(on.name), above = (of as { parent?: ts.Symbol } | undefined)?.parent, file = of?.valueDeclaration?.getSourceFile();
        if (!of || !above || !file?.isDeclarationFile) return false;
        if (above.name === "Math") return of.name !== "random";
        return /^(Vec2|Vec3|Quat)$/.test(ownName(this.checker, above) ?? "") || /^(Readonly)?(Array|Map|Set|String|Number)$/.test(above.name) && /[\\/]lib\.[^\\/]*$/.test(file.fileName) && LOOKS.has(of.name);
    }

    // ---------------------------------------------------------------------------------------------------- what can't be read so

    say(node: ts.Node, message: string, typeScripts = false): void {
        if (this.said.some(s => s.node === node)) return;
        const of = ts.findAncestor(node, ts.isClassLike) as ts.ClassLikeDeclaration | undefined;
        this.said.push({ node, message, typeScripts, plain: of && this.kindOf(of) !== "simulated" ? of : null });
    }

    /** What a class has as a getter or a setter and one above it as a field, or the other way round: the match has the one or the other. */
    check(node: ts.ClassLikeDeclaration): void {
        const kind = this.kindOf(node), above = kind && this.over(node);
        if (!above) return;
        for (const member of node.members) {
            if (!member.name || !ts.isIdentifier(member.name) || decorated(member)) continue;
            const name = member.name.text, isStatic = isStaticOne(member), base = this.member(above, name, isStatic);
            if (!base) continue;
            const { of, get, set, field } = base, its = of.name?.text ?? "The class above";
            if (ts.isAccessor(member)) {
                if (field && (kind === "simulated" || ts.isSetAccessor(member))) this.say(member.name, `${name} is a field in ${its}. Write abstract get ${name}() there.`);
            } else if (ts.isPropertyDeclaration(member) && (kind === "simulated" ? get || set : set)) {
                this.say(member.name, `${name} is a getter in ${its}. Write get ${name}() here too.`);
            }
        }
    }

    /** What the nearest of `node` and the classes above it has as `name`. */
    private member(node: ts.ClassLikeDeclaration, name: string, isStatic: boolean): { of: ts.ClassLikeDeclaration; get: boolean; set: boolean; field: boolean } | null {
        for (let at: ts.ClassLikeDeclaration | undefined = node; at && this.kindOf(at); at = this.over(at)) {
            const all = at.members.filter(m => !!m.name && ts.isIdentifier(m.name) && m.name.text === name && isStaticOne(m) === isStatic);
            if (all.length) return { of: at, get: all.some(ts.isGetAccessor), set: all.some(ts.isSetAccessor), field: all.some(ts.isPropertyDeclaration) };
        }
        return null;
    }
}

/** What a class extends, as it is written. */
export function extended(node: ts.ClassLikeDeclaration): ts.Expression | undefined {
    return node.heritageClauses?.find(h => h.token === ts.SyntaxKind.ExtendsKeyword)?.types[0]?.expression;
}

export function decorated(node: ts.Node): boolean {
    return ts.canHaveDecorators(node) && !!ts.getDecorators(node)?.length;
}

function isStaticOne(node: ts.ClassElement): boolean {
    return !!(ts.getCombinedModifierFlags(node) & ts.ModifierFlags.Static);
}
