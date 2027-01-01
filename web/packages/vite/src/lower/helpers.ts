// The methods with no mark, which run where another calls them: the match, the page, or both. A helper that only counts is
// for either. One that changes the match, itself or through those it calls, is the match's, and one that uses the page is
// the page's. An error is where the two meet: at the page's line in a helper that does both, or at a call that crosses.
// Nothing is said of one that does neither or only one of them, called or not.

import ts from "@typescript/typescript6";
import { does, doesSo, doIt, wasWritten } from "./accessors.js";
import { ownName, type Classes } from "./classes.js";
import { logOf } from "./filters.js";
import { runsAfter } from "./flow.js";
import { GivenAs } from "./given-as.js";
import { begunBy, classOfField, makerOf, partsOf, writtenOf } from "./making.js";
import { nothing } from "./maybe.js";
import type { Holds } from "./page-types.js";
import { Havings } from "./having.js";
import { Names } from "./names.js";
import { pickOf, sourcesOf } from "./picks.js";
import { isAll } from "./literals.js";
import { isAssignment } from "./lost.js";
import { problemAt, type Problem, type PType, type SimMethod, type SimStruct } from "./model.js";
import { ModuleFunctions } from "./modules.js";
import { lineOf } from "./rewritten.js";
import { namesThreeMath } from "./three-math.js";
import type { Tree } from "./tree.js";
import { Wholes } from "./wholes.js";

/** Something a body does, where it's written, and how a sentence says it: "changes gold", "uses document". */
export interface Use {
    readonly node: ts.Node;
    readonly said: string;
    /** A function or a value that could be the match's too, once written as the match's: no View is its fix. */
    readonly plain?: boolean;
    /** A constant that the match can't have as it is: what's wrong with it, and what to write instead. */
    readonly why?: string;
    /** The field of this machine's that it uses, whether it sets it, and where to do that instead. */
    readonly local?: { readonly name: string; readonly sets: boolean; readonly holds: Holds; readonly declared: boolean };
}

/** What a helper is to those who call it. A `mixed` one is an error in itself, so its callers say nothing. */
export type Side = "either" | "match" | "page" | "mixed";

interface Named {
    readonly node: ts.Node;
    readonly to: SimMethod;
    /** Named and not called (`button.onclick = this.heal`), which only the page can do. */
    readonly value: boolean;
}

interface Body {
    readonly changes: Use | null;
    readonly page: Use | null;
    readonly named: readonly Named[];
    /** Named in a View's lambda: the page's. */
    readonly shown: readonly Named[];
    /** The methods and constructors of plain classes it calls: what those name, they name for it. */
    readonly plain: readonly PlainCall[];
}

interface PlainCall {
    readonly node: ts.Node;
    readonly to: ts.Node;
}

/** What puts a change off to the end of the tick, or is the match's alone, on `this` or another entity. */
const ENTITY_CALLS = new Set(["send", "destroy", "spawn", "snap", "setParent", "giveOwnership", "removeOwnership", "findAll"]);
export const CHANGES = new Set(["push", "pop", "shift", "unshift", "splice", "sort", "reverse", "fill", "set", "add", "delete", "clear", "remove", "build"]);
/** What JavaScript has that the match computes with. */
const COUNTS = new Set(["Math", "String", "Map", "Set", "undefined", "NaN", "Infinity", "Array", "Promise", "Readonly", "ReadonlyArray", "ReadonlyMap", "ReadonlySet", "Record", "Partial"]);
/** JavaScript's own that only works something out. */
const PLAIN = new Set(["Number", "Boolean", "Object", "JSON", "BigInt", "Symbol", "parseInt", "parseFloat", "isNaN", "isFinite", "RegExp", "Error"]);
export const MATCH_CLOCKS = new Set(["tick", "time", "deltaTime", "fixedTime", "fixedDeltaTime",
    "unscaledTime", "unscaledDeltaTime", "timeScale", "dt", "t"]);

/** What has an object that some code changes in it: `path` from there to the change (Helpers.changedAt), through the variables `by`. */
interface Changing {
    readonly kept: ts.Symbol;
    readonly path: readonly string[];
    readonly by: readonly ts.Node[];
}

/** A list in what a field or a variable keeps: where in it, `["[]"]` of `this.rows[1]`, and its type. */
interface ListIn {
    readonly path: readonly string[];
    readonly type: ts.Type;
}

interface Changers {
    readonly all: readonly ts.Node[];
    readonly of: ReadonlyMap<ts.Node, readonly Changing[]>;
    readonly by: ReadonlyMap<ts.Symbol, readonly ts.Node[]>;
}

export class Helpers {
    private readonly byNode = new Map<ts.Node, SimMethod>();
    private readonly byName = new Set<string>();
    private readonly bodies = new Map<SimMethod, Body>();
    private readonly families = new Map<SimMethod, readonly SimMethod[]>();
    private readonly match = new Map<SimMethod, Use>();
    private readonly page = new Map<SimMethod, Use>();
    /** The helpers simulated code runs, through others too, and those the page does. */
    private readonly simulated = new Set<SimMethod>();
    private readonly shown = new Set<SimMethod>();
    /** Those a worker runs. */
    private readonly worked = new Set<SimMethod>();
    private readonly helpers: SimMethod[] = [];
    /** The plain classes simulated code uses: what is in them is no page's code. */
    private readonly plain = new Set<ts.Node>();
    /** The functions outside the classes, and those of them that simulated code runs. */
    private readonly modules: ModuleFunctions;
    private readonly outsiders = new Set<ts.Node>();
    readonly naming: Names;
    readonly having: Havings;
    readonly wholes: Wholes;
    readonly given: GivenAs;

    constructor(private readonly checker: ts.TypeChecker, private readonly classes: Classes, private readonly tree: Tree,
                readonly sources: readonly ts.SourceFile[]) {
        this.modules = new ModuleFunctions(checker, sources);
        this.naming = new Names(checker, classes, this);
        this.wholes = new Wholes(checker, classes);
        this.having = new Havings(checker, classes, this, sources);
        this.given = new GivenAs(checker, sources);
        for (const cls of classes.all) {
            for (const m of cls.methods) {
                if (!m.begins || m.begins.written) this.byNode.set(m.node, m);
                if (!m.begins) this.byName.add(m.name);
                if (m.kind === "helper" && cls.kind === "simulated") this.helpers.push(m);
            }
        }
        this.classify();
        this.follow();
    }

    side(m: SimMethod): Side {
        const match = this.match.has(m), page = this.page.has(m);
        return match && page ? "mixed" : match ? "match" : page ? "page" : "either";
    }

    /** Whether the match's Purr has it: what simulated code runs, and what mixes the two, whose lowering says where. */
    lowered(m: SimMethod): boolean {
        const side = this.side(m);
        return !!m.begins || (side === "mixed" ? !this.crosses(m) : side !== "page" && this.simulated.has(m));
    }

    /** Whether the page's bundle keeps it: one that changes nothing of the match, but for a worker's part, which is the game's program's. */
    kept(m: SimMethod): boolean {
        const side = this.side(m);
        return (side === "either" || side === "page") && (!this.worked.has(m) || this.shown.has(m));
    }

    /** What the match has and the page can't do that `m` does: "changes gold (Purse.ts:12)". */
    changes(m: SimMethod): string {
        return this.said(this.match.get(m)!);
    }

    /** What of the page `m` uses: "uses document (Hud.ts:12)". */
    uses(m: SimMethod): string {
        return this.said(this.page.get(m)!);
    }

    /** The change a mixed helper makes, for the page's line in it. */
    alsoChanges(m: SimMethod): string | null {
        return this.side(m) === "mixed" ? this.changes(m) : null;
    }

    /** The first of the page's that `node`, in `m`, uses, itself or through a helper it calls. */
    pageUse(m: SimMethod, node: ts.Node): Use | null {
        const { page, named } = this.read(node, m.node);
        if (page) return page;
        for (const n of named) {
            const of = n.to.kind === "helper" ? this.pageOf(n.to) : undefined;
            if (of) return { ...this.page.get(of)!, node: n.node, said: `${doesSo(of)}, which ${this.uses(of)}` };
        }
        return null;
    }

    /** Why simulated code can't call `m`, one of the page's, and what to write at `call`. */
    refusal(m: SimMethod, call: ts.CallExpression | null, asked: boolean): string {
        const use = this.page.get(m)!;
        if (use.why && asked) return `Simulated code can't ${does(m)}: ${use.why}`;
        const why = `Simulated code can't ${does(m)}: it ${this.uses(m)}`;
        if (use.plain) return `${why}. Write what it needs as a method or a static method of a Simulated class.`;
        if (!call) return `${why}, which belongs to the page. Call it in View(() => ...) from a method the match runs.`;
        if (asked) return `${why}, which belongs to the page. Read it on the page and send it in the player's Input or a @command.`;
        const was = wasWritten(m.node);
        if (was && was.as !== "#") return `${why}, which belongs to the page. ${doIt(m)} in View(() => ...).`;
        const text = call.getText();
        const written = text.length <= 60 && !text.includes("\n") ? text : `${call.expression.getText()}(...)`;
        return `${why}, which belongs to the page. Write View(() => ${written})` + (m.returns.k === "void" && !m.isAsync && !m.signature
            ? `, or mark ${m.name} @viewCall.` : ".");
    }

    /** The page's code that calls one of the match's helpers, or names it as a value: said there. */
    problems(): Problem[] {
        const problems: Problem[] = [];
        const say = (named: readonly Named[], how: string) => {
            for (const n of named) {
                if (n.to.begins) continue; // (new Enemy() says so itself as the page runs it)
                if (n.to.kind !== "helper" || !this.family(n.to).some(m => this.side(m) === "match")) continue;
                const m = this.family(n.to).find(m => this.side(m) === "match")!;
                problems.push(problemAt("PTS0007", n.node, `${how} can't ${n.value ? `use ${n.to.name}` : does(n.to)}: it ${this.changes(m)}, which only the match can. ` +
                    `${n.value ? "Call it" : doIt(n.to)} in a @simulate, @on or @command method.`));
            }
        };
        for (const [node] of this.classes.localCommands) say(this.read(node).named, `${(node as ts.MethodDeclaration).name.getText()}, which runs on the page,`);
        for (const cls of this.classes.all) {
            for (const m of cls.methods) {
                if (isPage(m)) {
                    say(this.body(m).named, `${m.name}, which runs on the page,`);
                    this.plainProblem(this.body(m).plain, `${m.name}, which runs on the page,`, problems);
                }
                else if (m.kind === "helper" && this.crosses(m)) say(this.body(m).named, `${m.name}, which ${this.uses(m)},`);
            }
        }
        for (const file of this.sources) {
            say(this.outside(file), "The page");
            this.plainProblem(this.outsidePlain.get(file) ?? [], "The page", problems);
        }
        // A behavior tree's leaves and a state's methods are the match's to run
        for (const { method, node } of this.formCalls()) {
            const m = this.family(method).find(m => this.side(m) === "page");
            if (m) problems.push(problemAt("PTS0007", node, this.refusal(m, null, false)));
        }
        return problems;
    }

    /** The helper of the page's that a call of `m` may run. */
    pageOf(m: SimMethod): SimMethod | undefined {
        return this.family(m).find(x => this.side(x) === "page");
    }

    /** ...and the match's. */
    matchOf(m: SimMethod): SimMethod | undefined {
        return this.family(m).find(x => this.side(x) === "match");
    }

