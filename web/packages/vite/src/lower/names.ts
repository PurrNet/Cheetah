// What a variable is in the match where TypeScript has it name an object that a place keeps: `const slot = this.bag[0]!`,
// `const slot = this.bag.find(...)`, `for (const slot of this.bag)`, `const hand = this.hand`. The match keeps values, so it is
//   a copy, while nothing changes the object before the variable is last read;
//   its own, where the place gives the object up before the variable changes it (`this.bag.splice(0, 1)`);
//   a name for the place, while that has the same object in it, and its own from the line on that takes the object out.
// Anything else is refused: there the match would change one object and TypeScript another.

import ts from "@typescript/typescript6";
import type { Classes, NamedPlace } from "./classes.js";
import { runsAfter } from "./flow.js";
import { onlyAsked, type Helpers } from "./helpers.js";
import { classOfField } from "./making.js";
import { bare as unsaid } from "./changes.js";
import { EACH, pickedBy, pickOf } from "./picks.js";
import { apart, bare, counted, whereOf, written } from "./sharing.js";

/** Where an object is, from the field or the variable `kept`: each step a field's name, or "[]" for an element. */
export interface Holder {
    readonly kept: ts.Symbol;
    readonly path: readonly string[];
}

/** What a line looks up in the list that has it, `this.bag.indexOf(slot)`: the variable that names it, and by what place: `this.bag[0]` of `const slot = this.bag[0]!`, and the list for a loop's. */
export interface Sought {
    readonly made: ts.VariableDeclaration;
    readonly of: ts.Expression;
    readonly each: boolean;
    readonly list: ts.Expression;
    readonly by: "indexOf" | "includes";
}

/** ...and the statement that takes it out: `line`, in `whole`, which is itself or an `if (at >= 0)`. */
export interface TakenOut extends Sought {
    readonly line: ts.Statement;
    readonly whole: ts.Statement;
}

/** One of a list's objects in a line that compares two: by the variable that names it, or by its index. */
export interface Spot {
    readonly list: ts.Expression;
    readonly made?: ts.Declaration;
    readonly index?: ts.Expression;
}

export type Plan = { readonly how: "copy" | "own" | "place" }
    /** A name for the place, and its own from each of `out` on, which takes the object out of it. */
    | { readonly how: "taken"; readonly out: readonly ts.Statement[] }
    /** `by` has another object in the place, which `use` reads or changes after it. */
    | { readonly how: "moved"; readonly by: ts.Node; readonly use: ts.Node }
    /** The variable is given another object, and `use` changes the one it has. */
    | { readonly how: "renamed"; readonly by: ts.Node; readonly use: ts.Node };

/** The changes of a list that leave each element where it is. */
const STAYS = new Set(["push", "add"]);

export class Names {
    private readonly plans = new Map<ts.Symbol, Plan>();

    constructor(private readonly checker: ts.TypeChecker, private readonly classes: Classes, private readonly helpers: Helpers) {}

    /** What the variable `name`, which names a place's object (Classes.named), is in the match. */
    plan(name: ts.Identifier): Plan {
        const symbol = this.checker.getSymbolAtLocation(name)!;
        let plan = this.plans.get(symbol);
        if (!plan) {
            this.plans.set(symbol, { how: "copy" }); // (`second = best; best = p;`: one may ask of the other)
            this.plans.set(symbol, plan = this.planned(symbol, this.classes.named(name)!));
        }
        return plan;
    }

    /** Whether something changes the object by the variable `name`. */
    changes(name: ts.Identifier): boolean {
        const symbol = this.checker.getSymbolAtLocation(name)!;
        let changes = false;
        visitAll(rootOf(symbol.valueDeclaration!), n => { changes ||= !!this.helpers.changedAt(n, symbol)?.length; });
        return changes;
    }

    /**
     * Where the variable `made`, a copy in the match of what one of `places` keeps, tells the two apart: `const r = high ? this.top : this.low;`
     * and then `by` changes the one it's of before `use` reads it, or changes the copy and doesn't put it back (`by` is `use`).
     */
    apart(made: ts.VariableDeclaration | ts.ParameterDeclaration, places: readonly ts.Expression[]): { readonly place: ts.Expression; readonly by: ts.Node; readonly use: ts.Node } | null {
        const symbol = this.checker.getSymbolAtLocation(made.name)!, root = rootOf(made), uses: ts.Node[] = [], through: ts.Node[] = [];
        if (!places.length) return null;
        visitAll(root, n => {
            if (ts.isIdentifier(n) && n.parent !== made && this.symbolOf(n) === symbol && !onlyAsked(n) && !this.givenBefore(made, n)) uses.push(n);
            if (this.helpers.changedAt(n, symbol)?.length && !this.givenBefore(made, n)) through.push(n);
        });
        for (const place of places) {
            const put = through.find(n => ts.isParameter(made) || !this.takenAfter(made, n, place));
            if (put) return { place, by: put, use: put };
            const holders = this.holders({ of: place, each: false });
            for (const by of this.helpers.doing(root, n => this.does(n, holders).changes, holders.map(h => h.kept))) {
                const loop = made.parent.parent, turns = ts.isParameter(made) || ts.isForOfStatement(loop) && runsAfter(by, loop, [loop.statement]) ? uses[0] : undefined; // (A later turn's)
                const use = through.includes(by) || by.pos < made.end ? undefined : usedAfter(by, root, uses) ?? turns;
                if (use) return { place, by, use };
            }
        }
        return null;
    }

    /** Whether the variable `made` always has another value by the time `at` runs, a new one: `row = [];`. */
    private givenBefore(made: ts.VariableDeclaration | ts.ParameterDeclaration, at: ts.Node): boolean {
        const symbol = this.checker.getSymbolAtLocation(made.name);
        for (let n = at; n.parent && !ts.isFunctionLike(n); n = n.parent) {
            const lines = linesOf(n.parent);
            for (const line of lines?.slice(0, lines.indexOf(n as ts.Statement)) ?? []) {
                if (line.pos < made.end || !ts.isExpressionStatement(line)) continue;
                const set = bare(line.expression);
                if (ts.isBinaryExpression(set) && set.operatorToken.kind === ts.SyntaxKind.EqualsToken && ts.isIdentifier(set.left) && this.symbolOf(set.left) === symbol
                    && !this.classes.heldAt(set.right) && !ts.isConditionalExpression(bare(set.right)) && !ts.isBinaryExpression(bare(set.right))) return true;
            }
            if (lines?.some(line => line.pos <= made.pos && line.end >= made.end)) return false;
        }
        return false;
    }

