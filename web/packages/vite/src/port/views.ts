// The lines of a tick that only draw, in a View: `this.mesh.visible = false;` as `View(() => { this.mesh.visible = false; });`, the
// lines that follow one another as one. A line is one of these where the list of what draws has it (draws.ts), what it hands over
// only reads, and no line that the match runs reads back what it sets. Anything else stays as it is and is said.

import ts from "@typescript/typescript6";
import { threeMath } from "../lower/three-math.js";
import { CHANGES } from "../lower/helpers.js";
import type { Calls } from "./calls.js";
import { bare, Draws, type Drawn, isBlended } from "./draws.js";
import type { Edits } from "./edits.js";
import type { Note } from "./ticks.js";

/** Lines that follow one another and go in one View. */
export interface View {
    readonly lines: readonly ts.Statement[];
    /** Nothing asks before it: it runs in every tick. */
    readonly always: boolean;
}

/** An object of the page's that a line uses: a field or a variable by its symbol, and where the line names it. */
interface Use {
    readonly of: ts.Symbol;
    readonly at: ts.Node;
}

interface Draw extends Use, Pick<Drawn, "first" | "sets" | "once" | "lasts"> {
    readonly moves: boolean;
}

/** What a statement that only draws does: what it changes, what it reads of the page's, and the variables it can't be parted from. */
interface Does {
    readonly draws: Draw[];
    readonly uses: Use[];
    readonly locals: Set<ts.VariableDeclaration>;
    /** The functions it calls that only draw too. */
    readonly runs: Set<ts.Node>;
}

/** A look at every line that draws: those it starts with, and what each of the page's objects is named in of the rest. */
interface Round {
    readonly found: ReadonlyMap<ts.Statement, Does>;
    readonly drawing: ReadonlySet<ts.Node>;
    readonly others: Map<ts.Symbol, readonly ts.Identifier[]>;
}

const nothing = (): Does => ({ draws: [], uses: [], locals: new Set(), runs: new Set() });
/** JavaScript's own that only work something out. */
const WORKS = /^(?:Math|String|StringConstructor|Number|NumberConstructor|Boolean|BooleanConstructor|Array|ReadonlyArray|ArrayConstructor|Map|ReadonlyMap|Set|ReadonlySet|JSON|ObjectConstructor|IArguments|DateConstructor)$/;
const WORKS_ALONE = new Set(["String", "Number", "Boolean", "parseInt", "parseFloat", "isNaN", "isFinite"]);
/** What engines have for a value, which a line may make: `new THREE.Color(1, 0, 0)`. */
const VALUES = /^(?:Color|Vector[234]|Euler|Quaternion|Point|Vec[23]|Quat)$/;
const LIB = /[\\/]lib\.(?!dom)[^\\/]*\.d\.ts$/;

/** `Coin.update` */
const called = (f: ts.Node | undefined): string => {
    const name = f && (f as ts.NamedDeclaration).name?.getText(), cls = f && ts.isClassLike(f.parent) ? f.parent.name?.text : undefined;
    return name ? cls ? `${cls}.${name}` : name : "The match";
};

export class Views {
    private readonly draws: Draws;
    /** What the match runs: the ticks, and what they call. */
    private readonly runs = new Set<ts.Node>();
    private readonly does = new Map<ts.Node, Does | null>();
    /** Functions that only draw and have a View of their own, as a line that calls them can't be in one. */
    private readonly own = new Set<ts.Node>();
    private readonly calm = new Map<ts.Node, boolean>();
    /** Where what the match runs names each thing, but for what is in a View or a constructor. */
    private readonly names = new Map<ts.Symbol, ts.Identifier[]>();
    /** The page's objects that are a part of another: `this.body.add(this.wheel)`. */
    private parts: Set<ts.Symbol> | undefined;
    /** By each name of a method: the classes that have one, and those that one of these extends. */
    private readonly methods = new Map<string, { readonly own: ReadonlySet<ts.Node>; readonly under: ReadonlySet<ts.Node> }>();

    /**
     * `ticks`: what the match calls of the classes that it has, `ours`, whose methods may have a View.
     * `without`: lines that the front end took no View of. `whole`: each `if` that goes in a View with what it asks.
     * `parted`: the classes that split.ts has parted from their picture, so that none of the page's objects says where one is, each with the field that has its picture.
     */
    constructor(private readonly checker: ts.TypeChecker, private readonly calls: Calls, private readonly ticks: ReadonlySet<ts.Node>, private readonly ours: ReadonlySet<ts.Node>, private readonly without: ReadonlySet<ts.Node>, private readonly whole: ReadonlySet<ts.Node>, private readonly parted: ReadonlyMap<ts.Node, string> = new Map()) {
        this.draws = new Draws(checker);
        // (A method that changes what the match has is the match's, whoever calls it now)
        const next = [...ticks, ...[...ours].flatMap(c => (c as ts.ClassDeclaration).members.filter(m => ts.isMethodDeclaration(m) && !!m.body && !isPages(m) && this.isChanging(m)))];
        for (let f = next.pop(); f; f = next.pop()) {
            if (this.runs.has(f)) continue;
            this.runs.add(f);
            const isMaking = ts.isConstructorDeclaration(f), look = (n: ts.Node): void => {
                if (isView(n)) return;
                if (ts.isIdentifier(n) && !isMaking) this.note(n);
                if (ts.isCallExpression(n) || ts.isNewExpression(n)) {
                    const to = checker.getResolvedSignature(n)?.declaration;
                    if (to && !ts.isJSDocSignature(to) && !to.getSourceFile().isDeclarationFile && !isPages(to)) next.push(to);
                }
                ts.forEachChild(n, look);
            };
            look(f);
        }
    }

    private note(at: ts.Identifier): void {
        if (ts.isPropertyDeclaration(at.parent) || ts.isParameter(at.parent) || ts.isVariableDeclaration(at.parent) && at.parent.name === at) return;
        let of = this.checker.getSymbolAtLocation(at);
        if (of && of.flags & ts.SymbolFlags.Alias) of = this.checker.getAliasedSymbol(of);
        // (`for (const one of [ship, rock]) one.mesh.visible = false`: of each)
        for (const one of of ? new Set([of, ...of.flags & ts.SymbolFlags.Transient ? this.checker.getRootSymbols(of) : []]) : []) (this.names.get(one) ?? this.names.set(one, []).get(one)!).push(at);
    }