    /** The method a name after a dot is, of a simulated class. */
    named(node: ts.Node): SimMethod | undefined {
        for (const d of this.checker.getSymbolAtLocation(node)?.declarations ?? []) {
            const m = this.byNode.get(d);
            if (m) return m;
        }
        return undefined;
    }

    /** The method declared as `node`. */
    methodAt(node: ts.Node): SimMethod | undefined {
        return this.byNode.get(node);
    }

    /** One of the page's that calls or names the match's: its error is there, and not at its use of the page. */
    private crosses(m: SimMethod): boolean {
        if (this.side(m) !== "mixed" || m.begins) return false;
        const body = this.body(m);
        if (body.changes || !body.page) return false;
        const through = body.named.filter(n => this.family(n.to).some(x => this.match.has(x)));
        return through.every(n => n.value) || this.shown.has(m) && !this.simulated.has(m);
    }

    private classify(): void {
        for (const m of this.helpers) {
            const { page, plain } = this.body(m);
            const changes = m.begins ? { node: m.node, said: `makes ${m.owner.name}` } : this.body(m).changes ?? plain.map(p => this.plainUse(p.to)).find(use => use);
            if (changes) this.match.set(m, changes);
            if (page) this.page.set(m, page);
        }
        // What a helper does through those it calls: the match's first, as a mixed one is no page's
        for (const [of, wants] of [[this.match, () => true], [this.page, (m: SimMethod) => !this.match.has(m)]] as const) {
            for (let grew = true; grew;) {
                grew = false;
                for (const m of this.helpers) {
                    if (of.has(m)) continue;
                    for (const n of this.reached(this.body(m))) {
                        const through = this.family(n.to).find(x => of.has(x) && wants(x));
                        if (!through) continue;
                        of.set(m, { ...of.get(through)!, said: `${doesSo(through)}, which ${of.get(through)!.said.replace(/^(calls|reads|sets) .*?, which /, "")}` });
                        grew = true;
                        break;
                    }
                }
            }
        }
    }

    private follow(): void {
        const go = (into: Set<SimMethod>, named: readonly Named[]) => {
            for (const n of named) for (const m of this.family(n.to)) {
                if (m.kind !== "helper" || into.has(m)) continue;
                if (into !== this.shown && this.side(m) === "page") continue;
                into.add(m);
                go(into, this.reached(this.body(m), into === this.shown ? undefined : this.plain));
                go(this.shown, this.body(m).shown);
            }
        };
        for (const cls of this.classes.all) {
            for (const m of cls.methods) {
                if (m.kind === "helper" ? this.side(m) === "page" : isPage(m)) go(this.shown, this.body(m).named);
                else if (m.kind !== "helper" || m.begins) {
                    go(this.simulated, this.reached(this.body(m), this.plain));
                    if (m.kind === "worker") go(this.worked, this.body(m).named);
                    go(this.shown, this.body(m).shown);
                }
            }
        }
        // A @shouldPredict method is among the methods as a helper, which runs where code calls it: what it calls itself is the match's
        for (const cls of this.classes.all) for (const m of cls.filters ?? []) {
            go(this.simulated, this.reached(this.body(m), this.plain));
            go(this.shown, this.body(m).shown);
        }
        go(this.simulated, [...this.formCalls()].map(f => ({ node: f.node, to: f.method, value: false })));
        for (const file of this.sources) go(this.shown, this.outside(file));
        for (const [node] of this.classes.localCommands) go(this.shown, this.read(node).named);
    }

    private *formCalls(): Iterable<{ method: SimMethod; node: ts.Node }> {
        for (const cls of this.classes.all) {
            for (const bt of cls.behaviorTrees) {
                const under = [bt.root];
                for (let n = under.pop(); n; n = under.pop()) {
                    if (n.leaf) yield { method: n.leaf, node: n.node };
                    under.push(...[...n.children].reverse());
                }
            }
        }
    }

    /** The methods a call of `m` may run: its own, and each that overrides it. */
    family(m: SimMethod): readonly SimMethod[] {
        let found = this.families.get(m);
        if (!found) {
            found = m.isStatic || m.kind !== "helper" || m.begins ? [m]
                : [m, ...this.tree.subtree(m.owner).flatMap(c => c === m.owner ? [] : c.methods.filter(x => x.name === m.name && !x.isStatic))];
            this.families.set(m, found);
        }
        return found;
    }

    /** The declarations a call of `m` may run: of a constructor its fields' starts too, and the one above it where it has none written. */
    bodiesOf(m: SimMethod): readonly ts.Node[] {
        return this.family(m).flatMap(x => {
            if (!x.begins) return [x.node];
            const above = this.tree.calls(x).supers.filter(s => s.begins);
            return [...x.begins.starts.flatMap(s => s.field.node.initializer ?? []), ...x.begins.written ? [x.begins.written] : above.flatMap(a => this.bodiesOf(a))];
        });
    }

    private body(m: SimMethod): Body {
        let found = this.bodies.get(m);
        if (!found) this.bodies.set(m, found = m.begins ? this.begun(m) : this.read(m.node));
        return found;
    }

    /** What a constructor does: its fields' starts, its body, and the constructor above it. */
    private begun(m: SimMethod): Body {
        const { written } = m.begins!, parts = partsOf(m).filter(part => part !== written?.body).map(part => this.read(part, part));
        if (written) parts.push(this.read(written));
        const above: Named[] = this.tree.calls(m).supers.flatMap(to => to.begins ? [{ node: m.node, to, value: false }] : []);
        return {
            changes: parts.find(p => p.changes)?.changes ?? null, page: parts.find(p => p.page)?.page ?? null,
            named: [...parts.flatMap(p => p.named), ...written ? [] : above], shown: parts.flatMap(p => p.shown), plain: parts.flatMap(p => p.plain),
        };
    }

    private readonly plainBodies = new Map<ts.Node, Body>();
    /** What a body names, and what the plain classes' methods it calls do. */
    private reached(body: Body, classes?: Set<ts.Node>): readonly Named[] {
        if (!body.plain.length) return body.named;
        const named = [...body.named], seen = new Set<ts.Node>(), next = body.plain.map(p => p.to);
        for (let at = next.pop(); at; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            classes?.add(at.parent);
            if (classes && isOuter(at)) this.outsiders.add(at);
            const found = this.plainBody(at);
            named.push(...found.named);
            next.push(...found.plain.map(p => p.to));
        }
        return named;
    }

    private plainBody(method: ts.Node): Body {
        let found = this.plainBodies.get(method);
        if (!found) this.plainBodies.set(method, found = this.read(method));
        return found;
    }

    /** What of the match a plain class's method does that the page can't, itself or through those it calls (not its own object's fields: the page may have one too). */
    private plainUse(method: ts.Node, seen = new Set<ts.Node>()): Use | null {
        if (seen.has(method)) return null;
        seen.add(method);
        const { changes, plain } = this.plainBody(method);
        // (The page has a function outside the classes too, and Match's time)
        if (changes && !(isOuter(method) && changes.said.startsWith("reads "))) return changes;
        for (const p of plain) {
            const use = this.plainUse(p.to, seen);
            if (use) return use;
        }
        return null;
    }

    /**
     * Where a plain class's `method`, called on an object the list or Map `kept` holds, changes what `kept` holds, itself
     * or through those it calls (`self.parts[0]!.go(...)`): the object is out of it for the call, and is put back over that.
     */
    changesKept(method: ts.Node, kept: ts.Symbol): ts.Node | null {
        const seen = new Set<ts.Node>(), next: ts.Node[] = [method];
        for (let at = next.pop(); at; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            let found: ts.Node | null = null;
            const visit = (n: ts.Node, from = this.classes.changed(n, name => CHANGES.has(name))): void => {
                for (let place = from; place && !found;) {
                    if (ts.isPropertyAccessExpression(place) && this.checker.getSymbolAtLocation(place.name) === kept
                        || ts.isIdentifier(place) && this.checker.getSymbolAtLocation(place) === kept) found = n;
                    const named = this.classes.named(place), listed = named && sourcesOf(named.of);
                    if (listed) {
                        for (const one of listed) visit(n, one);
                        return;
                    }
                    place = named?.of ?? (ts.isPropertyAccessExpression(place) || ts.isElementAccessExpression(place) || ts.isNonNullExpression(place)
                        || ts.isParenthesizedExpression(place) || ts.isCallExpression(place) ? place.expression as ts.Expression : null);
                }
                if (!found) ts.forEachChild(n, c => visit(c));
            };
            visit(at);
            if (found) return found;
            next.push(...this.calledBy(at));
        }
        return null;
    }

    /** How far in what `kept` holds the change `n` is: 1 for one of itself (a push, an element replaced), 2 for one in an element. 0: it's none, or gives it another whole. `path`: only one in what is there in it (changedAt). */
    private changedIn(n: ts.Node, kept: ts.Symbol, path: readonly string[] = []): number {
        const at = this.changedAt(n, kept);
        return at && path.every((step, i) => at[i] === step) ? at.length : 0;
    }

    /** Where in what `kept` holds the change `n` is, from `kept`: a field's name, "[]" for an element, "()" for a method that changes what it's called on. Null where it's none. */
    changedAt(n: ts.Node, kept: ts.Symbol): readonly string[] | null {
        const at = this.changers(n.getSourceFile()).of.get(n)?.find(c => c.kept === kept);
        return at && !at.by.some(made => this.naming.takenBefore(made, n)) ? at.path : null;
    }

    /** What has the object that `n` changes in it, from the nearest. */
    private changesOn(n: ts.Node): Changing[] {
        const place = this.classes.changed(n, name => CHANGES.has(name)), found: Changing[] = [];
        if (!place) return found;
        this.changedFrom(place, n, ts.isCallExpression(n) ? ["()"] : [], [], found); // A method's own object is changed in place
        return found;
    }

    /** ...from `place`, which has what `n` changes at `path`. */
    private changedFrom(place: ts.Expression, n: ts.Node, path: readonly string[], by: readonly ts.Node[], found: Changing[]): void {
        for (let at = place; ;) {
            const picked = path.length ? pickOf(at) : null;
            if (picked) { // [...this.ps].sort(...)[0]!.hp = 1; this.ps.filter(...).pop();
                if (path[0] !== "[]" || path.length < 2) return; // (Only the new list)
                at = picked.of;
                continue;
            }
            const symbol = ts.isPropertyAccessExpression(at) ? this.checker.getSymbolAtLocation(at.name) : ts.isIdentifier(at) ? this.checker.getSymbolAtLocation(at) : undefined;
            if (symbol) found.push({ kept: symbol, path, by });
            if (!path.length && ts.isIdentifier(at)) return; // slot = other: the variable names another
            if (ts.isParenthesizedExpression(at) || ts.isNonNullExpression(at) || ts.isAsExpression(at)) at = at.expression;
            else if (ts.isPropertyAccessExpression(at) || ts.isElementAccessExpression(at)) {
                if (ts.isPropertyAccessExpression(at) && this.classes.isReference(at.expression)) return; // cell.owner.hp -= 1 is the owner's
                path = [ts.isPropertyAccessExpression(at) ? at.name.text : "[]", ...path];
                at = at.expression;
            } else if (ts.isCallExpression(at) && ts.isPropertyAccessExpression(at.expression)) {
                if (!["filter", "slice", "values"].includes(at.expression.name.text)) path = ["[]", ...path]; // this.cells.get(3)!.hp = 1
                at = at.expression.expression;
            } else if (ts.isArrayLiteralExpression(at)) {
                // for (const slot of [this.top, ...this.bag]) slot.count += 1;
                const [first, ...rest] = path;
                if (first === "[]" && rest.length) for (const e of at.elements) this.changedFrom(ts.isSpreadElement(e) ? e.expression : e, n, ts.isSpreadElement(e) ? path : rest, by, found);
                return;
            } else {
                // for (const brain of this.brains) brain.tick(); const brain = this.brains[0]!; brain.tick();
                const named = this.classes.named(at);
                if (!named) return;
                by = [...by, symbol!.valueDeclaration!];
                if (named.each) path = ["[]", ...path];
                at = named.of;
            }
        }
    }