    /** What keeps the object the variable `n` names, and all that has: `this.bag` of `const slot = this.bag[0]!`. */
    keepers(n: ts.Node): readonly ts.Symbol[] {
        const named = this.classes.named(n);
        return named ? this.holders(named).map(h => h.kept) : [];
    }

    private planned(symbol: ts.Symbol, named: NamedPlace): Plan {
        const made = symbol.valueDeclaration!, root = rootOf(made), holders = this.holders(named);
        const uses: ts.Node[] = [], through: ts.Node[] = [], given: ts.Node[] = [], all: ts.Node[] = [], { gets } = named;
        visitAll(root, n => {
            if (ts.isIdentifier(n) && n.parent !== made && this.symbolOf(n) === symbol && !isGivenTo(n)) all.push(n);
            if (ts.isIdentifier(n) && n.parent !== made && this.symbolOf(n) === symbol && !onlyAsked(n) && !(gets && isGivenTo(n))) uses.push(n);
            const at = this.helpers.changedAt(n, symbol);
            if (at) (at.length ? through : this.putNext(made, n, named, symbol) ? [] : given).push(n);
        });
        const after = (by: ts.Node) => usedAfter(by, root, uses);
        const later = (n: ts.Node) => !(ts.isVariableDeclaration(made) && !named.each && (n.end <= made.pos || n.pos < made.end && n.end >= made.pos));
        const kept = holders.map(h => h.kept);
        const changing = this.helpers.doing(root, n => this.does(n, holders).changes, kept).filter(later);
        const stale = (by: ts.Node) => !this.takenBefore(made, by) && !!after(by);
        const isList = !named.each && !this.classes.structOfType(this.checker.getTypeAtLocation(made));
        const copy = !through.length && !changing.some(stale) && !(gets && (this.looksUp(nameOf(made)) || this.givesPlace(nameOf(made))));
        // (A list is copied only where its place can't be named, as it may be long: one of a list that a line made has none)
        if (copy && (!isList || this.isOfMade(named.of))) return { how: "copy" };
        const gone = copy ? undefined : gets?.flatMap(e => namesIn(e)).find(n => this.symbolOf(n) !== symbol && !this.hasStill(n));
        if (gone || given.length && !gets) return copy ? { how: "copy" } : { how: "renamed", by: gone ?? given[0]!, use: through[0] ?? uses[uses.length - 1]! };
        if (!named.each && !gets && through.length && through.every(n => this.takenBefore(made, n) || this.takenAfter(made as ts.VariableDeclaration, n))
            && !changing.some(n => !through.includes(n) && stale(n))) return { how: "own" };
        const out = copy ? [] : this.outs(made, named, holders).filter(o => ownsAfter(o, uses).length && !given.some(g => runsAfter(o, root, [g]))), owned = new Set(out.flatMap(o => ownsAfter(o, uses)));
        for (const by of this.helpers.doing(root, n => this.does(n, holders).moves, kept)) {
            const use = later(by) && !this.putsBack(made, by, named, symbol) ? usedAfter(by, root, uses.filter(u => !owned.has(u))) : undefined;
            if (use) return copy ? { how: "copy" } : { how: "moved", by, use };
        }
        const still = out.filter(o => ownsAfter(o, all).some(n => n.pos >= o.end || !asksWhich(n))); // (One that no line has after it's out needs no keeping)
        return still.length ? { how: "taken", out: still } : { how: "place" };
    }

    /** Whether the variable `n` names one of a list's objects that is where it was when `n` is read, so its place can be told. */
    private hasStill(n: ts.Identifier): boolean {
        const first = this.first(n), made = first?.made;
        if (!first || !made) return false;
        const holders = this.holders(first), root = rootOf(made);
        return !this.helpers.doing(root, c => this.does(c, holders).moves, holders.map(h => h.kept)).some(c => c.pos >= made.end && runsAfter(c, root, [n]));
    }

    /** The two that `a === b` compares where both are one list's objects, so the same one is the one at the same place. Null where the match can't tell. */
    same(node: ts.BinaryExpression): readonly [Spot, Spot] | null {
        const a = this.spotOf(node.left), b = a && this.spotOf(node.right);
        return a && b && (a.made || b.made) && written(a.list) === written(b.list) ? [a, b] : null;
    }

    private spotOf(side: ts.Expression): Spot | null {
        const e = unsaid(side);
        if (ts.isElementAccessExpression(e)) return !e.questionDotToken && this.isListKept(e.expression) && this.helpers.steady(e) ? { list: e.expression, index: e.argumentExpression } : null;
        if (!ts.isIdentifier(e)) return null;
        const param = this.symbolOf(e)?.valueDeclaration, f = param?.parent, of = param && f && ts.isParameter(param) && ts.isArrowFunction(f) && f.parameters[0] === param && ts.isCallExpression(f.parent) && ts.isPropertyAccessExpression(f.parent.expression)
            && f.parent.arguments[0] === f && EACH.has(f.parent.expression.name.text) ? f.parent.expression.expression : null;
        if (of) return this.isListKept(of) ? { list: of, made: param! } : null; // this.ps.filter(q => q !== p)
        const first = this.first(e), list = first && listOf(first);
        return first && this.hasStill(e) && !this.other(first.made, list!, e) ? { list: list!, made: first.made } : null;
    }