    /** Every View to write, and what is said of a line that draws what the match reads. */
    plan(): { readonly views: readonly View[]; readonly left: readonly Note[] } {
        for (;;) {
            const plan = this.tried();
            if (plan) return plan;
            this.does.clear();
        }
    }

    /** ...or null where another function has to have a View of its own. */
    private tried(): ReturnType<Views["plan"]> | null {
        const found = new Map<ts.Statement, Does>(), lists: { readonly list: readonly ts.Statement[]; readonly always: boolean }[] = [], left: Note[] = [];
        for (const f of this.runs) {
            const { body } = f as ts.FunctionLikeDeclaration;
            // (One that only draws is in the View of each line that calls it)
            if (!this.ticks.has(f) && !this.own.has(f) && this.function(f as ts.FunctionLikeDeclaration)) continue;
            if (body && ts.isBlock(body) && !ts.isConstructorDeclaration(f) && ts.isClassLike(f.parent) && this.ours.has(f.parent)) this.look(body.statements, this.ticks.has(f), found, lists);
        }
        for (let again = true; again;) {
            again = false;
            const round: Round = { found, drawing: new Set([...found.values()].flatMap(d => [...d.runs])), others: new Map() };
            for (const [s, does] of found) {
                const reader = this.reader(does, round);
                if (!reader) continue;
                found.delete(s);
                again = true;
                const read = readOf(reader.at), { draw } = reader;
                if (read && draw && (!draw.moves || this.isOnlyLook(draw)) && (read === draw.first || draw.sets.includes(read)) && !draw.of.valueDeclaration?.getSourceFile().isDeclarationFile) left.push({ file: s.getSourceFile(), at: s.getStart(), message: `${called(ts.findAncestor(reader.at, n => this.runs.has(n)))} reads ${draw.of.name}.${read}. Keep it in a field of the match's.` });
            }
        }
        const all = this.own.size;
        for (const f of this.runs) {
            if (this.ticks.has(f) || this.own.has(f) || !this.function(f as ts.FunctionLikeDeclaration)) continue;
            if (this.calls.of(f as ts.MethodDeclaration).some(call => this.isInMatch(call) && !ts.findAncestor(call, n => found.has(n as ts.Statement) || this.isDrawing(n)))) this.own.add(f);
        }
        if (this.own.size > all) return null;
        const together = lists.flatMap(({ list, always }) => this.together(list, always, found)), wrapped = new Set<ts.Node>(together.flatMap(v => v.lines)), views = together.filter(v => !ts.findAncestor(v.lines[0]!.parent, p => wrapped.has(p)));
        return { views, left: [...left, ...this.lasting(views, found)] };
    }

    /**
     * Looks that stay as a line sets them once, `this.mesh.visible = false` of `collect()`, and that no tick sets again: who joins after
     * that line has run sees the thing as it was made.
     */
    private lasting(views: readonly View[], found: ReadonlyMap<ts.Statement, Does>): Note[] {
        const every = views.map(v => this.isSteady(ts.findAncestor(v.lines[0]!, n => this.runs.has(n))!)), again = new Map<ts.Symbol, Set<string>>();
        for (const [i, v] of views.entries()) if (every[i] && ts.isFunctionLike(v.lines[0]!.parent.parent)) {
            for (const { of, sets } of v.lines.flatMap(s => found.get(s)!.draws)) for (const name of sets) (again.get(of) ?? again.set(of, new Set()).get(of)!).add(name);
        }
        return views.flatMap((v, i) => {
            const line = every[i] ? undefined : v.lines.find(s => found.get(s)!.draws.some(d => d.lasts && !d.sets.some(name => again.get(d.of)?.has(name))));
            return line && !isLast(v.lines.at(-1)!) ? [{ file: line.getSourceFile(), at: line.getStart(), message: "A player who joins later doesn't see this. Keep it in a field and show it in a @view." }] : [];
        });
    }

    /** Whether `f` runs in each tick: it's one, it's handed how long a frame took, or one has a line that calls it whatever it asks. */
    private isSteady(f: ts.Node): boolean {
        const had = this.steady.get(f);
        if (had !== undefined) return had;
        this.steady.set(f, false);
        const is = this.ticks.has(f) ? !(ts.canHaveDecorators(f) && ts.getDecorators(f)?.some(d => /^@(?:on|onChanged|command)\b/.test(d.getText())))
            : ts.isMethodDeclaration(f) && (f.parameters.some(p => /^_?(?:dt|delta(?:Time|Ms)?|elapsed)$/i.test(p.name.getText())) || this.calls.of(f).some(call => {
                const by = ts.findAncestor(call, n => this.runs.has(n)), s = by && ts.findAncestor(call, n => n.parent === (by as ts.FunctionLikeDeclaration).body);
                return !!s && !ts.isIfStatement(s) && !ts.isSwitchStatement(s) && this.isSteady(by);
            }));
        this.steady.set(f, is);
        return is;
    }

    private readonly steady = new Map<ts.Node, boolean>();

    /** Whether the page calls `f` too, as the function that makes a sprite does: it draws what there is then. */
    private isPagesToo(f: ts.FunctionLikeDeclaration): boolean {
        return ts.isMethodDeclaration(f) && this.calls.of(f).some(call => !ts.findAncestor(call, n => isView(n) || this.runs.has(n)));
    }

    /** Whether `f` sets a field of its object's that isn't the page's, or changes a list there. */
    private isChanging(f: ts.Node): boolean {
        const isOwn = (e: ts.Expression): boolean => {
            let at = bare(e), field: ts.Expression | undefined;
            while (ts.isPropertyAccessExpression(at) || ts.isElementAccessExpression(at)) [field, at] = [at, bare(at.expression)];
            return !!field && at.kind === ts.SyntaxKind.ThisKeyword && !this.draws.isPages(this.checker.getTypeAtLocation(field));
        };
        const look = (n: ts.Node): boolean => !isView(n) && (ts.isBinaryExpression(n) && n.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && n.operatorToken.kind <= ts.SyntaxKind.LastAssignment && isOwn(n.left)
            || (ts.isPostfixUnaryExpression(n) || ts.isPrefixUnaryExpression(n) && (n.operator === ts.SyntaxKind.PlusPlusToken || n.operator === ts.SyntaxKind.MinusMinusToken)) && isOwn(n.operand)
            || ts.isCallExpression(n) && ts.isPropertyAccessExpression(n.expression) && CHANGES.has(n.expression.name.text) && isOwn(n.expression.expression) || !!ts.forEachChild(n, look));
        return look(f);
    }