    private readonly changersOf = new Map<ts.SourceFile, Changers>();

    /** The code of `file` that changes something or waits, in its order: asked for again and again, and little of all there is. */
    private changers(file: ts.SourceFile): Changers {
        const known = this.changersOf.get(file);
        if (known) return known;
        const all: ts.Node[] = [], of = new Map<ts.Node, readonly Changing[]>(), by = new Map<ts.Symbol, ts.Node[]>();
        const visit = (n: ts.Node): void => {
            const on = this.changesOn(n);
            if (on.length || ts.isAwaitExpression(n)) all.push(n);
            if (on.length) of.set(n, on);
            for (const { kept } of on) {
                const those = by.get(kept);
                if (!those) by.set(kept, [n]);
                else if (those[those.length - 1] !== n) those.push(n);
            }
            ts.forEachChild(n, visit);
        };
        visit(file);
        const made = { all, of, by };
        this.changersOf.set(file, made);
        return made;
    }

    /** ...of `root`. */
    private changersIn(root: ts.Node): ts.Node[] {
        const { all } = this.changers(root.getSourceFile()), found: ts.Node[] = [];
        let low = 0;
        for (let high = all.length; low < high;) {
            const mid = (low + high) >> 1;
            if (all[mid]!.pos < root.pos) low = mid + 1;
            else high = mid;
        }
        for (; low < all.length && all[low]!.pos <= root.end; low++) if (all[low]!.end <= root.end) found.push(all[low]!);
        return found;
    }

    /** Whether running `method` may change what `kept` holds, at least this deep in it (changedIn), or give it another whole (0). */
    private reachesIn(method: ts.Node, kept: ts.Symbol, least: number, path: readonly string[] = []): boolean {
        const seen = new Set<ts.Node>(), next: ts.Node[] = [method];
        let found = false;
        for (let at = next.pop(); at && !found; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            found = this.changersIn(at).some(n => least ? this.changedIn(n, kept, path) >= least : this.gives(n, kept));
            next.push(...this.calledBy(at));
        }
        return found;
    }

    /** Whether `n` is `kept = ...`, `kept += ...` or `kept++`. */
    private gives(n: ts.Node, kept: ts.Symbol): boolean {
        const steps = ts.isPostfixUnaryExpression(n) || ts.isPrefixUnaryExpression(n) && (n.operator === ts.SyntaxKind.PlusPlusToken || n.operator === ts.SyntaxKind.MinusMinusToken);
        const left = ts.isBinaryExpression(n) && isAssignment(n.operatorToken.kind) ? n.left : steps ? (n as ts.PostfixUnaryExpression).operand : null;
        if (!left) return false;
        return this.checker.getSymbolAtLocation(ts.isPropertyAccessExpression(left) ? left.name : left) === kept;
    }

    /** What `changers` has by what it changes, of every file. */
    private changersBy(): ReadonlyMap<ts.Symbol, readonly ts.Node[]> {
        if (this.changedBy) return this.changedBy;
        const all = this.changedBy = new Map<ts.Symbol, ts.Node[]>();
        for (const file of this.sources) for (const [kept, by] of this.changers(file).by) {
            const those = all.get(kept);
            if (those) those.push(...by);
            else all.set(kept, [...by]);
        }
        return all;
    }

    private changedBy: Map<ts.Symbol, ts.Node[]> | undefined;

    private readonly changing = new Map<ts.Symbol, { readonly at: ts.Node; readonly deep: number; readonly setsUp: boolean }[]>();

    /** Every change in the game's code of what `kept` holds, and each `kept = ...` (0 deep). */
    private changesOf(kept: ts.Symbol): readonly { readonly at: ts.Node; readonly deep: number; readonly setsUp: boolean }[] {
        let all = this.changing.get(kept);
        if (all) return all;
        this.changing.set(kept, all = []);
        for (const n of this.changersBy().get(kept) ?? []) {
            const place = this.gives(n, kept) ? null : this.classes.changed(n, () => false); // this.gold += 1
            const itself = !!place && ts.isPropertyAccessExpression(place) && !ts.isCallExpression(n) && this.checker.getSymbolAtLocation(place.name) === kept;
            const deep = itself || this.gives(n, kept) ? 0 : this.changedIn(n, kept) || -1;
            if (deep >= 0) all.push({ at: n, deep, setsUp: this.setsUp(n) });
        }
        return all;
    }

    private readonly settled = new Map<SimStruct, boolean>();

    /**
     * Whether nothing in the game's code changes a `struct` once it's made, so a copy of one is never told from it:
     * `class Point { constructor(readonly x: f32, readonly y: f32) {} plus(o: Point): Point { ... } }`.
     */
    isSettled(struct: SimStruct): boolean {
        const known = this.settled.get(struct);
        if (known !== undefined) return known;
        this.settled.set(struct, false); // One that holds itself
        const own = (n: ts.Node): boolean => {
            let around: ts.Node = n;
            while (around.parent && !ts.isFunctionLike(around)) around = around.parent;
            return ts.isConstructorDeclaration(around) && kinds.includes(around.parent) && n.getText().startsWith("this.");
        };
        // A class that is under another, or may be null, is kept with those: each says its own fields
        const kinds: readonly ts.Node[] = struct.family ? [...struct.family.members.keys()] : [struct.node];
        const whole = (type: PType): boolean => type.k === "maybe" ? whole(type.of) : type.k === "struct" ? this.isSettled(type.of)
            : ["float", "int", "bool", "enum", "text", "player"].includes(type.k);
        const settled = !struct.broken && struct.fields.every(f => whole(f.type))
            && kinds.every(kind => (this.changedBelow.get(kind) ?? []).every(by => by !== null && by.every(own)));
        this.settled.set(struct, settled);
        return settled;
    }

    private below: ReadonlyMap<ts.Node, readonly (readonly ts.Node[] | null)[]> | null = null;

    /**
     * What changes a field that is declared in a class or a type, by that and by all around it: null for a pattern. (By where
     * the field is declared: `list[0]!.x` has a symbol of its own for it)
     */
    private get changedBelow(): ReadonlyMap<ts.Node, readonly (readonly ts.Node[] | null)[]> {
        if (this.below) return this.below;
        const below = new Map<ts.Node, (readonly ts.Node[] | null)[]>(), put = (field: ts.Symbol, by: readonly ts.Node[] | null): void => {
            const around = new Set<ts.Node>();
            for (const d of field.declarations ?? []) for (let at: ts.Node | undefined = d.parent; at && !ts.isSourceFile(at); at = at.parent) around.add(at);
            for (const at of around) {
                const had = below.get(at);
                if (had) had.push(by);
                else below.set(at, [by]);
            }
        };
        for (const file of this.sources) {
            for (const [field, by] of this.changers(file).by) put(field, by);
            for (const field of this.swapped(file)) put(field, null);
        }
        return this.below = below;
    }

    private readonly swaps = new Map<ts.SourceFile, readonly ts.Symbol[]>();

    /** The fields of `file` that a pattern gives values: `[at.x, at.y] = [at.y, at.x]`. */
    private swapped(file: ts.SourceFile): readonly ts.Symbol[] {
        const known = this.swaps.get(file);
        if (known) return known;
        const found: ts.Symbol[] = [];
        const visit = (n: ts.Node, given: boolean): void => {
            const symbol = given && ts.isPropertyAccessExpression(n) ? this.checker.getSymbolAtLocation(n.name) : undefined;
            if (symbol) found.push(symbol);
            const pattern = ts.isBinaryExpression(n) && n.operatorToken.kind === ts.SyntaxKind.EqualsToken && (ts.isArrayLiteralExpression(n.left) || ts.isObjectLiteralExpression(n.left)) ? n.left : null;
            ts.forEachChild(n, child => visit(child, given || child === pattern));
        };
        visit(file, false);
        this.swaps.set(file, found);
        return found;
    }

    /**
     * What changes the object at `path` in what the field `kept` holds, anywhere in the game's code, where it may run once
     * `since` has: what fills a new object's own field as that spawns runs before any other code.
     */
    changesAt(kept: ts.Symbol, path: readonly string[], since: ts.Node): ts.Node | null {
        let within = since;
        while (within.parent && !ts.isFunctionLike(within)) within = within.parent;
        return this.changesOf(kept).find(c => c.deep > path.length && this.changedIn(c.at, kept, path) > path.length
            && (!c.setsUp || c.at.pos >= within.pos && c.at.end <= within.end && !!runsAfter(since, within, [c.at])))?.at ?? null;
    }

    /**
     * What changes the field `kept` while a method waits, as any of the game's code may run then: at least this deep in it
     * (changedIn), or giving it another whole (0). A method's own variables are changed by no other code.
     */
    whileWaiting(kept: ts.Symbol, least: number, counts = (_: ts.Node, deep: number) => deep >= least, path: readonly string[] = []): ts.Node | null {
        if (!(kept.flags & ts.SymbolFlags.Property)) return null;
        return this.changesOf(kept).find(c => !c.setsUp && (least > 0) === (c.deep > 0) && counts(c.at, c.deep) && (!path.length || this.changedIn(c.at, kept, path) > 0))?.at ?? null;
    }

    /** What `is` finds in the code that making an object by the constructor `maker` runs, or null. */
    asMade(maker: SimMethod, is: (n: ts.Node) => boolean): ts.Node | null {
        const seen = new Set<ts.Node>(), next = [...this.bodiesOf(maker)];
        const find = (n: ts.Node): ts.Node | undefined => is(n) ? n : ts.forEachChild(n, find);
        for (let at = next.pop(); at; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            const found = find(at);
            if (found) return found;
            next.push(...this.calledBy(at));
        }
        return null;
    }

    /** Whether making a plain class's object by `made` does more than fill it: its constructor changes what it's handed, or something of the match. */
    doesMore(made: ts.NewExpression): boolean {
        const seen = new Set<ts.Node>(), next = [...this.plainCalled(made)];
        const more = (n: ts.Node): boolean => {
            let place: ts.Node | null = this.classes.changed(n, name => CHANGES.has(name));
            if (place && ts.isIdentifier(place) && !ts.isCallExpression(n)) place = null; // i++: a variable of its own
            while (place && (ts.isPropertyAccessExpression(place) || ts.isElementAccessExpression(place) || ts.isNonNullExpression(place) || ts.isParenthesizedExpression(place))) place = place.expression;
            return !!place && place.kind !== ts.SyntaxKind.ThisKeyword && place.kind !== ts.SyntaxKind.SuperKeyword || !!ts.forEachChild(n, more);
        };
        for (let at = next.pop(); at; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            const own = this.byNode.get(at);
            if ((own ? this.body(own) : this.plainBody(at)).changes || !own && more(at)) return true;
            next.push(...this.calledBy(at));
        }
        return false;
    }