    /** Whether the function that has the object `made` of a list compares it with another of that list's: `this.ps.filter(q => q !== p)`. */
    isCompared(made: ts.ParameterDeclaration): boolean {
        const symbol = this.checker.getSymbolAtLocation(made.name);
        let found = false;
        visitAll(made.parent, n => {
            found ||= ts.isBinaryExpression(n) && /^[!=]==?$/.test(n.operatorToken.getText()) && [n.left, n.right].some(e => ts.isIdentifier(unsaid(e)) && this.symbolOf(unsaid(e) as ts.Identifier) === symbol) && !!this.same(n);
        });
        return found;
    }

    private isListKept(e: ts.Expression): boolean {
        return !!this.classes.heldAt(e) && this.checker.isArrayType(this.checker.getNonNullableType(this.checker.getTypeAtLocation(e)));
    }

    /** What the variable `name` names, where it's given to one that keeps the place of what it has (NamedPlace.gets), or compared with another of its list's (`same`). */
    givesPlace(name: ts.Identifier): Pick<Sought, "made" | "of" | "each"> | null {
        const symbol = this.checker.getSymbolAtLocation(name)!, made = symbol.valueDeclaration!;
        let found = false;
        visitAll(rootOf(made), n => {
            if (found || !ts.isIdentifier(n)) return;
            if (this.symbolOf(n) !== symbol) { // const same = slot;
                const named = this.classes.named(n);
                if (!named || named.each || !ts.isIdentifier(unsaid(named.of)) || this.madeBy(n) !== made) return;
            }
            let up: ts.Node = n;
            while (ts.isParenthesizedExpression(up.parent) || ts.isNonNullExpression(up.parent)) up = up.parent;
            if (ts.isBinaryExpression(up.parent) && /^[!=]==?$/.test(up.parent.operatorToken.getText()) && this.same(up.parent)) {
                found = true;
                return;
            }
            while (ts.isExpression(up.parent) && !isAssigning(up.parent)) up = up.parent;
            const to = isAssigning(up.parent) ? unsaid(up.parent.left) : ts.isVariableDeclaration(up.parent) ? up.parent.name : null;
            if (!to || !ts.isIdentifier(to) || this.symbolOf(to) === symbol) return;
            const named = this.classes.named(to);
            found = !!named?.gets?.some(e => namesIn(e).includes(n)) && this.plan(to).how !== "copy";
        });
        const first = found ? this.first(name) : null;
        return first?.made === made ? first : null;
    }

    /** The variable that named what `n` names first: `slot` of `const same = slot;`. */
    madeBy(n: ts.Identifier): ts.Declaration | undefined {
        return this.first(n)?.made;
    }

    /** What in `n` changes which objects the list or the Map `place` has, and leaves it that one: `this.rows[i]!.push(1)`. `but`: one that isn't asked. */
    regroupsIn(n: ts.Node, place: ts.Expression, but: (by: ts.Node) => boolean = () => false): ts.Node | undefined {
        const holders = this.holders({ of: place, each: true });
        return this.helpers.doing(n, c => holders.some(({ kept, path }) => {
            const at = this.helpers.changedAt(c, kept);
            return at?.length === path.length && path.slice(0, -1).every((step, i) => at[i] === step) && ["()", "[]", "length"].includes(at[at.length - 1]!);
        }), holders.map(h => h.kept)).find(by => !but(by));
    }

    /** The statements that take the object the variable `made` names out of its place, once, with nothing before that in them that could look there. */
    private outs(made: ts.Node, named: NamedPlace, holders: readonly Holder[]): ts.Statement[] {
        const found: ts.Statement[] = [], kept = holders.map(h => h.kept), name = this.checker.getSymbolAtLocation((made as ts.VariableDeclaration).name)!;
        if (!ts.isVariableDeclaration(made) || ts.isIdentifier(bare(named.of)) && !named.each) return found;
        const visit = (n: ts.Node): void => {
            const out = ts.isStatement(n) && n.pos >= made.end ? this.takesOut(n) : null;
            const line = out?.made === made ? out.line : !named.each && ts.isExpressionStatement(n) && n.pos >= made.end && once(made, n) && this.takes(n, named.of, null) && this.stays(made, named.of, n) ? n : null;
            const before = out && line && out.whole !== line ? linesOf(line.parent)?.filter(l => l.end <= line.pos) ?? [] : [];
            if (line && !this.alsoHad(line, named.of, name) && before.every(l => !this.helpers.looks(l, kept, counts) && !this.helpers.doing(l, c => this.does(c, holders).changes, kept).length)) {
                found.push(out?.whole ?? line);
            } else ts.forEachChild(n, visit);
        };
        visit(rootOf(made));
        return found;
    }

    /** Whether `of` is in a list that only its line has: `[...this.rows].sort(...)[0]`. */
    private isOfMade(of: ts.Expression): boolean {
        let at = bare(of);
        while (this.classes.heldAt(at) && !ts.isIdentifier(at)) at = bare(ts.isCallExpression(at) ? (at.expression as ts.PropertyAccessExpression).expression : (at as ts.PropertyAccessExpression | ts.ElementAccessExpression).expression);
        return ts.isArrayLiteralExpression(at) || ts.isCallExpression(at) && !this.classes.isReference(at);
    }

    /** What keeps the object, from the nearest: `cells` and then `rows` of `this.rows[y].cells[x]`. */
    holders(named: NamedPlace): Holder[] {
        const found: Holder[] = [];
        let path: readonly string[] = named.each ? ["[]"] : [];
        for (let at = bare(named.of); ;) {
            const picked = path[0] === "[]" ? pickOf(at) : null;
            if (picked) {
                at = bare(picked.of);
                continue;
            }
            // for (const slot of [this.top, ...this.bag])
            if (ts.isArrayLiteralExpression(at)) {
                const [first, ...rest] = path;
                return first !== "[]" ? found : [...found, ...at.elements.flatMap(e => this.holders({ of: ts.isSpreadElement(e) ? e.expression : e, each: ts.isSpreadElement(e) }).map(h => ({ kept: h.kept, path: [...h.path, ...rest] })))];
            }
            const symbol = ts.isPropertyAccessExpression(at) ? this.checker.getSymbolAtLocation(at.name) : ts.isIdentifier(at) ? this.checker.getSymbolAtLocation(at) : undefined;
            if (symbol) found.push({ kept: symbol, path });
            if (ts.isPropertyAccessExpression(at)) {
                if (this.classes.isReference(at.expression)) return found;
                path = [at.name.text, ...path];
                at = bare(at.expression);
            } else if (ts.isElementAccessExpression(at)) {
                path = ["[]", ...path];
                at = bare(at.expression);
            } else if (ts.isCallExpression(at) && ts.isPropertyAccessExpression(at.expression)) {
                if (!["filter", "slice", "values"].includes(at.expression.name.text)) path = ["[]", ...path];
                at = bare(at.expression.expression);
            } else {
                const from = this.classes.named(at);
                if (!from) return found;
                if (from.each) path = ["[]", ...path];
                at = bare(from.of);
            }
        }
    }