    // ---------------------------------------------------------------------------------------------------- which lines

    /** The statements of `list`, and of what is in those that don't only draw themselves. */
    private look(list: readonly ts.Statement[], always: boolean, found: Map<ts.Statement, Does>, lists: { list: readonly ts.Statement[]; always: boolean }[]): void {
        lists.push({ list, always });
        for (const s of list) {
            const does = this.without.has(s) ? null : this.statement(s);
            if (does) found.set(s, does);
            if (!does || this.isSoft(s)) this.into(s, found, lists);
            if (leaves(s)) always = false; // if (this.taken) return;
        }
    }

    private into(s: ts.Node, found: Map<ts.Statement, Does>, lists: { list: readonly ts.Statement[]; always: boolean }[]): void {
        const go = (one: ts.Statement | undefined) => one && this.look(ts.isBlock(one) ? one.statements : [one], false, found, lists);
        if (ts.isBlock(s)) this.look(s.statements, false, found, lists);
        else if (ts.isIfStatement(s)) {
            go(s.thenStatement);
            go(s.elseStatement);
        } else if (ts.isIterationStatement(s, false) || ts.isLabeledStatement(s)) go(s.statement);
        else if (ts.isSwitchStatement(s)) for (const c of s.caseBlock.clauses) this.look(c.statements, false, found, lists);
        else if (ts.isTryStatement(s)) for (const b of [s.tryBlock, s.catchClause?.block, s.finallyBlock]) go(b);
        else if (ts.isExpressionStatement(s) && ts.isCallExpression(s.expression)) { // this.coins.forEach(coin => { ... });
            for (const a of s.expression.arguments) if (ts.isArrowFunction(a) && ts.isBlock(a.body) && ts.isPropertyAccessExpression(s.expression.expression) && s.expression.expression.name.text === "forEach") go(a.body);
        }
    }

    /** What `s` draws. Null where it does anything else, or may. */
    private statement(s: ts.Statement): Does | null {
        const does = nothing();
        return this.only(s, does) && (does.draws.length > 0 || does.locals.size > 0) ? does : null;
    }

    private only(s: ts.Statement, does: Does): boolean {
        if (ts.isExpressionStatement(s)) return this.line(s.expression, does);
        if (ts.isBlock(s)) return s.statements.every(one => this.only(one, does));
        if (ts.isIfStatement(s)) return this.reads(s.expression, does) && this.only(s.thenStatement, does) && (!s.elseStatement || this.only(s.elseStatement, does));
        if (ts.isForOfStatement(s)) {
            const made = ts.isVariableDeclarationList(s.initializer) ? s.initializer.declarations[0] : undefined;
            return !s.awaitModifier && !!made && ts.isIdentifier(made.name) && this.reads(s.expression, does) && this.only(s.statement, does);
        }
        if (ts.isForStatement(s)) { // for (let i = 0; i < 3; i++) this.hearts[i]!.hidden = i < this.hp;
            const { initializer: made, condition, incrementor: step } = s;
            return !!made && ts.isVariableDeclarationList(made) && made.declarations.every(d => ts.isIdentifier(d.name) && !!d.initializer && this.reads(d.initializer, does)) && !!condition && this.reads(condition, does)
                && !!step && (ts.isPostfixUnaryExpression(step) || ts.isPrefixUnaryExpression(step)) && made.declarations.some(d => d.name.getText() === step.operand.getText()) && this.only(s.statement, does);
        }
        if (ts.isVariableStatement(s)) {
            if (!(s.declarationList.flags & ts.NodeFlags.Const)) return false;
            return s.declarationList.declarations.every(d => {
                if (!ts.isIdentifier(d.name) || !d.initializer || !this.reads(d.initializer, does)) return false;
                does.locals.add(d);
                return true;
            });
        }
        return s.kind === ts.SyntaxKind.EmptyStatement;
    }

    /** Whether the line `e` only draws. */
    private line(e: ts.Expression, does: Does): boolean {
        e = bare(e);
        const drawn = this.draws.of(e);
        if (drawn) {
            const root = this.root(drawn.root, does);
            if (root === null || drawn.moves && !this.isPart(root) && !this.isOnlyLook(root)) return false;
            if (root) does.draws.push({ ...root, first: root.first ?? drawn.first, sets: root.first ? [...drawn.sets, root.first] : drawn.sets, once: drawn.once, moves: drawn.moves, lasts: drawn.lasts });
            return drawn.given.every(g => this.reads(g, does));
        }
        // this.hp > 3 ? this.bar.show() : this.bar.hide(); and this.isHit && this.flash();
        if (ts.isConditionalExpression(e)) return this.reads(e.condition, does) && this.line(e.whenTrue, does) && this.line(e.whenFalse, does);
        if (ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.AmpersandAmpersandToken) return this.reads(e.left, does) && this.line(e.right, does);
        if (!ts.isCallExpression(e)) return false;
        if (ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "forEach" && e.arguments.length === 1) {
            const f = e.arguments[0]!;
            return ts.isArrowFunction(f) && !!this.checker.getResolvedSignature(e)?.declaration?.getSourceFile().isDeclarationFile && this.reads(e.expression.expression, does) && (ts.isBlock(f.body) ? this.only(f.body, does) : this.line(f.body, does));
        }
        // this.flash(), which only draws itself
        const to = this.checker.getResolvedSignature(e)?.declaration as ts.FunctionLikeDeclaration | undefined, on = ts.isPropertyAccessExpression(e.expression) ? e.expression.expression : null;
        if (!to?.body || to.getSourceFile().isDeclarationFile || !(!on || this.reads(on, does)) || !e.arguments.every(g => this.reads(g, does))) return false;
        const own = this.function(to);
        if (!own || [to, ...own.runs].some(f => this.isBetween(f))) return false;
        const isShown = this.isPagesToo(to);
        does.draws.push(...own.draws.map(d => isShown ? { ...d, lasts: false } : d));
        does.uses.push(...own.uses);
        for (const f of [to, ...own.runs]) does.runs.add(f);
        return true;
    }