    /** Whether `n` fills a field of its own object as that spawns, before any method of it could wait: `@on(Events.Spawned) fill() { this.items.push(1); }`. */
    private setsUp(n: ts.Node): boolean {
        let around: ts.Node = n;
        while (around.parent && !ts.isFunctionLike(around)) around = around.parent;
        const own = this.byNode.get(around);
        if (!own || own.kind !== "on" && !own.begins || own.isStatic || own.owner.base) return false;
        const first = own.begins ? own : own.owner.methods.find(m => !m.isStatic && (m.event === "EarlySpawned" || m.event === "Spawned"));
        if (own !== first || !n.getText().startsWith("this.")) return false;
        const { plain, named } = this.body(own);
        let before = [...plain, ...named].every(c => c.node.pos > n.end);
        const visit = (c: ts.Node): void => {
            if (ts.isAwaitExpression(c) && c.pos < n.pos) before = false;
            ts.forEachChild(c, visit);
        };
        visit(around);
        // (In a loop, what comes after it comes before it too)
        for (let at = n; at !== around; at = at.parent) if (ts.isIterationStatement(at, false) && named.some(c => c.node.pos >= at.pos && c.node.end <= at.end)) return false;
        return before;
    }

    /**
     * What in `root` changes what `kept` holds (reachesIn), itself, by what it calls, or by a wait, while which other code
     * does. No `kept` is one that the caller changes: every wait. `path`: only what is there in it (changedAt).
     */
    changesIn(root: ts.Node, kept: ts.Symbol | null, least: number, path: readonly string[] = []): ts.Node[] {
        const found: ts.Node[] = [], waited = !kept || !!this.whileWaiting(kept, least, undefined, path);
        for (const n of this.changersIn(root)) if (ts.isAwaitExpression(n) ? waited : kept && (least ? this.changedIn(n, kept, path) >= least : this.gives(n, kept))) found.push(n);
        if (!kept) return found;
        const { plain, named } = this.doings(root), called = (n: ts.Node) => ts.isCallExpression(n.parent.parent) && n.parent.parent.expression === n.parent ? n.parent.parent : n;
        for (const p of plain) if (this.reachesIn(p.to, kept, least, path)) found.push(called(p.node));
        for (const n of named) if (n.to.kind === "helper" && !n.value && this.bodiesOf(n.to).some(m => this.reachesIn(m, kept, least, path))) found.push(called(n.node));
        return found.sort((a, b) => a.pos - b.pos);
    }

    /** What in `root` does what `is` finds of the code that changes something: itself, by what it calls, or by a wait, while which other code may do it to a field of `kept`. */
    doing(root: ts.Node, is: (n: ts.Node) => boolean, kept: readonly ts.Symbol[]): ts.Node[] {
        const found: ts.Node[] = [];
        const waited = kept.some(k => !!(k.flags & ts.SymbolFlags.Property) && this.changesOf(k).some(c => !c.setsUp && is(c.at)));
        for (const n of this.changersIn(root)) if (ts.isAwaitExpression(n) ? waited : is(n)) found.push(n);
        const { plain, named } = this.doings(root), called = (n: ts.Node) => ts.isCallExpression(n.parent.parent) && n.parent.parent.expression === n.parent ? n.parent.parent : n;
        for (const p of plain) if (this.runs(p.to, is)) found.push(called(p.node));
        for (const n of named) if (n.to.kind === "helper" && !n.value && this.bodiesOf(n.to).some(m => this.runs(m, is))) found.push(called(n.node));
        return found.sort((a, b) => a.pos - b.pos);
    }

    /** Whether the change `n` is of something that `root` looks at, itself or by what it calls. */
    isAsked(n: ts.Node, root: ts.Node): boolean {
        return !!this.changers(n.getSourceFile()).of.get(n)?.some(c => this.looks(root, [c.kept]));
    }

    /** Whether `root` may look at what one of `kept` has, itself or by what it calls: a wait may, as other code runs. `but`: where naming one doesn't count. */
    looks(root: ts.Node, kept: readonly ts.Symbol[], but: (n: ts.Identifier) => boolean = () => false): boolean {
        const seen = new Set<ts.Node>(), next: ts.Node[] = [root];
        const sees = (n: ts.Node): boolean => ts.isAwaitExpression(n) || ts.isIdentifier(n) && kept.includes(this.checker.getSymbolAtLocation(n)!) && !but(n) || !!ts.forEachChild(n, sees);
        for (let at = next.pop(); at; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            if (sees(at)) return true;
            next.push(...this.calledBy(at));
        }
        return false;
    }

    /** Whether `e` gives the same each time it's worked out, while no other code changes anything: `this.bag[this.at]`, not `this.bag[this.next()]` where `next` counts on. */
    steady(e: ts.Node): boolean {
        const seen = new Set<ts.Node>(), next: ts.Node[] = [e];
        const rolls = (n: ts.Node): boolean => ts.isPropertyAccessExpression(n) && n.getText() === "Math.random" || !!ts.forEachChild(n, rolls);
        for (let at = next.pop(); at; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            if (this.changersIn(at).length || rolls(at)) return false;
            next.push(...this.calledBy(at));
        }
        return true;
    }

    /** What of `is` running the method may do, itself or by what it calls. */
    private runs(method: ts.Node, is: (n: ts.Node) => boolean): boolean {
        const seen = new Set<ts.Node>(), next: ts.Node[] = [method];
        for (let at = next.pop(); at; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            if (this.changersIn(at).some(is)) return true;
            next.push(...this.calledBy(at));
        }
        return false;
    }

    /**
     * Where `name`, a copy the match has of what `kept` holds, is read in `root` once that may have changed: TypeScript's
     * is the one that changed. `least`: 2 where it's an element of it, 1 where it's the whole.
     */
    staleAfter(name: ts.Symbol, root: ts.Node, kept: ts.Symbol | null, least: number, path: readonly string[] = [], list?: ListIn): { readonly use: ts.Node; readonly by: ts.Node } | null {
        const uses: ts.Node[] = [], isOne = !!kept && this.depthOf(list ? list.type : this.checker.getTypeOfSymbol(kept)) > this.depthOf(this.checker.getTypeOfSymbol(name));
        const within = list?.path ?? [];
        const visit = (n: ts.Node): void => {
            // (How many a list of them has is the same in the copy, and not how many one of its lists has)
            if (ts.isIdentifier(n) && n.parent !== name.valueDeclaration && this.checker.getSymbolAtLocation(n) === name && !onlyAsked(n)
                && !(least === 2 && !path.length && !isOne && ts.isPropertyAccessExpression(n.parent) && n.parent.name.text === "length")) uses.push(n);
            ts.forEachChild(n, visit);
        };
        visit(root);
        if (!uses.length) return null;
        const made = name.valueDeclaration!;
        for (const by of this.changesIn(root, kept, within.length + least, [...within, ...path])) {
            if (ts.isVariableDeclaration(made) && by.pos < made.end && by.end >= made.pos) continue;
            // One before it's made has no part in it
            if (made.pos > by.end) continue;
            const use = runsAfter(by, root, uses) ?? this.nextTurn(by, root, uses, kept, least, within);
            if (use) return { use, by };
        }
        return null;
    }

    /** ...of what the list in the place `list` holds, wherever that is: `this.rows[1]`. */
    staleOf(name: ts.Symbol, root: ts.Node, list: ts.Expression): { readonly use: ts.Node; readonly by: ts.Node; readonly waits: ts.Node | null } | null {
        for (const { kept, path } of this.naming.holders({ of: list, each: false })) {
            const stale = this.staleAfter(name, root, kept, 2, [], { path, type: this.checker.getTypeAtLocation(list) });
            if (stale) return { ...stale, waits: ts.isAwaitExpression(stale.by) ? this.whileWaiting(kept, path.length + 2, undefined, path) : null };
        }
        return null;
    }

    /** How many lists are in each other in what `of` is: 2 for `i32[][]`, and for a Map of lists. */
    private depthOf(of: ts.Type): number {
        let depth = 0;
        for (let type: ts.Type | undefined = this.checker.getNonNullableType(of); type && (this.checker.isArrayType(type) || /^(?:Readonly)?Map$/.test(type.getSymbol()?.name ?? "")); depth++) {
            type = this.checker.getTypeArguments(type as ts.TypeReference).at(-1);
        }
        return depth;
    }

    /**
     * What a turn of a loop, or of the function of a list's method, changes that a later one reads of its own, `name`, where they go over
     * a copy of what the place `of` holds, or with `each` the list there: `for (const p of this.ps.filter(...)) { sum += p.x; this.ps[1]!.x = 50; }`.
     * `turn`: what each runs.
     */
    staleTurn(turn: ts.Node, name: ts.Symbol, of: ts.Expression, each = true): ts.Node | null {
        const fields = new Set<string>();
        let whole = false;
        const visit = (n: ts.Node): void => {
            if (ts.isIdentifier(n) && this.checker.getSymbolAtLocation(n) === name && !onlyAsked(n)) {
                const on = n.parent, symbol = ts.isPropertyAccessExpression(on) && on.expression === n ? this.checker.getSymbolAtLocation(on.name) : undefined;
                if (symbol && symbol.flags & ts.SymbolFlags.Property && this.classes.structOfType(this.checker.getTypeAtLocation(n))) fields.add(symbol.name);
                else whole = true;
            }
            ts.forEachChild(n, visit);
        };
        visit(turn);
        const loop = ts.isForOfStatement(turn.parent) ? turn.parent : null, paths = whole ? [[]] : fields.size ? [...fields, "()"].map(f => [f]) : [];
        return this.naming.holders({ of, each }).flatMap(({ kept, path: within }) => paths.flatMap(path => this.changesIn(turn, kept, within.length + 1, [...within, ...path])))
            .find(by => !loop || runsAfter(by, loop, [turn])) ?? null;
    }

    /**
     * ...by the next turn of a loop over it, which `by` is in: `for (const s of slots) { sum += s.count; this.bag[2]!.count = 50; }`
     * goes over the copy, from before. A new list of the objects (`slots.filter(...)`) has the same ones, and no more.
     */
    private nextTurn(by: ts.Node, root: ts.Node, uses: readonly ts.Node[], kept: ts.Symbol | null, least: number, within: readonly string[]): ts.Node | null {
        for (let at = by; at !== root && at.parent; at = at.parent) {
            const loop = at.parent;
            if (!ts.isForOfStatement(loop) || loop.statement !== at) continue;
            const use = uses.find(u => u.pos >= loop.expression.pos && u.end <= loop.expression.end);
            if (!use || !runsAfter(by, loop, [loop.statement])) continue;
            let over = loop.expression;
            while (ts.isParenthesizedExpression(over) || ts.isNonNullExpression(over) || ts.isAsExpression(over)
                || ts.isCallExpression(over) && ts.isPropertyAccessExpression(over.expression) && ["values", "keys", "entries"].includes(over.expression.name.text)) {
                over = ts.isCallExpression(over) ? (over.expression as ts.PropertyAccessExpression).expression : over.expression;
            }
            const objects = !kept || this.changesIn(loop.statement, kept, within.length + 2, within).includes(by);
            if (objects ? this.namesOf(loop).some(name => this.readIn(loop.statement, name)) : least < 2 && over === use) return use;
        }
        return null;
    }

    /** The variables that a loop has for what each turn is of. */
    private namesOf(loop: ts.ForOfStatement): ts.Symbol[] {
        const found: ts.Symbol[] = [];
        const visit = (n: ts.Node): void => {
            if (ts.isIdentifier(n) && (ts.isVariableDeclaration(n.parent) || ts.isBindingElement(n.parent)) && n.parent.name === n) found.push(this.checker.getSymbolAtLocation(n)!);
            ts.forEachChild(n, visit);
        };
        visit(loop.initializer);
        return found;
    }

    /** Whether `n` names `name`. */
    readIn(n: ts.Node, name: ts.Symbol): boolean {
        return ts.isIdentifier(n) && this.checker.getSymbolAtLocation(n) === name || !!ts.forEachChild(n, c => this.readIn(c, name));
    }