    /** What the change `n` does to the object one of `holders` has: changes it, or may have another where it was. */
    private does(n: ts.Node, holders: readonly Holder[]): { readonly changes: boolean; readonly moves: boolean } {
        let changes = false, moves = false;
        for (const { kept, path } of holders) {
            const at = this.helpers.changedAt(n, kept);
            if (!at) continue;
            let same = 0;
            while (same < at.length && same < path.length && at[same] === path[same]) same++;
            if (same === path.length && at.length > same) changes = true;
            else if (same === at.length) moves = true; // this.bag = [], this.bag[0] = other
            else if (same === at.length - 1 && at[same] === "()") {
                // A list's own method, or one of what the object is in, which may do either. (Of a class with none under it, what
                // that method runs is looked at too, and says which: `this.bag.add(2)` moves no list of the bag's)
                const own = path[same] !== "[]" && this.classes.plainRuns(((n as ts.CallExpression).expression as ts.PropertyAccessExpression).name);
                if (own && own.cases.length && own.cases.every(c => !c.kinds.length)) continue;
                if (path[same] !== "[]") changes = moves = true;
                else if (!STAYS.has(((n as ts.CallExpression).expression as ts.PropertyAccessExpression).name.text)) moves = true;
            } else if (same === at.length - 1 && at[same] === "length" && path[same] === "[]") moves = true;
        }
        return { changes, moves };
    }

    /** What in `n` may put another object where `place` is (`this.bag[0]`), or take that away. `but`: lines that aren't asked. */
    movesIn(n: ts.Node, place: ts.Expression, but: readonly ts.Statement[] = []): ts.Node | undefined {
        const holders = this.holders({ of: place, each: false });
        return this.helpers.doing(n, c => this.does(c, holders).moves, holders.map(h => h.kept)).find(c => !but.some(l => c.pos >= l.pos && c.end <= l.end));
    }

    // ---- What a line looks up ----

    /** What `this.bag.indexOf(slot)` or `this.bag.includes(slot)` looks for, `e` or a const that has it, where that is still where the variable named it when `at` runs. */
    sought(e: ts.Expression | undefined, at: ts.Node | undefined = e): Sought | null {
        let call = e && bare(e);
        if (call && ts.isIdentifier(call)) { // const at = this.bag.indexOf(slot);
            const made = this.checker.getSymbolAtLocation(call)?.valueDeclaration;
            call = made && ts.isVariableDeclaration(made) && ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const && made.initializer ? bare(made.initializer) : undefined;
        }
        if (!call || !ts.isCallExpression(call) || !ts.isPropertyAccessExpression(call.expression) || call.arguments.length !== 1) return null;
        const by = call.expression.name.text, first = by === "indexOf" || by === "includes" ? this.first(call.arguments[0]!) : null;
        if (!first) return null;
        const list = listOf(first);
        return written(list) === written(call.expression.expression) && this.isThere(first, list, at!) ? { ...first, list, by: by as Sought["by"] } : null;
    }

    /** Whether something looks what the variable `name` names up in the list it's in (`sought`). */
    looksUp(name: ts.Identifier): Sought | null {
        const made = this.checker.getSymbolAtLocation(name)!.valueDeclaration!;
        let found: Sought | null = null;
        if (ts.isVariableDeclaration(made)) visitAll(rootOf(made), n => {
            const sought = !found && ts.isCallExpression(n) ? this.sought(n) : null;
            if (sought?.made === made) found = sought;
        });
        return found;
    }

    /** Whether what the variable `made` names is only looked up in its list (`sought`), and nothing reads it. */
    onlySought(made: ts.VariableDeclaration): boolean {
        const name = this.checker.getSymbolAtLocation(made.name);
        let reads = false;
        visitAll(rootOf(made), n => { reads ||= ts.isIdentifier(n) && n.parent !== made && this.symbolOf(n) === name && !(ts.isCallExpression(n.parent) && this.sought(n.parent)?.made === made); });
        return !reads;
    }

    /** What the statement `n` takes out of its list by looking it up, and the line that does: `this.bag.splice(this.bag.indexOf(slot), 1);`, by itself or in an `if (at >= 0)`. */
    takesOut(n: ts.Statement): TakenOut | null {
        if (ts.isIfStatement(n)) {
            if (n.elseStatement || !this.asksThere(n.expression)) return null;
            for (const line of linesOf(n.thenStatement) ?? [n.thenStatement]) {
                const out = this.takesOut(line);
                if (out || jumps(line)) return out && { ...out, whole: n };
            }
            return null;
        }
        const line = ts.isExpressionStatement(n) ? bare(n.expression) : null, left = line && this.leavesOut(line, n);
        if (left) return { ...left, line: n, whole: n };
        if (!line || !ts.isCallExpression(line) || !ts.isPropertyAccessExpression(line.expression) || line.expression.name.text !== "splice"
            || line.arguments.length !== 2 || written(line.arguments[1]!) !== "1") return null;
        const sought = this.sought(line.arguments[0], n);
        return sought?.by === "indexOf" && written(line.expression.expression) === written(sought.list) ? { ...sought, line: n, whole: n } : null;
    }