    /** What the function `f` draws, where it does nothing else. */
    private function(f: ts.FunctionLikeDeclaration): Does | null {
        const had = this.own.has(f) ? null : this.does.get(f);
        if (had !== undefined) return had;
        this.does.set(f, null); // (One that calls itself)
        const does = nothing(), { body } = f, is = !!body && !(ts.getCombinedModifierFlags(f) & ts.ModifierFlags.Async) && !f.asteriskToken && f.parameters.every(p => ts.isIdentifier(p.name)) && this.isAlone(f)
            && (ts.isBlock(body) ? body.statements.every(s => this.only(s, does)) : this.line(body, does)) && does.draws.length > 0;
        this.does.set(f, is ? does : null);
        return is ? does : null;
    }

    /** Whether `f` reads a number of the match's that a frame has between two ticks: drawn once by that, it stays wrong, so its View is in there, where the number is the tick's. */
    private isBetween(f: ts.Node): boolean {
        const look = (n: ts.Node): boolean => {
            const made = ts.isPropertyAccessExpression(n) ? this.checker.getSymbolAtLocation(n.name)?.valueDeclaration : undefined;
            if (made && (ts.isPropertyDeclaration(made) || ts.isAccessor(made)) && (this.ours.has(made.parent) || made.getSourceFile().isDeclarationFile && /^(?:position|rotation|localPosition|localRotation|localScale)$/.test((n as ts.PropertyAccessExpression).name.text) && !this.draws.isPages(this.checker.getTypeAtLocation((n as ts.PropertyAccessExpression).expression)))
                && isBlended(this.checker, this.checker.getTypeAtLocation(n))) return true;
            return !!ts.forEachChild(n, look);
        };
        const had = this.between.get(f) ?? look((f as ts.FunctionLikeDeclaration).body!);
        this.between.set(f, had);
        return had;
    }

    private readonly between = new Map<ts.Node, boolean>();

    /** Whether no class under or above `f`'s has another method for it: which of them runs isn't known. */
    private isAlone(f: ts.FunctionLikeDeclaration): boolean {
        if (!ts.isMethodDeclaration(f)) return true;
        const name = f.name.getText();
        let has = this.methods.get(name);
        if (!has) {
            const own = this.calls.named(name).flatMap(at => ts.isMethodDeclaration(at.parent) && at.parent.name === at ? [at.parent.parent] : []);
            this.methods.set(name, has = { own: new Set(own), under: new Set(own.flatMap(one => this.above(one))) });
        }
        return !has.under.has(f.parent) && !this.above(f.parent).some(one => has.own.has(one));
    }

    /** The classes that `one` extends, from the next on. */
    private above(one: ts.Node): readonly ts.Node[] {
        const all: ts.Node[] = [];
        for (let at: ts.Node | undefined = one; at && all.length < 40;) {
            const base: ts.Expression | undefined = ts.isClassLike(at) ? at.heritageClauses?.find(c => c.token === ts.SyntaxKind.ExtendsKeyword)?.types[0] : undefined;
            at = base && this.checker.getTypeAtLocation(base).getSymbol()?.declarations?.find(ts.isClassLike);
            if (at) all.push(at);
        }
        return all;
    }

    /** Whether the match runs the line with `n`, and not in a View. */
    private isInMatch(n: ts.Node): boolean {
        for (let at: ts.Node | undefined = n; at; at = at.parent) {
            if (isView(at)) return false;
            if (this.runs.has(at)) return true;
        }
        return false;
    }

    /** Whether `n` is a function that only draws, which has no View of its own. */
    private isDrawing(n: ts.Node): boolean {
        return this.runs.has(n) && !this.ticks.has(n) && ts.isFunctionLike(n) && !!this.function(n as ts.FunctionLikeDeclaration);
    }

    // ---------------------------------------------------------------------------------------------------- what it uses

    /** The object of the page's that `e` is: a field of a class or a variable outside them. Undefined for one made there, and null where it isn't known. */
    private root(e: ts.Expression, does: Does): (Use & { readonly first: string | null }) | null | undefined {
        e = bare(e);
        if (ts.isNewExpression(e)) return this.reads(e, does) || this.draws.isPages(this.checker.getTypeAtLocation(e)) && !!e.arguments?.every(a => this.reads(a, does)) ? undefined : null;
        if (ts.isPropertyAccessExpression(e)) {
            const of = this.checker.getSymbolAtLocation(e.name);
            return of && this.draws.isPages(this.checker.getTypeAtLocation(e)) && this.reads(e.expression, does) ? { of, at: e.name, first: null } : null;
        }
        if (ts.isElementAccessExpression(e)) return this.reads(e.argumentExpression, does) ? this.root(e.expression, does) : null; // this.bars[1]
        if (!ts.isIdentifier(e)) return null;
        let of = this.checker.getSymbolAtLocation(e);
        if (of && of.flags & ts.SymbolFlags.Alias) of = this.checker.getAliasedSymbol(of);
        const made = of?.valueDeclaration;
        if (!of || !made || !this.draws.isPages(this.checker.getTypeAtLocation(e))) return null;
        if (made.getSourceFile().isDeclarationFile || ts.isVariableDeclaration(made) && ts.isSourceFile(made.parent.parent.parent)) return { of, at: e, first: null };
        if (ts.isParameter(made)) return ts.isArrowFunction(made.parent) ? this.each(made.parent, does) : null;
        if (!ts.isVariableDeclaration(made)) return null;
        // const bar = this.hud.bar; for (const part of this.parts)
        const loop = made.parent.parent, from = ts.isForOfStatement(loop) ? loop.expression : made.initializer;
        if (!from || !(ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const)) return null;
        return this.start(from, does);
    }