    /** ...of the parameter `at` of `method`, given what `kept` holds, of what it takes from it, and of those it hands it on to. */
    staleParameter(method: ts.Node, at: number, kept: ts.Symbol | null, least: number, seen = new Set<ts.Node>()): { readonly use: ts.Node; readonly by: ts.Node } | null {
        const { parameters, body } = method as ts.MethodDeclaration, p = parameters[at], symbol = p && this.checker.getSymbolAtLocation(p.name);
        if (!symbol || !body || seen.has(p)) return null;
        seen.add(p);
        const here = this.staleAfter(symbol, body, kept, least);
        if (here) return here;
        let found: { readonly use: ts.Node; readonly by: ts.Node } | null = null;
        const visit = (n: ts.Node): void => {
            if (found) return;
            const taken = this.takenFrom(n, symbol), part = !taken && this.partFrom(n, symbol);
            if (taken) found = this.staleAfter(taken.name, taken.root, kept, 2);
            // const slot = bag.slot;  (a change of what is in it: another slot in the bag is another's)
            else if (part) found = this.staleAfter(part.name, part.root, kept, least + part.path.length, least === 2 ? ["[]", ...part.path] : part.path);
            if (found) return;
            if (ts.isIdentifier(n) && this.checker.getSymbolAtLocation(n) === symbol) {
                const on = this.goes(n);
                if (on && on !== true) for (const o of on) found ??= this.staleParameter(o.to, o.at, kept, least, seen);
            }
            ts.forEachChild(n, visit);
        };
        visit(body);
        return found;
    }