    /** What `this.ps = this.ps.filter(q => q !== p)` leaves out of its list, `e` in the statement `at`. */
    private leavesOut(e: ts.Expression, at: ts.Statement): Sought | null {
        const call = ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.EqualsToken ? bare(e.right) : null;
        if (!call || !ts.isCallExpression(call) || !ts.isPropertyAccessExpression(call.expression) || call.expression.name.text !== "filter" || call.arguments.length !== 1) return null;
        const f = bare(call.arguments[0]!), list = call.expression.expression, asks = ts.isArrowFunction(f) && f.parameters.length === 1 && !ts.isBlock(f.body) ? bare(f.body) : null;
        if (!asks || !ts.isBinaryExpression(asks) || !/^!==?$/.test(asks.operatorToken.getText()) || written((e as ts.BinaryExpression).left) !== written(list)) return null;
        const item = this.checker.getSymbolAtLocation((f as ts.ArrowFunction).parameters[0]!.name), isItem = (side: ts.Expression) => this.checker.getSymbolAtLocation(unsaid(side)) === item;
        const other = isItem(asks.left) ? asks.right : isItem(asks.right) ? asks.left : null, first = other && this.first(other);
        return first && written(listOf(first)) === written(list) && this.isThere(first, listOf(first), at) ? { ...first, list, by: "indexOf" } : null;
    }

    /** Whether `e` asks whether what it looks up is there, which it is: `at >= 0`, `this.bag.includes(slot)`. */
    private asksThere(e: ts.Expression): boolean {
        const asked = bare(e);
        if (!ts.isBinaryExpression(asked)) return this.sought(asked)?.by === "includes";
        const least = new Map([[ts.SyntaxKind.GreaterThanEqualsToken, "0"], [ts.SyntaxKind.GreaterThanToken, "-1"], [ts.SyntaxKind.ExclamationEqualsEqualsToken, "-1"], [ts.SyntaxKind.ExclamationEqualsToken, "-1"]]);
        return written(asked.right) === least.get(asked.operatorToken.kind) && this.sought(asked.left)?.by === "indexOf";
    }

    /** The variable that names what `e` has by an element of a list, and no other in its life: `slot` of `const same = slot;` after `const slot = this.bag[0]!`. */
    private first(e: ts.Expression): Pick<Sought, "made" | "of" | "each"> | null {
        for (let at = bare(e); ts.isIdentifier(at);) {
            const named = this.classes.named(at), symbol = this.symbolOf(at), made = symbol?.valueDeclaration;
            if (!named || !made || !ts.isVariableDeclaration(made)) return null;
            let given = false;
            if (!named.gets) visitAll(rootOf(made), n => { given ||= this.helpers.changedAt(n, symbol)?.length === 0; });
            if (given) return null;
            const of = bare(named.of);
            if (named.each) return this.checker.isArrayType(this.checker.getNonNullableType(this.checker.getTypeAtLocation(of))) ? { made, of, each: true } : null;
            if (ts.isElementAccessExpression(of) || isFind(of)) return { made, of, each: false };
            at = of;
        }
        return null;
    }

    /** ...of the variable `made`, in whatever list it named it. */
    there(made: ts.Node, at: ts.Node): boolean {
        const first = ts.isVariableDeclaration(made) && ts.isIdentifier(made.name) ? this.first(made.name) : null;
        return !!first && this.isThere(first, listOf(first), at);
    }

    /** Whether the element of `list` that `made` names is still where it was when `at` runs, which runs once for each `made`. What is in it may have changed. */
    private isThere({ made, of, each }: Pick<Sought, "made" | "of" | "each">, list: ts.Expression, at: ts.Node): boolean {
        const holders = this.holders({ of, each });
        return at.pos >= made.end && (!!pickedBy(of) || this.helpers.steady(of)) && once(made, at) && !this.other(made, list, at) && !this.between(made, at, n => this.does(n, holders).moves, holders.map(h => h.kept));
    }