    /** ...of each thing that `forEach` hands `f`. */
    private each(f: ts.ArrowFunction, does: Does): (Use & { readonly first: string | null }) | null | undefined {
        const call = f.parent;
        return ts.isCallExpression(call) && ts.isPropertyAccessExpression(call.expression) && call.expression.name.text === "forEach" ? this.start(call.expression.expression, does) : null;
    }

    /** What `e` is read of, `this.mesh` of `this.mesh.material`, and the first name on the way: `material`. */
    private start(e: ts.Expression, does: Does): (Use & { readonly first: string | null }) | null | undefined {
        let first: string | null = null;
        for (e = bare(e); ; e = bare(e)) {
            const root = this.root(e, does);
            if (root !== null) return root && { ...root, first: root.first ?? first };
            if (ts.isPropertyAccessExpression(e)) [first, e] = [e.name.text, e.expression];
            else if (ts.isElementAccessExpression(e)) e = e.expression;
            else if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression)) [first, e] = [e.expression.name.text, e.expression.expression];
            else return null;
        }
    }

    /** Whether the thing is a field of a class that has where it is for itself: `this.lifeBar.x = this.position.x`. */
    private isOnlyLook(root: Use | undefined): boolean {
        const made = root?.of.valueDeclaration;
        return !!made && ts.isPropertyDeclaration(made) && this.parted.has(made.parent);
    }

    /** Whether the thing is the picture of such a class, which the match reads nothing of. */
    private isPicture(use: Use): boolean {
        return this.isOnlyLook(use) && this.parted.get(use.of.valueDeclaration!.parent) === use.of.name;
    }

    /** Whether the thing is a part of another of the page's: `this.body.add(this.wheel)`. */
    private isPart(root: Use | undefined): boolean {
        return !!root && (this.parts ??= new Set(["add", "attach", "addChild"].flatMap(name => this.calls.named(name)).flatMap(at => {
            const call = at.parent.parent, on = ts.isPropertyAccessExpression(at.parent) && at.parent.name === at ? at.parent.expression : null;
            if (!on || !ts.isCallExpression(call) || call.expression !== at.parent || /stage/i.test(on.getText()) || !/^(?:Group|Object3D|Mesh|Container|SkinnedMesh|Bone)$/.test(this.checker.getTypeAtLocation(on).getSymbol()?.name ?? "")) return [];
            return call.arguments.flatMap(a => {
                const e = bare(a), of = this.checker.getSymbolAtLocation(ts.isPropertyAccessExpression(e) ? e.name : e);
                return of ? [of] : [];
            });
        }))).has(root.of);
    }

    /** Whether working `n` out changes nothing, in the match or on the page. */
    private reads(n: ts.Node, does: Does): boolean {
        if (ts.isTypeNode(n)) return true;
        if (ts.isAwaitExpression(n) || ts.isYieldExpression(n) || ts.isDeleteExpression(n) || ts.isPostfixUnaryExpression(n) || ts.isClassLike(n) || ts.isTaggedTemplateExpression(n)) return false;
        if (ts.isPrefixUnaryExpression(n) && (n.operator === ts.SyntaxKind.PlusPlusToken || n.operator === ts.SyntaxKind.MinusMinusToken)) return false;
        if (ts.isBinaryExpression(n) && n.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && n.operatorToken.kind <= ts.SyntaxKind.LastAssignment) return false;
        if (ts.isNewExpression(n)) {
            const of = this.checker.getTypeAtLocation(n).getSymbol();
            return !!of && VALUES.test(of.name) && !!of.declarations?.every(d => d.getSourceFile().isDeclarationFile) && !!n.arguments?.every(a => this.reads(a, does));
        }
        if (ts.isFunctionLike(n)) return false;
        if (ts.isCallExpression(n)) return this.works(n, does);
        if (ts.isPropertyAccessExpression(n)) {
            const symbol = this.checker.getSymbolAtLocation(n.name), made = symbol?.valueDeclaration;
            if (made && ts.isGetAccessor(made) && !made.getSourceFile().isDeclarationFile && !this.isCalm(made)) return false;
            if (symbol && made && !made.getSourceFile().isDeclarationFile && this.draws.isPages(this.checker.getTypeAtLocation(n))) does.uses.push({ of: symbol, at: n.name });
            return this.reads(n.expression, does);
        }
        return ts.forEachChild(n, c => this.reads(c, does) ? undefined : true) === undefined;
    }

    /** Whether a call only works something out of what it's given. */
    private works(n: ts.CallExpression, does: Does): boolean {
        const to = this.checker.getResolvedSignature(n)?.declaration as ts.FunctionLikeDeclaration | undefined, on = ts.isPropertyAccessExpression(n.expression) ? n.expression : null;
        if (!to) return false;
        const given = () => (!on || this.reads(on.expression, does)) && n.arguments.every(a => ts.isArrowFunction(a) ? this.isCalm(a) : this.reads(a, does));
        if (!to.getSourceFile().isDeclarationFile) return this.isCalm(to) && given();
        if (threeMath(this.checker, n.expression)) return n.arguments.every(a => this.reads(a, does));
        const of = (this.checker.getSymbolAtLocation(on ? on.name : n.expression) as { parent?: ts.Symbol } | undefined)?.parent?.name;
        if (LIB.test(to.getSourceFile().fileName)) return (on ? !!of && WORKS.test(of) && !CHANGES.has(on.name.text) : WORKS_ALONE.has(n.expression.getText())) && given();
        // new THREE.Vector3().copy(sun).normalize(): of a value that this line has made
        if (on && VALUES.test(of ?? "") && isFresh(on.expression)) return given();
        // document.getElementById("score"), and what a View may ask an engine for
        return !!on && (/^(?:getElementById|querySelector|getObjectByName|getChildByName|clone)$/.test(on.name.text) || !!of && VALUES.test(of) && /^(?:get\w*|length|dot|distanceTo|angleTo|equals)$/.test(on.name.text)) && given();
    }

    /** Whether the project's own function `f` only works something out. */
    private isCalm(f: ts.FunctionLikeDeclaration): boolean {
        const had = this.calm.get(f);
        if (had !== undefined) return had;
        this.calm.set(f, false); // (One that calls itself)
        const own = nothing(), isOwn = (e: ts.Expression): boolean => { // let sum = 0; ... sum += x;
            const made = ts.isIdentifier(e) ? this.checker.getSymbolAtLocation(e)?.valueDeclaration : undefined;
            return !!made && ts.isVariableDeclaration(made) && !!ts.findAncestor(made, p => p === f);
        };
        const look = (n: ts.Node): boolean => {
            if (ts.isExpressionStatement(n)) {
                const e = n.expression;
                return ts.isBinaryExpression(e) && isOwn(e.left) ? look(e.right) : (ts.isPrefixUnaryExpression(e) || ts.isPostfixUnaryExpression(e)) && isOwn(e.operand);
            }
            if (ts.isStatement(n) && !ts.isBlock(n) && !(ts.isReturnStatement(n) || ts.isIfStatement(n) || ts.isVariableStatement(n) || ts.isForOfStatement(n) || ts.isSwitchStatement(n) || ts.isBreakOrContinueStatement(n))) return false;
            if (ts.isBlock(n) || ts.isStatement(n) || ts.isVariableDeclarationList(n) || ts.isCaseBlock(n) || ts.isCaseOrDefaultClause(n)) return ts.forEachChild(n, c => look(c) ? undefined : true) === undefined;
            if (ts.isVariableDeclaration(n)) return !n.initializer || look(n.initializer);
            return this.reads(n, own);
        };
        const is = !!f.body && !(ts.getCombinedModifierFlags(f) & ts.ModifierFlags.Async) && !f.asteriskToken && this.isAlone(f) && look(f.body) && !own.uses.length;
        this.calm.set(f, is);
        return is;
    }

    // ---------------------------------------------------------------------------------------------------- who reads it back

    /** The first line of the match's own, in none of `found`, that reads what `does` sets, or sets what it reads. */
    private reader(does: Does, round: Round): { readonly at: ts.Identifier; readonly draw: Draw | null } | null {
        for (const draw of does.draws) for (const at of this.others(draw, round)) if (readsBack(this.checker, at, draw)) return { at, draw };
        for (const use of does.uses) if (!this.isPicture(use)) for (const at of this.others(use, round)) if (changes(at, use)) return { at, draw: null };
        return null;
    }

    /** Where the match's own lines name `use`'s object, but for those of `found`. */
    private others(use: Use, { found, drawing, others }: Round): readonly ts.Identifier[] {
        if (use.of.name === "console") return [];
        const had = others.get(use.of);
        if (had) return had;
        const all = (this.names.get(use.of) ?? []).filter(at => {
            for (let n: ts.Node = at; !drawing.has(n); n = n.parent) {
                if (found.has(n as ts.Statement)) return false;
                if (this.runs.has(n)) return true;
            }
            return false;
        });
        others.set(use.of, all);
        return all;
    }

    // ---------------------------------------------------------------------------------------------------- what goes together

    /** The Views of `list`: each run of lines that only draw. An `if` that asks the match alone is part of one only beside a line that isn't. */
    private together(list: readonly ts.Statement[], always: boolean, found: ReadonlyMap<ts.Statement, Does>): View[] {
        const views: View[] = [];
        for (let i = 0; i < list.length;) {
            let end = i;
            while (end < list.length && found.has(list[end]!)) end++;
            let lines = list.slice(i, end);
            i = Math.max(end, i + 1);
            // (A variable that a line after them has too stays, and so does what is before it in none of these)
            for (let less = true; less && lines.length;) {
                less = false;
                const all = lines.map(s => found.get(s)!), apart = all.findIndex(d => [...d.locals].some(v => v.parent.parent.parent === lines[0]!.parent && !this.isWithin(v, lines)));
                if (apart >= 0) {
                    const [before, after] = [lines.slice(0, apart), lines.slice(apart + 1)];
                    if (after.length) views.push(...this.together(after, always, found));
                    lines = before;
                    less = true;
                }
            }
            const away = lines.findIndex(s => this.isParted(s, lines)); // (It draws with what a line that stays has made)
            if (away >= 0) {
                if (away + 1 < lines.length) views.push(...this.together(lines.slice(away + 1), always, found));
                lines = lines.slice(0, away);
            }
            while (lines.length && !found.get(lines.at(-1)!)!.draws.length) lines = lines.slice(0, -1);
            while (lines.length && !found.get(lines[0]!)!.draws.length && !this.isUsed(lines[0]!, lines.slice(1))) lines = lines.slice(1);
            if (lines.length && lines.some(s => !this.isSoft(s))) views.push({ lines, always: always && !list.slice(0, list.indexOf(lines[0]!)).some(leaves) });
        }
        return views;
    }

    /** Whether `s` is an `if` that asks nothing of the page: the match asks it, and the View is in it. */
    private isSoft(s: ts.Statement): boolean {
        if (ts.isBlock(s)) return true;
        const asks = (n: ts.Node): boolean => (ts.isPropertyAccessExpression(n) || ts.isIdentifier(n) || ts.isCallExpression(n)) && this.draws.isPages(this.checker.getTypeAtLocation(n)) || !!ts.forEachChild(n, asks);
        return ts.isIfStatement(s) && !this.whole.has(s) && !asks(s.expression);
    }

    /** Whether all that names the variable `v` is in `lines`. */
    private isWithin(v: ts.VariableDeclaration, lines: readonly ts.Statement[]): boolean {
        return this.placesOf(v).every(at => !!ts.findAncestor(at, p => lines.includes(p as ts.Statement)));
    }

    /** Whether `s` uses an object of the page's that a line before, in none of `lines`, has in a variable: `const bar = document.getElementById("bar")`. */
    private isParted(s: ts.Statement, lines: readonly ts.Statement[]): boolean {
        const look = (n: ts.Node): boolean => {
            const made = ts.isIdentifier(n) && !(ts.isPropertyAccessExpression(n.parent) && n.parent.name === n) ? this.checker.getSymbolAtLocation(n)?.valueDeclaration : undefined;
            if (made && (ts.isVariableDeclaration(made) || ts.isBindingElement(made)) && !made.getSourceFile().isDeclarationFile && ts.findAncestor(made, ts.isFunctionLike) && this.draws.isPages(this.checker.getTypeAtLocation(n)) && !ts.findAncestor(made, p => lines.includes(p as ts.Statement))) return true;
            return !!ts.forEachChild(n, look);
        };
        return look(s);
    }

    private isUsed(s: ts.Statement, lines: readonly ts.Statement[]): boolean {
        return ts.isVariableStatement(s) && s.declarationList.declarations.some(d => this.placesOf(d).some(at => !!ts.findAncestor(at, p => lines.includes(p as ts.Statement))));
    }

    /** Where its function names the variable `v`, but for where it's made. */
    private placesOf(v: ts.VariableDeclaration): readonly ts.Node[] {
        const name = v.name as ts.Identifier, symbol = this.checker.getSymbolAtLocation(name), all: ts.Node[] = [], look = (n: ts.Node): void => {
            if (ts.isIdentifier(n) && n.text === name.text && n !== name && (ts.isShorthandPropertyAssignment(n.parent) || this.checker.getSymbolAtLocation(n) === symbol)) all.push(n);
            ts.forEachChild(n, look);
        };
        look(ts.findAncestor(v, ts.isFunctionLike)!);
        return all;
    }
}