    /** The variable `n` makes of an object that the list or the Map `from` has, and where it's there: `const cell = cells.find(...)!`, `for (const cell of cells)`. */
    private takenFrom(n: ts.Node, from: ts.Symbol): { readonly name: ts.Symbol; readonly root: ts.Node } | null {
        if (!ts.isVariableDeclaration(n) || !ts.isIdentifier(n.name)) return null;
        const loop = ts.isForOfStatement(n.parent.parent) ? n.parent.parent : null;
        let e = loop ? loop.expression : n.initializer;
        while (e && (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e)
            || ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && ["find", "get", "filter", "slice", "values"].includes(e.expression.name.text))) {
            e = ts.isCallExpression(e) ? (e.expression as ts.PropertyAccessExpression).expression : e.expression;
        }
        if (!e || !ts.isIdentifier(e) || this.checker.getSymbolAtLocation(e) !== from) return null;
        const type = this.checker.getTypeAtLocation(n.name), of = this.checker.isArrayType(type) ? this.checker.getTypeArguments(type as ts.TypeReference)[0]! : type;
        const name = this.classes.structOfType(of) && this.checker.getSymbolAtLocation(n.name);
        if (!name) return null;
        return { name, root: loop ? loop.statement : linesAround(n) };
    }

    /** ...of what is in the object `from`, or in one of its lists: `const slot = bag.slot;`, `const first = bag.slots[0]!;`, and its place there (changedAt). */
    private partFrom(n: ts.Node, from: ts.Symbol): { readonly name: ts.Symbol; readonly root: ts.Node; readonly path: readonly string[] } | null {
        if (!ts.isVariableDeclaration(n) || !ts.isIdentifier(n.name) || !n.initializer || !this.classes.isKept(this.checker.getTypeAtLocation(n.name))) return null;
        const path: string[] = [];
        for (let e = n.initializer; ;) {
            if (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e)) e = e.expression;
            else if (ts.isPropertyAccessExpression(e) && !this.classes.isReference(e.expression)) {
                path.unshift(e.name.text);
                e = e.expression;
            } else if (ts.isElementAccessExpression(e)) {
                path.unshift("[]");
                e = e.expression;
            } else if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && ["find", "get", "at"].includes(e.expression.name.text)) {
                path.unshift("[]");
                e = e.expression.expression;
            } else if (ts.isIdentifier(e)) {
                const at = this.checker.getSymbolAtLocation(e), name = this.checker.getSymbolAtLocation(n.name);
                if (at === from) return path.length && name ? { name, root: linesAround(n), path } : null;
                const made = at?.valueDeclaration;
                if (!made || made === n || !ts.isVariableDeclaration(made) || !made.initializer || !(ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const)) return null;
                e = made.initializer; // (const slot = bag.slot; const items = slot.items;)
            } else return null;
        }
    }

    private readonly refound = new Map<ts.Node, boolean>();

    /**
     * Whether a plain class's `method` changes the object it's called on: by name (Classes.plainChanges), or perhaps
     * another way before it reads it again (`g.brain.go(1); return this.state;`), where a copy would still have the old.
     */
    changesOwn(method: ts.Node): boolean {
        if (this.classes.plainChanges(method)) return true;
        const known = this.refound.get(method);
        if (known !== undefined) return known;
        const seen = new Set<ts.Node>(), next: ts.Node[] = [method];
        let found = false;
        for (let at = next.pop(); at && !found; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            found = this.readsAfter(at);
            for (const { node, to } of this.plainBody(at).plain) {
                // Those it calls on itself are handed it
                if (ts.isPropertyAccessExpression(node.parent) && node.parent.name === node && this.classes.ownPlace(node.parent.expression)) next.push(to);
            }
        }
        this.refound.set(method, found);
        return found;
    }

    /** Whether `method` reads its own object after something that may change it through where the match keeps it. */
    private readsAfter(method: ts.Node): boolean {
        const own = ts.isClassLike(method.parent) ? this.classes.structs.get(method.parent as ts.ClassDeclaration) : undefined;
        if (!own) return false;
        const uses: ts.Node[] = [];
        const visit = (n: ts.Node): void => {
            if (n.kind === ts.SyntaxKind.ThisKeyword) uses.push(n);
            ts.forEachChild(n, visit);
        };
        visit(method);
        const { plain, named } = this.plainBody(method);
        const changing: ts.Node[] = [];
        const direct = (n: ts.Node): void => {
            if (this.changesOne(n, own)) changing.push(n);
            ts.forEachChild(n, direct);
        };
        direct(method);
        for (const p of plain) if (this.reachesOne(p.to, own)) changing.push(p.node);
        for (const n of named) if (n.to.kind === "helper" && this.bodiesOf(n.to).some(m => this.reachesOne(m, own))) changing.push(n.node);
        return changing.some(n => {
            // From the statement it is in, or the whole of the loop that is in
            let from: ts.Node = n;
            while (!ts.isStatement(from)) from = from.parent;
            for (let up: ts.Node = from; up !== method; up = up.parent) if (ts.isIterationStatement(up, false)) from = up;
            return uses.some(u => u.pos >= from.pos && !(u.pos >= n.pos && u.end <= n.end));
        });
    }

    /** Whether `n` changes an object of `own`, or what has one, that an entity or a class keeps. */
    private changesOne(n: ts.Node, own: SimStruct, from = this.classes.changed(n, name => CHANGES.has(name)), one = false): boolean {
        const place = this.classes.changed(n, name => CHANGES.has(name));
        if (!place || !from) return false;
        for (let at: ts.Expression = from; ;) {
            // The object itself being another from now on (g.brain = new Machine()) leaves this one as it was
            if (at !== place || ts.isCallExpression(n) && this.classes.plainRuns((n.expression as ts.PropertyAccessExpression).name)) {
                const struct = this.classes.structOfType(this.checker.getTypeAtLocation(at));
                one ||= !!struct && this.classes.holds(struct, own);
            }
            if (this.classes.isReference(at) || ts.isIdentifier(at) && !!((this.checker.getSymbolAtLocation(at)?.flags ?? 0) & (ts.SymbolFlags.Class | ts.SymbolFlags.Alias))) return one;
            if (ts.isPropertyAccessExpression(at) || ts.isElementAccessExpression(at) || ts.isNonNullExpression(at) || ts.isParenthesizedExpression(at)
                || ts.isAsExpression(at)) at = at.expression;
            else if (ts.isCallExpression(at) && ts.isPropertyAccessExpression(at.expression)) at = at.expression.expression;
            else {
                const named = this.classes.named(at);
                if (!named) return false; // A variable's
                const listed = sourcesOf(named.of), had = one;
                if (listed) return listed.some(e => this.changesOne(n, own, e, had));
                at = named.of;
            }
        }
    }

    private readonly reaching = new Map<ts.Node, Map<SimStruct, boolean>>();

    /** Whether running `method` runs a change `changesOne` finds. */
    private reachesOne(method: ts.Node, own: SimStruct): boolean {
        let known = this.reaching.get(method);
        if (!known) this.reaching.set(method, known = new Map());
        const before = known.get(own);
        if (before !== undefined) return before;
        const seen = new Set<ts.Node>(), next: ts.Node[] = [method];
        let found = false;
        const visit = (n: ts.Node): void => {
            found ||= this.changesOne(n, own);
            if (!found) ts.forEachChild(n, visit);
        };
        for (let at = next.pop(); at && !found; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            visit(at);
            next.push(...this.calledBy(at));
        }
        known.set(own, found);
        return found;
    }

    private readonly replacing = new Map<ts.Node, Map<SimStruct, boolean>>();

    /** Whether running `method` may give a place that has an object of `own` another. */
    private replaces(method: ts.Node, own: SimStruct): boolean {
        let known = this.replacing.get(method);
        if (!known) this.replacing.set(method, known = new Map());
        const before = known.get(own);
        if (before !== undefined) return before;
        const seen = new Set<ts.Node>(), next: ts.Node[] = [method];
        let found = false;
        const visit = (n: ts.Node): void => {
            found ||= this.replacesOne(n, own);
            if (!found) ts.forEachChild(n, visit);
        };
        for (let at = next.pop(); at && !found; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            visit(at);
            next.push(...this.calledBy(at));
        }
        known.set(own, found);
        return found;
    }

    /** Whether `n` gives a place an entity or a class keeps, which has an object of `own` or what one is in, another (`wolf.state = new Hunt()`). */
    private replacesOne(n: ts.Node, own: SimStruct, from?: ts.Expression): boolean {
        if (!ts.isBinaryExpression(n) || n.operatorToken.kind !== ts.SyntaxKind.EqualsToken) return false;
        const struct = this.classes.structOfType(this.checker.getTypeAtLocation(n.left));
        if (!struct || !this.classes.holds(struct, own)) return false;
        for (let at: ts.Expression = from ?? n.left; ;) {
            if (this.classes.isReference(at) || ts.isIdentifier(at) && !!((this.checker.getSymbolAtLocation(at)?.flags ?? 0) & (ts.SymbolFlags.Class | ts.SymbolFlags.Alias))) return true;
            const named = this.classes.named(at), listed = named && sourcesOf(named.of);
            if (listed) return listed.some(one => this.replacesOne(n, own, one));
            if (!named && !ts.isPropertyAccessExpression(at) && !ts.isElementAccessExpression(at) && !ts.isNonNullExpression(at) && !ts.isParenthesizedExpression(at)) return false;
            at = named?.of ?? (at as ts.PropertyAccessExpression).expression;
        }
    }

    /**
     * Where a plain class's `method` uses its own object once the place that has it may have another
     * (`wolf.changeState(new Hunt()); this.timer = 0;`): TypeScript's is the old one still, and the match has the new one
     * there. Null where it doesn't, or where the method only reads its object, whose copy it has.
     */
    usedOnceReplaced(method: ts.Node): { readonly use: ts.Node; readonly by: ts.Node } | null {
        const own = this.classes.structs.get(method.parent as ts.ClassDeclaration);
        if (!own || !this.changesOwn(method)) return null;
        const uses: ts.Node[] = [], by: ts.Node[] = [];
        const visit = (n: ts.Node): void => {
            if (n.kind === ts.SyntaxKind.ThisKeyword || n.kind === ts.SyntaxKind.SuperKeyword) uses.push(n);
            if (this.replacesOne(n, own)) by.push(n);
            ts.forEachChild(n, visit);
        };
        visit(method);
        const { plain, named } = this.plainBody(method);
        const called = (n: ts.Node) => ts.isCallExpression(n.parent.parent) && n.parent.parent.expression === n.parent ? n.parent.parent : n;
        for (const p of plain) if (this.replaces(p.to, own)) by.push(called(p.node));
        for (const n of named) if (n.to.kind === "helper" && this.bodiesOf(n.to).some(m => this.replaces(m, own))) by.push(called(n.node));
        for (const n of by.sort((a, b) => a.pos - b.pos)) {
            const use = runsAfter(n, method, uses);
            if (use) return { use, by: n };
        }
        return null;
    }

    private readonly handed = new Map<ts.Node, { kept: boolean; on: readonly { readonly to: ts.Node; readonly at: number }[] }[]>();

    /**
     * Whether the method `method` puts its parameter `at`, an object of a plain class, somewhere the match keeps it, itself
     * or through one it hands it to (`changeState(next: WolfState) { this.state = next; }`): its caller gives it up.
     */
    keeps(method: ts.Node, at: number): boolean {
        const seen = new Set<string>(), ids = new Map<ts.Node, number>(), next = [{ to: method, at }];
        for (let of = next.pop(); of; of = next.pop()) {
            if (!ids.has(of.to)) ids.set(of.to, ids.size);
            const key = `${ids.get(of.to)}:${of.at}`;
            if (seen.has(key)) continue;
            seen.add(key);
            const { kept, on } = this.handedOn(of.to, of.at);
            if (kept) return true;
            next.push(...on);
        }
        return false;
    }

    /** Whether the method `method`, or one it hands its parameter `at` on to, changes the object it's given there. */
    changesGiven(method: ts.Node, at: number): boolean {
        const seen: { readonly to: ts.Node; readonly at: number }[] = [], next = [{ to: method, at }];
        for (let of = next.pop(); of; of = next.pop()) {
            const { to, at } = of, p = (to as ts.MethodDeclaration).parameters[at], symbol = p && this.checker.getSymbolAtLocation(p.name);
            if (!symbol || seen.some(s => s.to === to && s.at === at)) continue;
            seen.push(of);
            if (this.changersIn(to).some(n => !!this.changedAt(n, symbol)?.length)) return true;
            next.push(...this.handedOn(to, at).on);
        }
        return false;
    }

    private handedOn(method: ts.Node, at: number): { kept: boolean; on: readonly { readonly to: ts.Node; readonly at: number }[] } {
        let known = this.handed.get(method);
        if (!known) this.handed.set(method, known = []);
        if (known[at]) return known[at];
        const { parameters, body } = method as ts.MethodDeclaration, p = parameters[at];
        const found = known[at] = { kept: !!p && !!ts.getModifiers(p)?.length, on: [] as { to: ts.Node; at: number }[] };
        const symbol = p && this.checker.getSymbolAtLocation(p.name);
        const visit = (n: ts.Node): void => {
            if (ts.isIdentifier(n) && this.checker.getSymbolAtLocation(n) === symbol) {
                const goes = this.goes(n);
                if (goes === true) found.kept = true;
                else if (goes) found.on.push(...goes);
            }
            ts.forEachChild(n, visit);
        };
        if (symbol && body) visit(body);
        return found;
    }

    /** Where the value `n` names goes: true into a place that keeps it, or the parameters it is handed to, or null where it's only read. */
    private goes(n: ts.Expression): true | { to: ts.Node; at: number }[] | null {
        let at: ts.Node = n;
        for (; ; at = at.parent) {
            const up = at.parent;
            if (ts.isParenthesizedExpression(up) || ts.isNonNullExpression(up) || ts.isAsExpression(up) || ts.isSatisfiesExpression(up)
                || ts.isConditionalExpression(up) && at !== up.condition || ts.isBinaryExpression(up) && up.operatorToken.kind === ts.SyntaxKind.QuestionQuestionToken) continue;
            if (ts.isBinaryExpression(up)) return up.operatorToken.kind === ts.SyntaxKind.EqualsToken && up.right === at ? true : null;
            if (ts.isReturnStatement(up) || ts.isArrayLiteralExpression(up) || ts.isPropertyAssignment(up) && up.initializer === at || ts.isShorthandPropertyAssignment(up)
                || ts.isVariableDeclaration(up) && up.initializer === at) return true;
            if (!ts.isCallExpression(up) && !ts.isNewExpression(up)) return null;
            const place = up.arguments?.indexOf(at as ts.Expression) ?? -1;
            if (place < 0) return null;
            const bodies = this.takers(up);
            if (bodies.length) return bodies.map(to => ({ to, at: place }));
            return ts.isCallExpression(up) && ts.isPropertyAccessExpression(up.expression) && CHANGES.has(up.expression.name.text) ? true : null; // this.states.push(next)
        }
    }

    /** The game's own methods, or the constructor or the getter, that `call` may run: none for JavaScript's and the framework's. */
    callees(call: ts.CallExpression | ts.NewExpression | ts.PropertyAccessExpression): readonly ts.Node[] {
        if (ts.isPropertyAccessExpression(call)) return (this.checker.getSymbolAtLocation(call.name)?.flags ?? 0) & ts.SymbolFlags.Accessor ? this.plainCalled(call) : [];
        const making = ts.isNewExpression(call) || call.expression.kind === ts.SyntaxKind.SuperKeyword;
        const bodies = this.plainCalled(making ? call : call.expression);
        if (bodies.length) return bodies;
        if (making) return begunBy(call, this.checker, this.classes).flatMap(m => writtenOf(m) ?? []);
        const named = ts.isCallExpression(call) && ts.isPropertyAccessExpression(call.expression) ? this.named(call.expression.name) : undefined;
        return named ? this.bodiesOf(named) : [];
    }

    /** ...and those of them that are handed its values: of `new Bullet(3)`, Bullet's own constructor and none of its entity's other classes. */
    takers(call: ts.CallExpression | ts.NewExpression): readonly ts.Node[] {
        const cls = ts.isNewExpression(call) ? this.classes.classOf(this.checker.getSymbolAtLocation(call.expression)) : undefined, maker = cls?.kind === "simulated" && makerOf(cls);
        return maker ? [writtenOf(maker)].flatMap(made => made ?? []) : this.callees(call);
    }

    /** Whether `node` calls one of the game's own methods or waits: other code runs in it. */
    leaves(node: ts.Node): boolean {
        return ts.isAwaitExpression(node) || (ts.isCallExpression(node) || ts.isNewExpression(node) || ts.isPropertyAccessExpression(node)) && this.callees(node).length > 0
            || !!ts.forEachChild(node, n => this.leaves(n));
    }

    /**
     * Whether `n`, a variable or a parameter with an object of a plain class, may be given away where it is written: null
     * where it is neither, else the next use of it that may run after, which would be of the one that was given. Asking
     * whether it is null, or of which class, is none: a copy answers the same.
     */
    givenAway(n: ts.Identifier): { readonly after: ts.Node | undefined } | null {
        const symbol = this.checker.getSymbolAtLocation(n), made = symbol?.valueDeclaration;
        if (!made || !ts.isVariableDeclaration(made) && !ts.isParameter(made)) return null;
        let root: ts.Node = made.parent;
        while (!ts.isBlock(root) && !ts.isCaseBlock(root) && !ts.isIterationStatement(root, false) && !ts.isFunctionLike(root)) root = root.parent;
        const uses: ts.Node[] = [];
        const visit = (at: ts.Node): void => {
            if (ts.isIdentifier(at) && at !== made.name && at.text === n.text
                && (ts.isShorthandPropertyAssignment(at.parent) ? this.checker.getShorthandAssignmentValueSymbol(at.parent) : this.checker.getSymbolAtLocation(at)) === symbol && !onlyAsked(at)) uses.push(at);
            ts.forEachChild(at, visit);
        };
        visit(root);
        return { after: runsAfter(n, root, uses) };
    }

    /** Whether `root` may run the code `n`: it's in it, or in what it calls. */
    mayRun(root: ts.Node, n: ts.Node): boolean {
        const seen = new Set<ts.Node>(), next: ts.Node[] = [root];
        for (let at = next.pop(); at; at = next.pop()) {
            if (seen.has(at)) continue;
            seen.add(at);
            if (inside(n, at)) return true;
            next.push(...this.calledBy(at));
        }
        return false;
    }

    /** The bodies a method may run. */
    private calledBy(method: ts.Node): ts.Node[] {
        const own = this.byNode.get(method);
        const { plain, named } = own ? this.body(own) : this.plainBody(method);
        return [...plain.map(p => p.to), ...named.flatMap(n => n.to.kind === "helper" ? this.bodiesOf(n.to) : [])];
    }

    private plainProblem(calls: readonly PlainCall[], how: string, problems: Problem[]): void {
        for (const { node, to } of calls) {
            const use = this.plainUse(to);
            if (!use) continue;
            const name = ts.isConstructorDeclaration(to) ? `new ${(to.parent as ts.ClassDeclaration).name!.text}(...)` : (to as ts.MethodDeclaration).name.getText();
            problems.push(problemAt("PTS0007", node, `${how} can't call ${name}: it ${this.said(use)}, which only the match can. ` +
                "Call it in simulated code, and keep what it gives in a field."));
        }
    }

    /** The methods or the constructor of a plain class `n` may call: one for each class under a base class's that has its own. */
    private plainCalled(n: ts.Node): readonly ts.Node[] {
        const above = ts.isCallExpression(n) && n.expression.kind === ts.SyntaxKind.SuperKeyword; // super(speed)
        if (ts.isNewExpression(n) || above) {
            let made: ts.ClassDeclaration | undefined;
            if (above) {
                let around: ts.Node = n;
                while (around.parent && !ts.isClassLike(around)) around = around.parent;
                made = this.classes.families.above(around);
            } else {
                let symbol = this.checker.getSymbolAtLocation(n.expression);
                if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
                made = symbol?.declarations?.find(ts.isClassDeclaration);
            }
            const maker = made && this.classes.families.chain(made).flatMap(c => [...c.members]).find(m => ts.isConstructorDeclaration(m) && !!m.body);
            return maker && this.classes.canBePlain(made!) ? [maker] : [];
        }
        const runs = ts.isPropertyAccessExpression(n) ? this.classes.families.runs(n.name) : undefined;
        if (runs && this.classes.canBePlain(runs.within)) return runs.cases.map(c => c.body);
        const outer = this.outerAt(n);
        return outer ? [outer] : [];
    }

    // ---------------------------------------------------------------------------------------------------- functions outside the classes

    /** The function outside the classes that `n` is called by, where the match can have it. */
    outerAt(n: ts.Node): ts.FunctionDeclaration | ts.MethodDeclaration | null {
        const outer = this.modules.called(n);
        return outer && isOuter(outer) && !this.pageOfOuter(outer) ? outer : null;
    }

    /** Why the match can't have the function outside the classes that `callee` names, or null for what is none. */
    outerCannot(callee: ts.Expression): string | null {
        const outer = this.modules.called(callee), name = callee.getText().replace(/\s+/g, "");
        if (!outer) return null;
        if (!isOuter(outer)) return `${name} has a line with others. Give it one of its own.`;
        const use = this.pageOfOuter(outer);
        if (!use) return null;
        const at = ts.isPropertyAccessExpression(use.node.parent) && use.node.parent.expression === use.node ? use.node.parent.name : use.node;
        const made = this.checker.getSymbolAtLocation(ts.isIdentifier(use.node) && this.isVariable(use.node) ? use.node : at)?.valueDeclaration;
        // `let made = 0;`, `static made = 0;`
        return made && (ts.isPropertyDeclaration(made) || ts.isVariableDeclaration(made) && !(ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const)) && this.sources.includes(made.getSourceFile())
            ? `${name} uses ${made.name.getText()}, which the match doesn't have. Make it a static field of a Simulated class.` : `${name} ${use.said}, which belongs to the page. Call it in View(() => ...).`;
    }

    private isVariable(n: ts.Identifier): boolean {
        const made = this.checker.getSymbolAtLocation(n)?.valueDeclaration;
        return !!made && ts.isVariableDeclaration(made);
    }

    private readonly outers = new Map<ts.Node, { readonly page: Use | null; readonly calls: readonly ts.Node[] }>();

    /** What of the page a function outside the classes uses, itself or through those it calls. */
    private pageOfOuter(of: ts.Node): Use | null {
        const seen = new Set<ts.Node>(), next = [of];
        for (let at = next.shift(); at; at = next.shift()) {
            if (seen.has(at)) continue;
            seen.add(at);
            const { page, calls } = this.outer(at);
            if (page) return page;
            next.push(...calls);
        }
        return null;
    }

    /** ...itself. What JavaScript has that the match hasn't is said where the function has it. */
    private outer(of: ts.Node): { readonly page: Use | null; readonly calls: readonly ts.Node[] } {
        let found = this.outers.get(of);
        if (found) return found;
        let page: Use | null = null;
        const calls: ts.Node[] = [], inside = (d: ts.Node | undefined): boolean => !!d && d.getSourceFile() === of.getSourceFile() && d.pos >= of.pos && d.end <= of.end;
        const visit = (n: ts.Node): void => {
            if (page) return;
            if (ts.isTypeNode(n)) {
                page = this.pageType(n);
                return;
            }
            const calls_ = this.modules.called(n);
            if (calls_) {
                calls.push(calls_);
                return;
            }
            const use = this.pageOfNode(n, inside);
            if (use && !use.plain) page = use;
            ts.forEachChild(n, visit);
        };
        ts.forEachChild(of, visit);
        this.outers.set(of, found = { page, calls });
        return found;
    }

    /** A file's code that is no simulated class's: what it names of their methods. */
    private readonly outsides = new Map<ts.SourceFile, readonly Named[]>();
    private readonly outsidePlain = new Map<ts.SourceFile, readonly PlainCall[]>();
    private outside(file: ts.SourceFile): readonly Named[] {
        let found = this.outsides.get(file);
        if (found) return found;
        const named: Named[] = [], calls: PlainCall[] = [];
        const plain = this.outsiders.size > 0 || [...this.classes.structs.values()].some(s => s.plain);
        const visit = (n: ts.Node): void => {
            if (ts.isTypeNode(n) || this.outsiders.has(n) || ts.isClassDeclaration(n) && (this.classes.byNode.has(n) || this.classes.structs.has(n) || this.plain.has(n))) return;
            this.names(n, named);
            for (const to of plain ? this.plainCalled(n) : []) {
                if (this.classes.structs.has(to.parent as ts.ClassDeclaration) || this.outsiders.has(to)) calls.push({ node: ts.isPropertyAccessExpression(n) ? n.name : n, to });
            }
            ts.forEachChild(n, visit);
        };
        if (plain || [...this.byName].some(name => file.text.includes(name))) visit(file);
        this.outsidePlain.set(file, calls);
        this.outsides.set(file, found = named);
        return found;
    }

    private names(n: ts.Node, into: Named[]): void {
        for (const to of begunBy(n, this.checker, this.classes)) into.push({ node: n, to, value: false });
        const at = ts.isPropertyAccessExpression(n) ? n.name
            : ts.isElementAccessExpression(n) && ts.isStringLiteralLike(n.argumentExpression) ? n.argumentExpression : undefined;
        if (!at || !this.byName.has(at.text)) return;
        const to = this.named(at);
        // (Unit.prototype.tick, as @after names it, is an order and no call)
        if (to) into.push({ node: at, to, value: !(ts.isCallExpression(n.parent) && n.parent.expression === n) });
    }

    private readonly parts = new Map<ts.Node, Body>();

    /** What the line `root` does, or another part of a method: read once, as each place that an object goes asks what its lines do. */
    private doings(root: ts.Node): Body {
        let body = this.parts.get(root);
        if (!body) this.parts.set(root, body = this.read(root, root));
        return body;
    }

    /** What `root` does: a method's body, or a part of `method`'s. */
    private read(root: ts.Node, method?: ts.Node): Body {
        let changes: Use | null = null, page: Use | null = null;
        const named: Named[] = [], shown: Named[] = [], plain: PlainCall[] = [];
        const own = method ?? root;
        const inside = (d: ts.Node | undefined) => !!d && d.getSourceFile() === own.getSourceFile() && d.pos >= own.pos && d.end <= own.end;
        const visit = (n: ts.Node, view: boolean): void => {
            if (ts.isDecorator(n)) return;
            if (ts.isTypeNode(n)) {
                if (!view) page ??= this.pageType(n);
                return;
            }
            if (view) {
                this.names(n, shown);
                ts.forEachChild(n, c => visit(c, true));
                return;
            }
            if (ts.isCallExpression(n) && ts.isIdentifier(n.expression) && ownName(this.checker, this.checker.getSymbolAtLocation(n.expression)) === "View") {
                changes ??= { node: n, said: "calls View" };
                n.arguments.forEach(a => visit(a, true));
                return;
            }
            if (logOf(n, this.checker) !== null && this.classes.byNode.get(own.parent as ts.ClassDeclaration)?.filters?.some(f => f.node === own)) {
                (n as ts.CallExpression).arguments.forEach(a => visit(a, false)); // (a @shouldPredict method's log is the match's)
                return;
            }
            this.names(n, named);
            const called = this.plainCalled(n);
            for (const to of called) plain.push({ node: ts.isPropertyAccessExpression(n) ? n.name : n, to });
            if (called.some(isOuter)) return; // (`Utils` of `Utils.clamp(3)` is no value)
            changes ??= this.changeOf(n, inside);
            page ??= this.pageOfNode(n, inside);
            ts.forEachChild(n, c => visit(c, false));
        };
        if (method) visit(root, false);
        else ts.forEachChild(root, c => visit(c, false));
        return { changes, page, named, shown, plain };
    }

    /** What `n` itself changes of the match, or does that only the match can. */
    private changeOf(n: ts.Node, inside: (d: ts.Node | undefined) => boolean): Use | null {
        const written = ts.isBinaryExpression(n) && n.operatorToken.kind >= ts.SyntaxKind.FirstAssignment
            && n.operatorToken.kind <= ts.SyntaxKind.LastAssignment ? n.left
            : (ts.isPrefixUnaryExpression(n) || ts.isPostfixUnaryExpression(n))
                && (n.operator === ts.SyntaxKind.PlusPlusToken || n.operator === ts.SyntaxKind.MinusMinusToken) ? n.operand : undefined;
        if (written) {
            const field = this.matchField(written);
            return field ? { node: n, said: `changes ${field}` } : null;
        }
        if (ts.isPropertyAccessExpression(n) && ts.isIdentifier(n.expression)) {
            const own = ownName(this.checker, this.checker.getSymbolAtLocation(n.expression));
            if (own === "Match" && MATCH_CLOCKS.has(n.name.text)) return { node: n, said: `reads Match.${n.name.text}` };
        }
        if (ts.isPropertyAccessExpression(n)) {
            const { shared } = this.classes;
            if (shared.helpers.has(shared.name(this.checker, this.checker.getSymbolAtLocation(n)))) return { node: n, said: `uses ${n.getText().replace(/\s+/g, "")}` };
        }
        const made = ts.isNewExpression(n) ? this.classes.classOf(this.checker.getSymbolAtLocation(n.expression)) : undefined;
        if (made?.kind === "simulated") return { node: n, said: `makes a new ${made.name}` };
        if (!ts.isCallExpression(n) || !ts.isPropertyAccessExpression(n.expression)) return null;
        const name = n.expression.name.text, on = n.expression.expression;
        const plain = this.classes.plainMethod(n.expression.name); // this.brain.go(1): whether it changes the brain
        if (plain) {
            const field = !plain.isStatic && this.classes.plainCallChanges(n.expression.name) ? this.matchField(on) : null;
            return field ? { node: n, said: `changes ${field}` } : null;
        }
        if (CHANGES.has(name)) {
            const field = this.matchField(on);
            if (field) return { node: n, said: `changes ${field}` };
        }
        // What the framework's own objects do is the match's, but for what a value works out: Vec3's, a mesh's count
        const method = this.checker.getSymbolAtLocation(n.expression.name)?.declarations?.[0];
        if (method && inside(method)) return null;
        const root = ts.isIdentifier(on) ? ownName(this.checker, this.checker.getSymbolAtLocation(on)) : undefined;
        const file = method?.getSourceFile().fileName ?? "";
        const calls = { node: n, said: `calls ${n.expression.getText().replace(/\s+/g, "").replace(/^this\./, "")}` };
        if (ENTITY_CALLS.has(name) && FRAMEWORK.test(file)) return calls;
        if (root && MATCH_ONLY.test(root)) return calls;
        return MATCH_ONLY_FILES.test(file) && !/^(triangleCount|has)$/.test(name) ? calls : null;
    }

    /** The match's field a place is in (`this.gold`, `other.at.x`, `Unit.count`, `body.velocity`), or null for the page's or a local's. */
    matchField(place: ts.Expression): string | null {
        for (let at: ts.Expression = place; ;) {
            if (ts.isParenthesizedExpression(at) || ts.isNonNullExpression(at) || ts.isAsExpression(at) || ts.isElementAccessExpression(at)) {
                at = at.expression;
                continue;
            }
            // const slot = this.bag.find(...); slot.count += 1;
            const named = this.classes.named(at), listed = named && sourcesOf(named.of);
            if (listed) return listed.map(one => this.matchField(one)).find(field => field !== null) ?? null;
            if (named) {
                at = named.of;
                continue;
            }
            if (ts.isCallExpression(at) && ts.isPropertyAccessExpression(at.expression) && ["find", "get", "values"].includes(at.expression.name.text)) {
                at = at.expression.expression;
                continue;
            }
            if (!ts.isPropertyAccessExpression(at)) return null;
            const declared = this.checker.getSymbolAtLocation(at.name)?.declarations?.[0];
            const of = classOfField(declared);
            if (of) {
                const cls = this.classes.byNode.get(of);
                if (cls) return cls.kind === "simulated" && !cls.locals.includes(at.name.text) ? at.name.text : null;
            }
            // The framework's own: a pose, a body's velocity, Match.timeScale. A vector's or a mesh's is where the vector is
            const file = declared?.getSourceFile().fileName ?? "";
            if (FRAMEWORK.test(file) && !VALUES.test(file)) return at.name.text;
            at = at.expression;
        }
    }

    /** Whether the value that a constructor sets this machine's field to can be where that is declared, and whether it's the scene's, as what `holds` a model is. */
    private howSet(value: ts.Expression | null, holds: Holds): { readonly holds: Holds; readonly declared: boolean } {
        let needs = false, scene = false;
        const visit = (n: ts.Node): void => {
            const made = ts.isIdentifier(n) ? this.checker.getSymbolAtLocation(n)?.valueDeclaration : undefined;
            if (n.kind === ts.SyntaxKind.ThisKeyword || made && (ts.isParameter(made) || ts.isVariableDeclaration(made) && !ts.isSourceFile(made.parent.parent.parent))) needs = true;
            if (made && this.classes.pageTypes.holds(this.checker.getTypeAtLocation(n)).kind === "scene") scene = true;
            ts.forEachChild(n, visit);
        };
        if (value) visit(value);
        return { holds: scene ? { ...holds, kind: "scene" } : holds, declared: !!value && !needs && (holds.kind !== "scene" || !!nothing(value)) }; // clock = new THREE.Clock()
    }

    /** What `n` itself uses of the page. */
    private pageOfNode(n: ts.Node, inside: (d: ts.Node | undefined) => boolean): Use | null {
        if (ts.isPropertyAccessExpression(n)) {
            const symbol = this.checker.getSymbolAtLocation(n.name);
            const declared = symbol?.declarations?.[0];
            const of = classOfField(declared), cls = of && this.classes.byNode.get(of), { text: name } = n.name;
            if (cls?.locals.includes(name)) {
                const typed = cls.pageTyped.get(name) ?? null, sets = ts.isBinaryExpression(n.parent) && n.parent.left === n && n.parent.operatorToken.kind === ts.SyntaxKind.EqualsToken;
                return { node: n, said: `uses ${name}${typed === null ? ", a @local field" : ""}`,
                         local: { name, sets, ...this.howSet(sets ? (n.parent as ts.BinaryExpression).right : null, typed ?? { ...this.classes.pageTypes.holds(this.checker.getTypeAtLocation(n)), own: null }) } };
            }
            if (n.name.text === "isOwner" && FRAMEWORK.test(declared?.getSourceFile().fileName ?? "")) return { node: n, said: "reads isOwner" };
            const called = this.named(n.name);
            if (called && (isPage(called) && called.kind !== "viewCall" || called.kind === "command" || called.kind === "worker")) {
                return { node: n, said: `calls the @${called.kind} method ${called.name}` };
            }
            const outer = this.modules.called(n); // Utils.log(3)
            return outer && this.pageOfOuter(outer) ? { node: n, said: `calls ${n.getText().replace(/\s+/g, "")}` } : null;
        }
        if (!ts.isIdentifier(n) || !isValue(n)) return null;
        let symbol = ts.isShorthandPropertyAssignment(n.parent) ? this.checker.getShorthandAssignmentValueSymbol(n.parent) : this.checker.getSymbolAtLocation(n);
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        const declared = symbol?.valueDeclaration ?? symbol?.declarations?.[0];
        if (!symbol || !declared || inside(declared)) return null;
        const own = ownName(this.checker, symbol);
        if (own) return own === "Session" || own === "Workers" ? { node: n, said: `uses ${own}` } : null;
        if (this.wholes.has(n)) return null; // A constant's, which the match has too
        if (symbol.flags & (ts.SymbolFlags.Enum | ts.SymbolFlags.EnumMember) || this.classes.classOf(symbol) || this.classes.entityOf(symbol)
            || this.classes.shared.name(this.checker, symbol)) return null;
        const file = declared.getSourceFile();
        if (FRAMEWORK.test(file.fileName) || namesThreeMath(this.checker, n)) return null;
        if (file.isDeclarationFile || /[\\/]node_modules[\\/]/.test(file.fileName)) {
            return COUNTS.has(n.text) ? null : { node: n, said: `uses ${n.text}`, ...(PLAIN.has(n.text) ? { plain: true } : {}) };
        }
        if (ts.isVariableDeclaration(declared)) {
            const cannot = this.wholes.cannot(n), why = cannot ? { why: cannot } : {};
            if (ts.getCombinedNodeFlags(declared) & ts.NodeFlags.Const) {
                if (this.classes.byAnimatorControllerNode.has(declared)) return null;
                if (declared.initializer) {
                    const made = bare(declared.initializer);
                    if (ts.isArrowFunction(made) || ts.isFunctionExpression(made)) return this.functionUse(n, made);
                    if (isAll(this.checker.getTypeAtLocation(n), ts.TypeFlags.NumberLike)) return { node: n, said: `uses ${n.text}`, plain: true, ...why };
                }
            }
            return { node: n, said: `uses ${n.text}`, ...why };
        }
        if (ts.isFunctionDeclaration(declared)) return this.functionUse(n, declared);
        if (ts.isClassDeclaration(declared)) return this.classes.canBePlain(declared) ? null : { node: n, said: `uses ${n.text}` };
        return null;
    }

    /** A function of the project's: one that only works something out could be a method of the match's. */
    private functionUse(n: ts.Identifier, of: ts.FunctionLikeDeclaration): Use {
        let page = false;
        const visit = (x: ts.Node): void => {
            if (page || ts.isTypeNode(x)) return;
            if (ts.isIdentifier(x) && isValue(x)) {
                let symbol = this.checker.getSymbolAtLocation(x);
                if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
                const declared = symbol?.valueDeclaration ?? symbol?.declarations?.[0];
                const from = declared?.getSourceFile();
                if (declared && from && !(from === of.getSourceFile() && declared.pos >= of.pos && declared.end <= of.end) && !FRAMEWORK.test(from.fileName)
                    && !COUNTS.has(x.text) && !PLAIN.has(x.text)
                    && !this.wholes.has(x) && !namesThreeMath(this.checker, x)) page = true;
            }
            ts.forEachChild(x, visit);
        };
        if (of.body) visit(of.body);
        const returns = this.checker.getSignatureFromDeclaration(of)?.getReturnType();
        // (one that gives nothing is called for what it does)
        page ||= !of.body || !!returns && (returns.flags & ts.TypeFlags.Void) !== 0;
        return { node: n, said: `calls ${n.text}`, ...(page ? {} : { plain: true }) };
    }

    /** A type of the browser's or a library's in a signature or a local's: `el: HTMLElement`. */
    private pageType(node: ts.TypeNode): Use | null {
        let found: Use | null = null;
        const visit = (n: ts.Node): void => {
            if (found) return;
            if (ts.isTypeReferenceNode(n)) {
                const symbol = libraryType(this.checker, n);
                if (symbol && !this.classes.shared.name(this.checker, symbol)) found = { node: n, said: `${ts.isParameter(node.parent) ? "takes" : "uses"} ${symbol.name}` };
            }
            ts.forEachChild(n, visit);
        };
        visit(node);
        return found;
    }

    /** "changes gold (Purse.ts:12)": where, for a use said at another's line. */
    private said(use: Use): string {
        return `${use.said} (${placeOf(use.node)})`;
    }
}