    /** Whether another list or element may be what `place` says when `at` runs, by another number or key in it. */
    private other(made: ts.Node, place: ts.Expression, at: ts.Node): boolean {
        const text = written(place);
        return /[[(]/.test(text) && this.between(made, at, n => counted(n, text), this.fieldsIn(place));
    }

    /** ...once `n` runs. */
    shifts(n: ts.Node, place: ts.Expression): boolean {
        const text = written(place);
        return /[[(]/.test(text) && this.helpers.doing(n, c => counted(c, text), this.fieldsIn(place)).length > 0;
    }

    private fieldsIn(place: ts.Expression): ts.Symbol[] {
        const fields: ts.Symbol[] = [];
        visitAll(place, n => {
            const field = ts.isPropertyAccessExpression(n) ? this.checker.getSymbolAtLocation(n.name) : undefined;
            if (field) fields.push(field);
        });
        return fields;
    }

    /** Whether something that `is` finds, of what changes something, may run after the variable `made` is made and before `at` does. `kept`: what a wait may see changed. */
    private between(made: ts.Node, at: ts.Node, is: (n: ts.Node) => boolean, kept: readonly ts.Symbol[]): boolean {
        const root = rootOf(made);
        return this.helpers.doing(root, is, kept).some(n => n.pos >= made.end && n.pos < at.pos && !!runsAfter(n, root, [at]));
    }

    /**
     * Whether the loop over a copy of a list that `made` is of, `for (const slot of [...this.bag])`, may go over the list's own, one by one:
     * nothing in it puts one in the list or takes one out, but for lines that take out the one it's at.
     */
    oneByOne(made: ts.VariableDeclaration): boolean {
        const named = this.classes.named(made.name)!, holders = this.holders(named), root = rootOf(made), lines = this.linesOut(made);
        const regroups = (n: ts.Node) => this.does(n, holders).moves || holders.some(({ kept, path }) => {
            const at = this.helpers.changedAt(n, kept);
            return at?.length === path.length && at[at.length - 1] === "()";
        });
        return this.helpers.steady(named.of) && !this.helpers.doing(root, regroups, holders.map(h => h.kept)).some(n => !lines.some(l => n.pos >= l.pos && n.end <= l.end))
            && !this.shifts(root, named.of);
    }

    /**
     * The first thing in the `loop` over some objects by where they are, which are `of`, that may move one or take it out before another
     * turn: not one that adds to a list of them, nor a line that takes out the one the loop is at.
     */
    regrouped(loop: ts.ForOfStatement, of: NamedPlace): ts.Node | undefined {
        const holders = this.holders(of), lines = this.linesOut((loop.initializer as ts.VariableDeclarationList).declarations[0]!);
        return this.helpers.doing(loop.statement, n => this.does(n, holders).moves, holders.map(h => h.kept))
            .find(n => !lines.some(l => n.pos >= l.pos && n.end <= l.end) && runsAfter(n, loop, [loop.statement]));
    }

    /** The lines that take what the variable `made` names out of its list by looking it up. */
    linesOut(made: ts.VariableDeclaration): ts.Statement[] {
        const found: ts.Statement[] = [];
        visitAll(rootOf(made), n => {
            const out = ts.isExpressionStatement(n) ? this.takesOut(n) : null;
            if (out?.made === made) found.push(out.line);
        });
        return found;
    }

    // ---- What a place gives up ----

    private readonly asking = new Set<ts.Node>();

    /**
     * Whether the place whose object the variable `made` names has given it up by the time `at` runs, always:
     * `const slot = this.bag[0]!; this.bag.splice(0, 1); slot.count += 1;`. `swaps`: `this.bag[0] = this.bag[i]` does too, which
     * leaves the same one there where `i` is 0.
     */
    takenBefore(made: ts.Node, at: ts.Node, swaps = false, but = this.checker.getSymbolAtLocation((made as ts.VariableDeclaration).name)): boolean {
        const named = ts.isVariableDeclaration(made) && ts.isIdentifier(made.name) ? this.classes.named(made.name) : null;
        if (!named || this.asking.has(made)) return false;
        if (ts.isIdentifier(named.of) && !named.each) {
            const of = this.checker.getSymbolAtLocation(named.of)?.valueDeclaration;
            return !!of && this.takenBefore(of, at, swaps, but);
        }
        this.asking.add(made);
        try {
            for (let n = at; n.parent && !ts.isFunctionLike(n); n = n.parent) {
                const lines = linesOf(n.parent);
                for (const line of lines?.slice(0, lines.indexOf(n as ts.Statement)) ?? []) {
                    if (line.pos < made.end) continue;
                    const out = this.takesOut(line);
                    if (out?.made === made || !named.each && this.takes(line, named.of, swaps ? made : null) && this.stays(made, named.of, line)) return !this.alsoHad(out?.line ?? line, named.of, but);
                }
                if (lines?.some(line => line.pos <= made.pos && line.end >= made.end)) return false;
            }
            return false;
        } finally {
            this.asking.delete(made);
        }
    }

    /**
     * Whether the place gives the object up after the change `n` of the variable `made`, always, and before anything could look
     * there. Of a `copy` of what the place has, whether it's put back there: `row.push(1); this.rows.set(1, row);`.
     */
    private takenAfter(made: ts.VariableDeclaration, n: ts.Node, copy?: ts.Expression): boolean {
        const of = copy ?? this.classes.named(made.name)!.of, name = this.checker.getSymbolAtLocation(made.name)!;
        if (ts.isIdentifier(of)) return false;
        const kept = this.holders({ of, each: false }).map(h => h.kept);
        const block = rootOf(made);
        for (let at = n; at !== block && !ts.isFunctionLike(at); at = at.parent) {
            if (ts.isIterationStatement(at, false)) return false;
            const lines = linesOf(at.parent);
            for (const line of lines?.slice(lines.indexOf(at as ts.Statement) + 1) ?? []) {
                const out = copy ? null : this.takesOut(line);
                if (out?.made === made) return !this.alsoHad(out.line, of, name);
                // (What a `find` looks for may be what changed)
                if (!isFind(of) && (copy ? this.puts(line, of, name) : this.takes(line, of, null))) return this.stays(made, of, line) && (!!copy || !this.alsoHad(line, of, name));
                if (jumps(line) || this.helpers.looks(line, kept, counts)) return false;
            }
        }
        return false;
    }

    /**
     * Whether `n` gives the variable `made` a new object that the lines after it put in the place it names, before anything could
     * look there: `if (!slot) { slot = new Slot(id); this.byId.set(id, slot); }`. The variable names what is there all along.
     */
    private putNext(made: ts.Node, n: ts.Node, named: NamedPlace, name: ts.Symbol): boolean {
        const line = n.parent, value = ts.isBinaryExpression(n) ? bare(n.right) : null, lines = linesOf(line.parent);
        if (named.each || !value || !lines || !ts.isExpressionStatement(line) || !ts.isNewExpression(value) && !ts.isArrayLiteralExpression(value) && !ts.isObjectLiteralExpression(value)) return false;
        const kept = this.holders(named).map(h => h.kept), next = lines.slice(lines.indexOf(line) + 1), put = next.find(l => this.puts(l, named.of, name));
        return !!put && this.stays(made, named.of, put) && next.slice(0, next.indexOf(put)).every(l => !jumps(l) && !this.helpers.looks(l, kept));
    }

    /** Whether the variable `made` names a place that is the same one when `at` runs, which runs once for each `made`. */
    still(made: ts.Node, at: ts.Node): boolean {
        const named = ts.isVariableDeclaration(made) && ts.isIdentifier(made.name) ? this.classes.named(made.name) : null;
        if (!named || named.each) return false;
        return once(made, at) && this.stays(made, named.of, at);
    }

    /** Whether a variable but `but` may still have the object that `line` takes out of `place`, and is used after it. */
    private alsoHad(line: ts.Statement, place: ts.Expression, but: ts.Symbol | undefined): boolean {
        return this.helpers.having.after(line, this.holders({ of: place, each: false })[0]!.kept, but).length > 0;
    }

    /** Whether `place` is the same place still when `at` runs as where `made` named it. */
    private stays(made: ts.Node, place: ts.Expression, at: ts.Node): boolean {
        const holders = this.holders({ of: place, each: false }), find = isFind(place);
        // (Another may be what a `find` finds by then. One whose place was worked out as the variable was made stays there)
        return (!!pickedBy(place) || !this.other(made, place, at)) && !this.between(made, at, n => {
            const { changes, moves } = this.does(n, holders);
            return moves || find && changes;
        }, holders.map(h => h.kept));
    }

    /** Whether the statement `n` puts what the variable `name` has in `place`: `this.rows.set(1, row)`, `this.hand = hand`. */
    private puts(n: ts.Statement, place: ts.Expression, name: ts.Symbol): boolean {
        const line = ts.isExpressionStatement(n) ? bare(n.expression) : null;
        const is = (e: ts.Expression | undefined) => !!e && this.checker.getSymbolAtLocation(bare(e)) === name;
        if (line && ts.isBinaryExpression(line)) return line.operatorToken.kind === ts.SyntaxKind.EqualsToken && is(line.right) && written(line.left) === written(place);
        return !!line && ts.isCallExpression(line) && ts.isPropertyAccessExpression(line.expression) && line.expression.name.text === "set" && is(line.arguments[1])
            && written(place) === `${written(line.expression.expression)}.get(${written(line.arguments[0]!)})`;
    }

    /** Whether the change `n` puts what the variable `made` names where it is already, which leaves it there: `this.byId.set(3, slot)`. */
    private putsBack(made: ts.Node, n: ts.Node, named: NamedPlace, name: ts.Symbol): boolean {
        while (ts.isParenthesizedExpression(n.parent)) n = n.parent;
        return !named.each && ts.isExpressionStatement(n.parent) && this.puts(n.parent, named.of, name) && this.stays(made, named.of, n.parent);
    }

    /** Whether the statement `n` takes the object out of `place`: `this.bag.splice(0, 1)`, `this.bag[0] = other`, `this.bag = []`, `this.byId.delete(id)`. */
    private takes(n: ts.Statement, place: ts.Expression, swaps: ts.Node | null): boolean {
        if (this.takesOutOf(n, [written(place)])) return true;
        if (!ts.isExpressionStatement(n)) return false;
        const line = bare(n.expression), texts = [written(place)];
        if (!whereOf(n).every(e => this.helpers.steady(e))) return false;
        for (let e = place; ;) {
            const on: ts.Expression | null = ts.isPropertyAccessExpression(e) || ts.isElementAccessExpression(e) ? e.expression
                : ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) ? e.expression.expression : null;
            if (!on || this.classes.isReference(on)) break;
            texts.push(written(on));
            e = bare(on);
        }
        const [text, ...around] = texts as [string, ...string[]];
        if (ts.isBinaryExpression(line) && line.operatorToken.kind === ts.SyntaxKind.EqualsToken) {
            const left = written(line.left), kept = this.holders({ of: place, each: false }).map(h => h.kept), value = bare(line.right);
            if (around.some(on => left === `${on}.length`)) return written(line.right) === "0";
            if (left !== text && !around.includes(left)) return false;
            // this.bag = this.bag.filter(slot => slot.item !== item), of the one a find of slot.item === item gave
            if (left !== text && ts.isCallExpression(value) && ts.isPropertyAccessExpression(value.expression) && value.expression.name.text === "filter"
                && written(value.expression.expression) === left && ts.isCallExpression(place) && around[0] === left && place.arguments[0] && value.arguments[0]
                && apart(place.arguments[0], value.arguments[0])) return true;
            const seen = new Set<ts.Symbol>();
            const mentions = (n: ts.Node): boolean => ts.isIdentifier(n) && (kept.includes(this.checker.getSymbolAtLocation(n)!)
                || !!this.classes.named(n) || has(this.checker.getSymbolAtLocation(n))) || !!ts.forEachChild(n, mentions);
            // const rest: Slot[] = []; rest.push(this.bag[0]!); this.bag = rest;
            const has = (name: ts.Symbol | undefined): boolean => {
                const made = name?.valueDeclaration;
                if (!made || seen.has(name) || !ts.isVariableDeclaration(made) && !classOfField(made)) return false;
                seen.add(name);
                let root: ts.Node = n;
                while (!ts.isFunctionLike(root)) root = root.parent;
                return ts.isVariableDeclaration(made) && !!made.initializer && mentions(made.initializer)
                    || this.helpers.changesIn(root, name, 1).some(c => this.helpers.leaves(c) || (ts.isCallExpression(c) ? c.arguments.some(mentions) : ts.isBinaryExpression(c) && mentions(c.right)));
            };
            return !mentions(line.right) || !!swaps && left === text && !!this.classes.heldAt(line.right) && (!this.classes.named(value) || this.isAnother(value, swaps));
        }
        if (!ts.isCallExpression(line) || !ts.isPropertyAccessExpression(line.expression)) return false;
        const on = written(line.expression.expression), [first, count] = line.arguments;
        switch (line.expression.name.text) {
        case "clear": return around.includes(on);
        case "shift": return text === `${on}[0]`;
        case "pop": return text === `${on}[${on}.length-1]`;
        case "delete": return !!first && text === `${on}.get(${written(first)})`;
        case "splice": {
            if (!first || !count || line.arguments.length !== 2 || written(count) !== "1") return false;
            const at = written(first), by = `${on}.find(`;
            return text === `${on}[${at}]` || text.startsWith(by) && at === `${on}.findIndex(${text.slice(by.length)}`;
        }
        }
        return false;
    }

    /** Whether the variables `value` and `made` name what two places had at one time: `const a = this.bag[j]!, b = this.bag[i]!;`. */
    private isAnother(value: ts.Node, made: ts.Node): boolean {
        const isConst = (n: ts.Node) => (ts.getCombinedNodeFlags(n as ts.Declaration) & ts.NodeFlags.Const) !== 0;
        const all = [this.checker.getSymbolAtLocation(value)?.valueDeclaration, made].map(n => n && ts.isVariableDeclaration(n) && isConst(n) ? { n, named: this.classes.named(n.name) } : null);
        const [a, b] = all.sort((p, q) => (p?.n.pos ?? 0) - (q?.n.pos ?? 0));
        if (!a?.named || !b?.named || a.named.each || b.named.each || pickedBy(a.named.of) || pickedBy(b.named.of) || written(a.named.of) === written(b.named.of)) return false;
        return [a, b].every(p => !ts.isIdentifier(bare(p.named!.of)) && this.stays(a.n, p.named!.of, b.n));
    }

    /** The line by which the statement `n` takes what is in one of `places` out, by another variable that names it (`takesOut`). */
    takesOutOf(n: ts.Statement, places: readonly string[]): ts.Statement | null {
        const out = this.takesOut(n);
        return out && !out.each && !pickedBy(out.of) && places.includes(written(out.of)) && this.stays(out.made, out.of, out.line) ? out.line : null;
    }

    private symbolOf(n: ts.Identifier): ts.Symbol | undefined {
        return ts.isShorthandPropertyAssignment(n.parent) ? this.checker.getShorthandAssignmentValueSymbol(n.parent) : this.checker.getSymbolAtLocation(n);
    }
}

function visitAll(root: ts.Node, on: (n: ts.Node) => void): void {
    const visit = (n: ts.Node): void => {
        on(n);
        ts.forEachChild(n, visit);
    };
    visit(root);
}

/** Whether `at` runs at most once for each time the variable `made` is made: in no loop, and no function, that `made` isn't in too. */
function once(made: ts.Node, at: ts.Node): boolean {
    for (let n = at, root = rootOf(made); n !== root; n = n.parent) if (!n.parent || ts.isFunctionLike(n) || ts.isIterationStatement(n, false)) return false;
    return true;
}

function listOf({ of, each }: Pick<Sought, "of" | "each">): ts.Expression {
    return each ? of : ts.isElementAccessExpression(of) ? of.expression : ((of as ts.CallExpression).expression as ts.PropertyAccessExpression).expression;
}

/** Those of `uses` that `out` runs before, always: the ones in it, and in the lines after it. */
function ownsAfter(out: ts.Statement, uses: readonly ts.Node[]): ts.Node[] {
    const block = linesOf(out.parent) ? out.parent : out;
    return uses.filter(u => u.pos >= out.pos && u.end <= block.end);
}

function nameOf(made: ts.Node): ts.Identifier {
    return (made as ts.VariableDeclaration).name as ts.Identifier;
}

/** Whether `n` is only looked for, or compared with another: `this.bag.indexOf(slot)`, `p !== slot`. */
function asksWhich(n: ts.Node): boolean {
    while (ts.isParenthesizedExpression(n.parent) || ts.isNonNullExpression(n.parent)) n = n.parent;
    const at = n.parent;
    return ts.isBinaryExpression(at) && /^[!=]==?$/.test(at.operatorToken.getText())
        || ts.isCallExpression(at) && at.arguments[0] === n && ts.isPropertyAccessExpression(at.expression) && ["indexOf", "lastIndexOf", "includes"].includes(at.expression.name.text);
}

/** Whether `n` is the variable that an assignment gives another. */
function isGivenTo(n: ts.Node): boolean {
    while (ts.isParenthesizedExpression(n.parent) || ts.isNonNullExpression(n.parent)) n = n.parent;
    return isAssigning(n.parent) && n.parent.left === n;
}

function isAssigning(n: ts.Node): n is ts.BinaryExpression {
    return ts.isBinaryExpression(n) && (n.operatorToken.kind === ts.SyntaxKind.EqualsToken || n.operatorToken.kind === ts.SyntaxKind.QuestionQuestionEqualsToken);
}

/** The variables whose object a variable has that is given `e`: `a` and `b` of `a.hp > b.hp ? a : b`. */
function namesIn(e: ts.Expression): ts.Identifier[] {
    e = unsaid(e);
    return ts.isConditionalExpression(e) ? [...namesIn(e.whenTrue), ...namesIn(e.whenFalse)] : ts.isBinaryExpression(e) ? [...namesIn(e.left), ...namesIn(e.right)]
        : ts.isIdentifier(e) && e.text !== "undefined" ? [e] : [];
}

function isFind(e: ts.Expression): e is ts.CallExpression {
    return ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "find";
}

/** What a variable is in, which it's gone after: a loop's own statement for the loop's. */
export function rootOf(made: ts.Node): ts.Node {
    let at = made.parent;
    while (!ts.isBlock(at) && !ts.isCaseBlock(at) && !ts.isFunctionLike(at) && !ts.isSourceFile(at)) {
        if (ts.isForOfStatement(at)) return at.statement;
        at = at.parent;
    }
    return at;
}

/** Whether the list or the Map `n` names is only asked how many it has, or whether it has one: `this.rows.size`, `this.rows.has(1)`, `this.bag.indexOf(slot)`. */
function counts(n: ts.Identifier): boolean {
    let at: ts.Node = ts.isPropertyAccessExpression(n.parent) && n.parent.name === n ? n.parent : n;
    while (ts.isParenthesizedExpression(at.parent) || ts.isNonNullExpression(at.parent)) at = at.parent;
    return ts.isPropertyAccessExpression(at.parent) && at.parent.expression === at && ["length", "size", "has", "indexOf", "includes"].includes(at.parent.name.text);
}

function linesOf(n: ts.Node): readonly ts.Statement[] | null {
    return ts.isBlock(n) || ts.isCaseOrDefaultClause(n) ? n.statements : null;
}

/** The first of `uses` that may run after `by`. A loop over one goes on over it as its lines run. */
export function usedAfter(by: ts.Node, root: ts.Node, uses: readonly ts.Node[]): ts.Node | undefined {
    for (let at = by; at !== root && at.parent; at = at.parent) {
        const up = at.parent;
        const over = ts.isForOfStatement(up) && at === up.statement ? uses.find(u => u.pos >= up.expression.pos && u.end <= up.expression.end) : undefined;
        if (over) return over;
    }
    return runsAfter(by, root, uses);
}

function jumps(n: ts.Node): boolean {
    return ts.isReturnStatement(n) || ts.isBreakOrContinueStatement(n) || !ts.isFunctionLike(n) && !!ts.forEachChild(n, jumps);
}