/** Whether `e` is a value that the line itself makes: `new THREE.Color(1, 0, 0)`, `this.sun.clone()`, or what a method of such a one gives. */
function isFresh(e: ts.Expression): boolean {
    e = bare(e);
    if (ts.isNewExpression(e)) return true;
    return ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && (e.expression.name.text === "clone" || isFresh(e.expression.expression));
}

/** Whether the thing is gone after `s`: a line under it there is `this.destroy()`. */
function isLast(s: ts.Statement): boolean {
    const { statements } = s.parent as ts.Block;
    return !!statements && statements.slice(statements.indexOf(s) + 1).some(one => ts.isExpressionStatement(one) && /^this\s*\.\s*destroy\(/.test(one.getText()));
}

/** Whether `s` may end the tick, or the turn of a loop. */
function leaves(s: ts.Node): boolean {
    return ts.isReturnStatement(s) || ts.isBreakOrContinueStatement(s) || ts.isThrowStatement(s) || !ts.isFunctionLike(s) && !!ts.forEachChild(s, leaves);
}

const views = new WeakMap<ts.SourceFile, string>();
/** What `file` calls View: another name where it has one of its own. */
function viewOf(file: ts.SourceFile): string {
    const had = views.get(file);
    if (had !== undefined) return had;
    const name = file.statements.flatMap(s => ts.isImportDeclaration(s) && s.moduleSpecifier.getText(file).includes("@purrnet/cheetah") && s.importClause?.namedBindings && ts.isNamedImports(s.importClause.namedBindings) ? [...s.importClause.namedBindings.elements] : [])
        .find(e => e.propertyName?.text === "View")?.name.text ?? "View";
    views.set(file, name);
    return name;
}

const isView = (n: ts.Node): boolean => ts.isCallExpression(n) && ts.isIdentifier(n.expression) && n.expression.text === viewOf(n.getSourceFile());

/** Whether `f` is marked as the page's: `@view`, `@viewCall`, `@on(Events.Shown) @local`. */
function isPages(f: ts.Node): boolean {
    return ts.canHaveDecorators(f) && !!ts.getDecorators(f)?.some(d => /^@(?:view|viewCall|local)\b/.test(d.getText()));
}

/** The object that `at` names, as `this.mesh` does, without what only its type says. */
function wholeOf(at: ts.Identifier): ts.Node {
    let e: ts.Node = ts.isPropertyAccessExpression(at.parent) && at.parent.name === at ? at.parent : at;
    while (ts.isParenthesizedExpression(e.parent) || ts.isNonNullExpression(e.parent) || ts.isAsExpression(e.parent)) e = e.parent;
    return e;
}

/** What is read of the object there: `visible`. */
function readOf(at: ts.Identifier): string | undefined {
    const e = wholeOf(at), up = e.parent;
    return ts.isPropertyAccessExpression(up) && up.expression === e ? up.name.text : undefined;
}

/** Whether `e` is only asked for being there: `if (this.hint)`. */
function isAsked(e: ts.Node): boolean {
    const up = e.parent;
    if (ts.isIfStatement(up) || ts.isConditionalExpression(up) && up.condition === e || ts.isPrefixUnaryExpression(up) && up.operator === ts.SyntaxKind.ExclamationToken) return true;
    if (!ts.isBinaryExpression(up)) return false;
    const is = up.operatorToken.kind, other = up.left === e ? up.right : up.left;
    if (is === ts.SyntaxKind.AmpersandAmpersandToken || is === ts.SyntaxKind.BarBarToken) return is === ts.SyntaxKind.AmpersandAmpersandToken && up.left === e || isAsked(up);
    return (is === ts.SyntaxKind.EqualsEqualsEqualsToken || is === ts.SyntaxKind.ExclamationEqualsEqualsToken || is === ts.SyntaxKind.EqualsEqualsToken || is === ts.SyntaxKind.ExclamationEqualsToken)
        && (other.kind === ts.SyntaxKind.NullKeyword || other.getText() === "undefined");
}

/** Whether `e` is handed to one of the page's calls whose answer nobody takes, and that calls nothing back: `this.scene.tweens.add({ targets: this.sprite })`. */
function isGiven(checker: ts.TypeChecker, e: ts.Node): boolean {
    const call = ts.findAncestor(e, n => ts.isStatement(n) || ts.isCallExpression(n) || ts.isFunctionLike(n)), calls = (n: ts.Node): boolean => ts.isFunctionLike(n) || !!ts.forEachChild(n, calls);
    return !!call && ts.isCallExpression(call) && ts.isExpressionStatement(call.parent) && !calls(call) && call.arguments.some(a => !!ts.findAncestor(e, n => n === a)) && !!checker.getResolvedSignature(call)?.declaration?.getSourceFile().isDeclarationFile;
}

/** Whether the line with `at`, the object that `draw` changes, may read what it set, or puts another object there. */
function readsBack(checker: ts.TypeChecker, at: ts.Identifier, { first, sets, once, at: draw }: Draw): boolean {
    const e = wholeOf(at), up = e.parent;
    if (!ts.isPropertyAccessExpression(up) || up.expression !== e) return !once && !isAsked(e) && !isGiven(checker, e) || ts.isBinaryExpression(up) && up.left === e && up.operatorToken.kind === ts.SyntaxKind.EqualsToken;
    const [one, other] = [idOf(at), idOf(draw)];
    if (one !== undefined && other !== undefined && one !== other) return false;
    // (A line that sets it, or calls it for nothing it gives, reads nothing: `this.sprite.setFlipX(true).setDepth(2);`)
    let last: ts.Node = up;
    while (ts.isPropertyAccessExpression(last.parent) || (ts.isCallExpression(last.parent) || ts.isElementAccessExpression(last.parent)) && last.parent.expression === last || ts.isNonNullExpression(last.parent) || ts.isParenthesizedExpression(last.parent) || ts.isAsExpression(last.parent)) last = last.parent;
    const by = last.parent;
    if (ts.isExpressionStatement(by) || ts.isBinaryExpression(by) && by.left === last && by.operatorToken.kind === ts.SyntaxKind.EqualsToken && ts.isExpressionStatement(by.parent)) return false;
    // (What a method gives may be of anything: `this.mesh.getWorldPosition(at)`)
    return up.name.text === first && !once || sets.includes(up.name.text) || !once && ts.isCallExpression(up.parent) && up.parent.expression === up;
}

/** What `document.getElementById("score")` asks for, by where it names `document`. */
function idOf(at: ts.Node): string | undefined {
    const up = at.parent, call = up.parent, id = ts.isPropertyAccessExpression(up) && /^(?:getElementById|querySelector)$/.test(up.name.text) && ts.isCallExpression(call) ? call.arguments[0] : undefined;
    return id && ts.isStringLiteralLike(id) ? id.text.replace(/^#/, "") : undefined;
}

/** Whether the line with `at` changes the object there: sets it, or something of it that `use` may read, or calls it for nothing it gives. */
function changes(at: ts.Identifier, use: Use): boolean {
    const set = readOf(at), read = readOf(use.at as ts.Identifier);
    let e: ts.Node = at;
    while (ts.isPropertyAccessExpression(e.parent) || ts.isParenthesizedExpression(e.parent) || ts.isNonNullExpression(e.parent) || ts.isAsExpression(e.parent) || ts.isElementAccessExpression(e.parent) && e.parent.expression === e
        || ts.isCallExpression(e.parent) && e.parent.expression === e) e = e.parent;
    const up = e.parent;
    if (set && read && set !== read && ts.isPropertyAccessExpression(e)) return false; // (this.sprite.x = 3; and this.sprite.flipX)
    return ts.isExpressionStatement(up) || ts.isBinaryExpression(up) && up.left === e && up.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && up.operatorToken.kind <= ts.SyntaxKind.LastAssignment
        || ts.isPostfixUnaryExpression(up) || ts.isPrefixUnaryExpression(up) && up.operator !== ts.SyntaxKind.ExclamationToken && up.operator !== ts.SyntaxKind.MinusToken;
}

// ---------------------------------------------------------------------------------------------------- written

/** Writes `view` where its lines are. What is said of it: its first line, and how many follow. */
export function wrap({ lines }: View, edits: Edits): string {
    const { file, text } = edits, [first] = lines, last = lines.at(-1)!, start = first!.getStart(file), use = edits.use("View"), isOne = lines.length === 1;
    const said = text.slice(start, first!.end).replace(/;$/, "").replace(/\s+/g, " "), short = said.length > 60 ? `${said.slice(0, 57)}...` : said;
    const what = `\`${short}\` ${isOne ? "" : `and the ${lines.length === 2 ? "line" : `${lines.length - 1} lines`} after it `}in \`${use}(() => ${isOne && ts.isExpressionStatement(first!) ? "..." : "{ ... }"})\``;
    if (isOne && ts.isExpressionStatement(first!) && (ts.isCallExpression(first.expression) || ts.isVoidExpression(first.expression))) {
        edits.put(start, start, `${use}(() => `);
        edits.put(first.expression.end, first.expression.end, ")");
        return what;
    }
    const ends = edits.semicolon ? ";" : "", isShort = isOne && !text.slice(start, last.end).includes("\n");
    if (isShort) {
        edits.put(start, start, `${use}(() => { `);
        edits.put(last.end, last.end, ` })${ends}`);
        return what;
    }
    const outer = edits.indentOf(start), block = ts.isBlock(first!.parent) ? edits.indentOf(first!.parent.end - 1) : "", unit = outer.startsWith(block) && outer.length > block.length && block !== "" ? outer.slice(block.length) : outer.includes("\t") ? "\t" : "    ";
    edits.put(start, start, `${use}(() => {${edits.newline}${outer}${unit}`);
    for (let at = text.indexOf("\n", start); at >= 0 && at < last.end; at = text.indexOf("\n", at + 1)) {
        if (!/^[ \t]*\r?\n/.test(text.slice(at + 1)) && !isInText(file, at + 1)) edits.put(at + 1, at + 1, unit);
    }
    // (With what is said beside the last line)
    const beside = /^[ \t]*(?:\/\/[^\r\n]*|\/\*[^\r\n]*?\*\/(?=[ \t]*\r?\n))/.exec(text.slice(last.end)), to = last.end + (beside?.[0].length ?? 0);
    edits.put(to, to, `${edits.newline}${outer}})${ends}`);
    return what;
}

/** Whether `at` is in a text of several lines, where a space more is one in the text. */
function isInText(file: ts.SourceFile, at: number): boolean {
    let found = false;
    const look = (n: ts.Node): void => {
        if (found || n.pos > at || n.end < at) return;
        if ((ts.isNoSubstitutionTemplateLiteral(n) || n.kind === ts.SyntaxKind.TemplateHead || n.kind === ts.SyntaxKind.TemplateMiddle || n.kind === ts.SyntaxKind.TemplateTail) && n.getStart(file) < at && at < n.end) found = true;
        ts.forEachChild(n, look);
    };
    look(file);
    return found;
}