export const FRAMEWORK = /[\\/]cheetah[\\/](?:dist|src)[\\/][\w-]+\.(?:d\.ts|ts)$/;

/** The browser's or a library's type that `node` names. Null for the game's own, @purrnet/cheetah's and the language's. */
export function libraryType(checker: ts.TypeChecker, node: ts.TypeReferenceNode): ts.Symbol | null {
    const { text } = ts.isQualifiedName(node.typeName) ? node.typeName.right : node.typeName;
    let symbol = checker.getSymbolAtLocation(node.typeName);
    if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = checker.getAliasedSymbol(symbol);
    const file = symbol?.declarations?.[0]?.getSourceFile();
    return symbol && file && (file.isDeclarationFile || /[\\/]node_modules[\\/]/.test(file.fileName)) && !FRAMEWORK.test(file.fileName)
        && !COUNTS.has(text) && !PLAIN.has(text) && !/Array$/.test(text) ? symbol : null;
}
const VALUES = /[\\/](?:math|types)\.(?:d\.ts|ts)$/;
/** The framework's objects whose every function is the match's, and the files of those a method is on. */
const MATCH_ONLY = /^(?:Match|Physics3D|Physics2D|Chunks|Navigation|Visibility|PlayerCamera|PurrMeshCollider)$/;
const MATCH_ONLY_FILES = /[\\/](?:physics3d|physics2d|geometry|chunks|navigation|nav-agent|visibility|animator|behavior-trees|state-machines)\.(?:d\.ts|ts)$/;

/** A literal, or what's worked out of literals alone: simulated code has it where it's read. */
export function inside(n: ts.Node, root: ts.Node): boolean {
    return n.pos >= root.pos && n.end <= root.end && n.getSourceFile() === root.getSourceFile();
}

export function isConstant(classes: Classes, node: ts.Expression): boolean {
    return classes.outside.value(node) !== undefined;
}

/** The lines that a variable made at `n` can be named in. */
function linesAround(n: ts.Node): ts.Node {
    while (!ts.isBlock(n) && !ts.isCaseBlock(n) && !ts.isFunctionLike(n)) n = n.parent;
    return n;
}

function bare(node: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(node) || ts.isNonNullExpression(node)) node = node.expression;
    return node;
}

/** Where `node` is, as a message says it: Purse.ts:12. */
export function placeOf(node: ts.Node): string {
    return `${node.getSourceFile().fileName.replace(/^.*[\\/]/, "")}:${lineOf(node)}`;
}

/** The method runs on the page. */
function isPage(m: SimMethod): boolean {
    return m.kind === "view" || m.kind === "local" || m.kind === "viewCall";
}

/** Whether `n` is a function outside the classes as the lowering has one: a method that isn't one of the match's classes', or a \`function\`. */
function isOuter(n: ts.Node): n is ts.FunctionDeclaration | ts.MethodDeclaration {
    return ts.isFunctionDeclaration(n) || ts.isMethodDeclaration(n) && (ts.isObjectLiteralExpression(n.parent) || !!(ts.getCombinedModifierFlags(n) & ts.ModifierFlags.Static));
}

/** An identifier read or written as a value, and not a declaration's or a property's own name. */
function isValue(n: ts.Identifier): boolean {
    const p = n.parent;
    if (ts.isPropertyAccessExpression(p)) return p.expression === n;
    if (ts.isPropertyAssignment(p) || ts.isBindingElement(p) || ts.isParameter(p) || ts.isVariableDeclaration(p)) return p.initializer === n;
    return !(ts.isMethodDeclaration(p) || ts.isPropertyDeclaration(p) || ts.isFunctionDeclaration(p) || ts.isFunctionExpression(p)
        || ts.isClassDeclaration(p) || ts.isLabeledStatement(p) || ts.isBreakOrContinueStatement(p) || ts.isQualifiedName(p));
}

/** Whether `n` is only asked whether it is there, or of which class: `n === null`, `if (n)`, `n instanceof Hunt`. */
export function onlyAsked(n: ts.Node): boolean {
    while (ts.isParenthesizedExpression(n.parent)) n = n.parent;
    const at = n.parent;
    if (ts.isIfStatement(at)) return true;
    if (ts.isConditionalExpression(at)) return n === at.condition;
    if (ts.isPrefixUnaryExpression(at)) return at.operator === ts.SyntaxKind.ExclamationToken;
    if (!ts.isBinaryExpression(at)) return false;
    const op = at.operatorToken.kind;
    if (op === ts.SyntaxKind.InstanceOfKeyword) return n === at.left;
    return (op === ts.SyntaxKind.EqualsEqualsEqualsToken || op === ts.SyntaxKind.ExclamationEqualsEqualsToken || op === ts.SyntaxKind.EqualsEqualsToken
        || op === ts.SyntaxKind.ExclamationEqualsToken) && (n === at.left ? at.right : at.left).kind === ts.SyntaxKind.NullKeyword;
}
