// The lines of a class that was an engine's object and is the match's now: `class Player extends Phaser.GameObjects.Image`. Where it
// is, its turn and its size are the match's (`this.x += 5` is a new `this.position`), what it looks like is its sprite's
// (`this.sprite?.setTint(red)`), and what else it asks of the engine it asks of that sprite. What a line works out and in which
// order stays as it was.

import ts from "@typescript/typescript6";
import { memberDeclaration } from "./calls.js";
import type { Line } from "./classes.js";
import { bare } from "./draws.js";
import type { Edits } from "./edits.js";
import type { Bodies, BodyPlan } from "./split-bodies.js";

/** How the classes of one line are split. */
export interface Plan {
    readonly line: Line;
    /** What the sprite is, as the class's file writes it: `Phaser.GameObjects.Image`. */
    readonly type: string;
    /** What the scene makes it with: `image`. */
    readonly maker: string;
    /** The fields and the method that the class gets, by names that it hasn't yet. */
    readonly sprite: string;
    readonly turn: string;
    readonly turnTo: string;
    readonly active: string;
    /** Whether it's shown, where a line of the match's says so, and the method that shows it, with the turn of what has a body: who joins later sees it so too. */
    readonly visible: string;
    readonly show: string;
    /** Which of `turn`, `active` and `visible` a line needs, and whether one reads the turn for itself: Phaser's is within half a turn. */
    readonly needs: Set<"turn" | "active" | "visible" | "half">;
    /** What its code does with its Arcade body. Null where it has none. */
    readonly body: BodyPlan | null;
}

/** A parameter of a split class's constructor, a member of what it's handed, or a field, that goes: the scene, which its sprite has, or a frame that nobody gives. */
export interface Gone {
    readonly plan: Plan;
    readonly isScene: boolean;
}

/** Where a line goes that is moved to the function which makes the sprite: `ship` is the object there, `sprite` its sprite. */
export interface Into {
    readonly self: string;
    readonly sprite: string;
    readonly scene: string;
    /** What the constructor is handed and a field keeps for it, by its text. */
    readonly kept: ReadonlyMap<string, string>;
    /** It goes to another method of the match's, where there is a body: what it asks of the page is what it asked in its own. */
    readonly isMatchs?: true;
}

const A = ts.SyntaxKind;
const isSet = (kind: ts.SyntaxKind) => kind >= A.FirstAssignment && kind <= A.LastAssignment;
/** What a line of the match's says of where the thing is, by the engine's methods. */
const PLACES: ReadonlySet<string> = new Set(["setPosition", "setX", "setY", "setRotation", "setAngle", "setScale", "setActive"]);
/** The look that a line sets by a field, and the method that does the same. */
const SETTERS: Readonly<Record<string, string>> = { alpha: "setAlpha", tint: "setTint", visible: "setVisible", depth: "setDepth", flipX: "setFlipX", flipY: "setFlipY", text: "setText", blendMode: "setBlendMode" };
/** The engine's own that are no look: its events, its data, its body and its scene. */
export const OTHERS: ReadonlySet<string> = new Set(["on", "once", "off", "emit", "addListener", "removeListener", "removeAllListeners", "setData", "getData", "incData", "toggleData", "data", "body", "scene", "destroy", "active", "x", "y", "z", "w", "rotation", "angle", "scale", "scaleX", "scaleY",
    "setInteractive", "setImmovable", ...PLACES]);

/** What an Arcade sprite's own methods do with its body. */
const BODIES = /^(?:setVelocity[XY]?|disableBody|enableBody|setCollideWorldBounds)$/;
/** How large it's shown, which the match has no word for where there is a body. */
const SCALES = /^(?:setScale|scale[XY]?)$/;

/** Whether `name`, one of the engine's own, is no look of `plan`'s. */
export const isOther = (name: string, plan: Plan): boolean => OTHERS.has(name) && !(plan.body && SCALES.test(name)) || !!plan.body && BODIES.test(name);

/** What a line on lines of their own is written with between them: `; ` where its whole function is on one line. */
export function between(own: Edits, at: ts.Node): string {
    const block = ts.findAncestor(at, ts.isBlock), start = own.text.lastIndexOf("\n", at.getStart() - 1) + 1;
    return block && block.getStart() >= start ? "; " : `${own.semicolon ? ";" : ""}${own.newline}${own.indentOf(at.getStart())}`;
}

/** Whether `e` only reads and works out, so nothing it calls can move the thing: the project's own functions could. */
export function isPure(checker: ts.TypeChecker, e: ts.Node): boolean {
    if (ts.isFunctionLike(e) || ts.isNewExpression(e) && !isBuiltIn(checker, e) || ts.isAwaitExpression(e) || ts.isYieldExpression(e)) return false;
    if (ts.isBinaryExpression(e) && isSet(e.operatorToken.kind)) return false;
    if ((ts.isPrefixUnaryExpression(e) || ts.isPostfixUnaryExpression(e)) && (e.operator === A.PlusPlusToken || e.operator === A.MinusMinusToken)) return false;
    if (ts.isCallExpression(e) && !isBuiltIn(checker, e)) return false;
    return !ts.forEachChild(e, c => !isPure(checker, c));
}

/** Whether what `e` calls is declared by a library and not by the project. */
function isBuiltIn(checker: ts.TypeChecker, e: ts.CallExpression | ts.NewExpression): boolean {
    const made = checker.getResolvedSignature(e)?.declaration;
    return !!made && made.getSourceFile().isDeclarationFile;
}

/** `text` where more is multiplied with it. */
export const factor = (e: ts.Expression, text: string): string => ts.isBinaryExpression(e) || ts.isConditionalExpression(e) || ts.isArrowFunction(e) ? `(${text})` : text;
/** ...and where it's taken away. */
export const term = (e: ts.Expression, text: string): string => ts.isBinaryExpression(e) && ![A.AsteriskToken, A.SlashToken, A.PercentToken].includes(e.operatorToken.kind) || ts.isConditionalExpression(e) || ts.isArrowFunction(e) ? `(${text})` : text;

/** Whether `e` can be written twice: `this`, `this.target`, `bullets[i]`. */
export function isPath(e: ts.Expression): boolean {
    e = bare(e);
    return e.kind === A.ThisKeyword || ts.isIdentifier(e) || ts.isPropertyAccessExpression(e) && !e.questionDotToken && isPath(e.expression)
        || ts.isElementAccessExpression(e) && !e.questionDotToken && isPath(e.expression) && (isPath(e.argumentExpression) || ts.isLiteralExpression(e.argumentExpression));
}

/** A line that only says where the thing is, by one number of it. */
interface Move {
    readonly on: string;
    readonly of: "x" | "y";
    readonly op: ts.SyntaxKind;
    readonly by: ts.Expression;
}

export class Lines {
    /** What a method that draws is handed of its own object, by where it reads that: `health` for `this.health`. */
    readonly handing = new Map<ts.Node, string>();
    /** Lines of a constructor whose look has gone to the sprite's function: `this.setScale(2)` of `this.setScale(2).setTint(red)`. */
    readonly lookless = new Set<ts.Node>();
    /** What is called on a sprite where there may be none: `this.sprite?.setTint(red);`. */
    private readonly soft = new Set<ts.Node>();

    constructor(private readonly checker: ts.TypeChecker, private readonly plans: ReadonlyMap<ts.Node, Plan>, private readonly gone: ReadonlyMap<ts.Symbol, Gone>, private readonly editsOf: (file: ts.SourceFile) => Edits,
        /** A line that the match needs none of: `super.preUpdate(time, delta);`. */
        private readonly isDropped: (s: ts.Statement) => boolean,
        /** What the developer has to do at a line, in the porter's words. */
        private readonly say: (at: ts.Node, message: string, isDrawn?: boolean) => void,
        private readonly bodies: () => Bodies) {}

    /** The plan of what `e` is, where that is one of the classes that are split. */
    planOf(e: ts.Node): Plan | undefined {
        // (`this.setOrigin(0.5)` gives the engine's own object back, which is the sprite now)
        const from = ts.isExpression(e) ? bare(e) : e, on = ts.isCallExpression(from) ? bare(from.expression) : null;
        if (on && ts.isPropertyAccessExpression(on) && this.isEngines(on) && (this.planOf(on.expression) || this.isChained(on.expression))) return undefined;
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(e)), made = type.getSymbol()?.valueDeclaration;
        return made && this.plans.get(made);
    }

    /** The plan of the thing of which `e` is what an engine's own method gives back. */
    private isChained(e: ts.Expression): Plan | undefined {
        for (let at = bare(e); ts.isCallExpression(at);) {
            const on = bare(at.expression);
            if (!ts.isPropertyAccessExpression(on) || !this.isEngines(on)) return undefined;
            const plan = this.planOf(on.expression);
            if (plan) return plan;
            at = bare(on.expression);
        }
        return undefined;
    }

    /** The plan of the thing that `on.name`, an engine's own, is asked of: `setVisible` of `this.setActive(false).setVisible(false)`. */
    asked(on: ts.PropertyAccessExpression): Plan | undefined {
        return this.isEngines(on) ? this.planOf(on.expression) ?? this.isChained(on.expression) : undefined;
    }

    /** Whether `name`, a method of the engine's, sets what the match has of such a thing. */
    isPlaces(name: string, plan: Plan): boolean {
        return PLACES.has(name) && !(plan.body && SCALES.test(name)) || name === "setVisible" && plan.needs.has("visible") || !!plan.body && BODIES.test(name);
    }

    /** Whether `of.name` is the engine's, or the project's word for one of its own: `body: Phaser.Physics.Arcade.Body;`. */
    isEngines(of: ts.PropertyAccessExpression): boolean {
        const made = memberDeclaration(this.checker, of);
        return !made || made.getSourceFile().isDeclarationFile || ts.isPropertyDeclaration(made) && !made.initializer && of.name.text === "body";
    }

    /** What the line asks of a split class's own engine part: where it starts, `this.anims` of `this.anims.play("run")`. Null where it isn't one. */
    start(e: ts.Expression): ts.PropertyAccessExpression | null {
        for (let at = bare(e); ;) {
            if (ts.isCallExpression(at)) at = bare(at.expression);
            else if (ts.isPropertyAccessExpression(at)) {
                if (this.planOf(at.expression)) return this.isEngines(at) || this.sceneOf(at) ? at : null;
                at = bare(at.expression);
            } else if (ts.isElementAccessExpression(at)) at = bare(at.expression);
            else return null;
        }
    }

    /** `n` as it's written once its class is split. */
    text(n: ts.Node, into: Into | null = null): string {
        return this.editsOf(n.getSourceFile()).written(n.getStart(), n.end, () => this.visit(n, into));
    }

    visit(n: ts.Node, into: Into | null = null): void {
        const own = this.editsOf(n.getSourceFile());
        if (ts.isTypeNode(n) || ts.isHeritageClause(n)) return;
        if (ts.isBlock(n) || ts.isCaseOrDefaultClause(n)) {
            if (ts.isCaseClause(n)) this.visit(n.expression, into);
            this.list(n.statements, into);
        } else if (ts.isExpressionStatement(n)) {
            const made = this.made(n.expression, into);
            if (!made) this.visit(n.expression, into);
            else if (ts.isBlock(n.parent) || ts.isCaseOrDefaultClause(n.parent) || ts.isSourceFile(n.parent) || made.length === 1) own.put(n.expression.getStart(), n.expression.end, this.joined(made, n, own));
            else own.put(n.getStart(), n.end, `{ ${made.join("; ")}; }`);
        } else if (ts.isArrowFunction(n) && !ts.isBlock(n.body)) {
            n.parameters.forEach(p => this.visit(p, into));
            const made = this.made(n.body, into);
            if (made) own.put(n.body.getStart(), n.body.end, made.length === 1 ? made[0]! : `{ ${made.join("; ")}; }`);
            else this.visit(n.body, into);
        } else if (ts.isPropertyAccessExpression(n)) this.access(n, into);
        else if ((!into || into.isMatchs) && ts.isCallExpression(n) && this.maths(n)) return;
        else if (ts.isCallExpression(n) && this.bodies().skips.has(n)) { // .setImmovable(true), which its entity says
            const from = (bare(n.expression) as ts.PropertyAccessExpression).expression;
            this.visit(from, into);
            own.put(from.end, n.end, "");
        } else if (ts.isCallExpression(n) && this.bodies().call(n, into)) return;
        else if (ts.isNewExpression(n) || ts.isCallExpression(n) && n.expression.kind === A.SuperKeyword) this.handed(n, into);
        else if (n.kind === A.ThisKeyword || ts.isIdentifier(n)) this.named(n as ts.Expression, into);
        else if (ts.isShorthandPropertyAssignment(n)) {
            const symbol = this.checker.getShorthandAssignmentValueSymbol(n), text = symbol && this.goneText(symbol, into);
            if (text) own.put(n.end, n.end, `: ${text}`);
        } else ts.forEachChild(n, c => this.visit(c, into));
    }

    /** `statements`, two that say where the thing is as one: `this.x += a; this.y += b;`. */
    list(statements: readonly ts.Statement[], into: Into | null = null): void {
        for (let i = 0; i < statements.length; i++) {
            const one = statements[i]!, next = statements[i + 1], own = this.editsOf(one.getSourceFile()), both = next && (this.both(one, next, into) ?? this.bodies().both(one, next, into));
            if (this.isDropped(one)) own.cut(one);
            else if (both) own.put(one.getStart(), (next as ts.ExpressionStatement).expression.end, both), i++;
            else this.visit(one, into);
        }
    }

    /** What each of `made` is, on lines of their own. */
    private joined(made: readonly string[], at: ts.Node, own: Edits): string {
        return made.join(between(own, at));
    }

    private both(one: ts.Statement, next: ts.Statement, into: Into | null): string | null {
        const [a, b] = [one, next].map(s => ts.isExpressionStatement(s) ? this.move(s.expression, into) : null);
        // (What is said between the two stays where it is)
        if (!a || !b || a.on !== b.on || a.of === b.of || a.op !== b.op || /\/[/*]/.test(one.getSourceFile().text.slice(one.end, next.getStart()))) return null;
        if (!isPure(this.checker, a.by) || !isPure(this.checker, b.by) || this.reads(b.by)) return null;
        const [x, y] = a.of === "x" ? [a, b] : [b, a], to = `new ${this.use(one, "Vec3")}(${this.text(x.by, into)}, ${this.text(y.by, into)}, 0)`;
        return a.op === A.EqualsToken ? `${a.on}.position = ${to}` : a.op === A.PlusEqualsToken || a.op === A.MinusEqualsToken ? `${a.on}.position = ${a.on}.position.${a.op === A.PlusEqualsToken ? "add" : "sub"}(${to})` : null;
    }

    /** Whether `e` reads where one of these is. */
    private reads(e: ts.Node): boolean {
        return ts.isPropertyAccessExpression(e) && /^(?:x|y)$/.test(e.name.text) && !!this.planOf(e.expression) || !!ts.forEachChild(e, c => this.reads(c));
    }

    private use(at: ts.Node, name: string): string {
        return this.editsOf(at.getSourceFile()).use(name);
    }

    /** `this.x += v`, `this.setY(v)`. */
    private move(e: ts.Expression, into: Into | null): Move | null {
        e = bare(e);
        if (ts.isBinaryExpression(e) && isSet(e.operatorToken.kind)) {
            const to = bare(e.left);
            return ts.isPropertyAccessExpression(to) && (to.name.text === "x" || to.name.text === "y") && this.planOf(to.expression) && this.isEngines(to) && isPath(to.expression)
                ? { on: this.on(to.expression, into), of: to.name.text, op: e.operatorToken.kind, by: e.right } : null;
        }
        const to = ts.isCallExpression(e) ? bare(e.expression) : null;
        return to && ts.isPropertyAccessExpression(to) && /^set[XY]$/.test(to.name.text) && this.planOf(to.expression) && this.isEngines(to) && isPath(to.expression) && (e as ts.CallExpression).arguments.length === 1
            ? { on: this.on(to.expression, into), of: to.name.text === "setX" ? "x" : "y", op: A.EqualsToken, by: (e as ts.CallExpression).arguments[0]! } : null;
    }

    /** What the object `e` is called. */
    private on(e: ts.Expression, into: Into | null): string {
        return into && bare(e).kind === A.ThisKeyword ? into.self : this.text(e, into);
    }

    /** The sprite of the object `e`, where there may be none. */
    private spriteOf(e: ts.Expression, plan: Plan, into: Into | null): string {
        return into && bare(e).kind === A.ThisKeyword ? into.sprite : `${this.on(e, into)}.${plan.sprite}?`;
    }

    /** What stands for the line `e`, each a statement. Null where it stays one, and only what it names changes. */
    private made(e: ts.Expression, into: Into | null): string[] | null {
        e = bare(e);
        const own = this.bodies().line(e, into);
        if (own) return own;
        if (ts.isBinaryExpression(e) && e.operatorToken.kind === A.CommaToken) { // this.x++, this.y--
            const both = [e.left, e.right].map(one => this.made(one, into));
            return both.some(Boolean) ? both.flatMap((one, i) => one ?? [this.text([e.left, e.right][i]!, into)]) : null;
        }
        if ((ts.isPrefixUnaryExpression(e) || ts.isPostfixUnaryExpression(e)) && (e.operator === A.PlusPlusToken || e.operator === A.MinusMinusToken)) {
            const to = bare(e.operand as ts.Expression), plan = ts.isPropertyAccessExpression(to) ? this.planOf(to.expression) : undefined;
            return plan && this.isEngines(to as ts.PropertyAccessExpression) ? this.set(to as ts.PropertyAccessExpression, plan, e.operator === A.PlusPlusToken ? A.PlusEqualsToken : A.MinusEqualsToken, null, into) : null;
        }
        if (ts.isBinaryExpression(e) && isSet(e.operatorToken.kind)) {
            const to = bare(e.left), plan = ts.isPropertyAccessExpression(to) ? this.planOf(to.expression) : undefined;
            return plan && this.isEngines(to as ts.PropertyAccessExpression) ? this.set(to as ts.PropertyAccessExpression, plan, e.operatorToken.kind, e.right, into) : null;
        }
        return ts.isCallExpression(e) ? this.called(e, into) : null;
    }

    /** `on.name op by`, of what the engine has. `by`: null for 1. */
    private set(to: ts.PropertyAccessExpression, plan: Plan, op: ts.SyntaxKind, by: ts.Expression | null, into: Into | null): string[] | null {
        const { text: name } = to.name;
        if (!isPath(to.expression)) return null;
        if (op === A.EqualsToken && Object.hasOwn(SETTERS, name) && by && !(name === "visible" && plan.needs.has("visible"))) return [`${this.spriteOf(to.expression, plan, into)}.${SETTERS[name]}(${this.text(by, into)})`];
        if (plan.body && SCALES.test(name)) return op === A.EqualsToken && name === "scale" && by ? [`${this.spriteOf(to.expression, plan, into)}.setScale(${this.text(by, into)})`] : null;
        const is = this.place(name, this.on(to.expression, into), plan, op, by, into, to);
        return is === null ? null : [is];
    }

    /** Where the thing is, its turn, its size or whether it goes on, once `name` has another value. */
    private place(name: string, on: string, plan: Plan, op: ts.SyntaxKind, by: ts.Expression | null, into: Into | null, at: ts.Node): string | null {
        // (`this.setAngle(this.angle + 1)` is `this.angle += 1`)
        if (name === "angle" && op === A.EqualsToken && by) {
            const all = bare(by), sum = ts.isBinaryExpression(all) && (all.operatorToken.kind === A.PlusToken || all.operatorToken.kind === A.MinusToken) ? all : null, left = sum && bare(sum.left);
            if (left && ts.isPropertyAccessExpression(left) && left.name.text === "angle" && this.planOf(left.expression) && this.on(left.expression, into) === on) return this.place(name, on, plan, sum!.operatorToken.kind === A.PlusToken ? A.PlusEqualsToken : A.MinusEqualsToken, sum!.right, into, at);
        }
        const v = by ? this.text(by, into) : "1", times = by ? factor(by, v) : v, plus = by ? term(by, v) : v, sign = { [A.PlusEqualsToken]: "+", [A.MinusEqualsToken]: "-", [A.AsteriskEqualsToken]: "*", [A.SlashEqualsToken]: "/" }[op as number];
        if (op !== A.EqualsToken && !sign) return null;
        const pure = !by || isPure(this.checker, by), after = (was: string, more: string) => !sign ? more : sign === "+" ? `${was} + ${more}` : sign === "-" ? `${was} - ${plus}` : `${was} ${sign} ${times}`;
        const vec = (x: string, y: string, z: string) => `new ${this.use(at, "Vec3")}(${x}, ${y}, ${z})`;
        switch (name) {
            case "x": case "y": {
                const isX = name === "x", place = `${on}.position`;
                if (pure && (sign === "+" || sign === "-")) return `${place} = ${place}.${sign === "+" ? "add" : "sub"}(${isX ? vec(v, "0", "0") : vec("0", v, "0")})`;
                if (isX) return `${place} = ${vec(after(`${place}.x`, v), `${place}.y`, "0")}`;
                // (What it calls may move the thing along: that is worked out first, as it was)
                return !pure ? sign ? null : `${place} = ${vec("0", v, "0")}.add(${vec(`${place}.x`, "0", "0")})` : `${place} = ${vec(`${place}.x`, after(`${place}.y`, v), "0")}`;
            }
            case "rotation": return this.turned(plan, on, sign ?? "", v, after(`${on}.${plan.turn}`, v));
            case "angle": {
                const radians = `${times === "1" ? "" : `${times} * `}Math.PI / 180`;
                return sign && sign !== "+" && sign !== "-" ? null : this.turned(plan, on, sign ?? "", radians, `${sign ? `${on}.${plan.turn} ${sign} ` : ""}${radians}`);
            }
            case "scale":
                return !sign && v === "1" ? `${on}.localScale = ${this.use(at, "Vec3")}.one` : `${on}.localScale = ${this.use(at, "Vec3")}.one.scale(${after(`${on}.localScale.x`, v)})`;
            case "scaleX": return `${on}.localScale = ${vec(after(`${on}.localScale.x`, v), `${on}.localScale.y`, "1")}`;
            case "scaleY": return pure ? `${on}.localScale = ${vec(`${on}.localScale.x`, after(`${on}.localScale.y`, v), "1")}` : null;
            case "active":
                plan.needs.add("active");
                return sign ? null : `${on}.${plan.active} = ${v}`;
            case "visible": return sign ? null : `${on}.${plan.visible} = ${v}`;
            default: return null;
        }
    }

    /** `on` with another turn: `by` more of it, or `all`. Only the picture of what has a body turns, so that's a number alone where no line needs it within half a turn. */
    private turned(plan: Plan, on: string, sign: string, by: string, all: string): string {
        plan.needs.add("turn");
        return plan.body && !plan.needs.has("half") ? `${on}.${plan.turn} ${sign}= ${by}` : `${on}.${plan.turnTo}(${all})`;
    }

    /** Each method that `e` calls one after the other, the first first. */
    private links(e: ts.Expression): readonly { readonly name: string; readonly call: ts.CallExpression }[] {
        const links: { readonly name: string; readonly call: ts.CallExpression }[] = [];
        for (let at = e; ;) {
            at = bare(at);
            const on = ts.isCallExpression(at) ? bare(at.expression) : null;
            if (!on || !ts.isPropertyAccessExpression(on)) return links;
            if (!this.bodies().skips.has(at)) links.unshift({ name: on.name.text, call: at as ts.CallExpression });
            at = on.expression;
        }
    }

    /** `e` without what its class's entity says of it: `this` of `this.setImmovable(true)`. */
    private unskipped(e: ts.Expression): ts.Expression {
        for (let at = bare(e); ; at = bare((bare(at.expression) as ts.PropertyAccessExpression).expression)) if (!ts.isCallExpression(at) || !this.bodies().skips.has(at)) return at;
    }

    /** The calls of `e` that say how it looks, where others of it say where it is: `setTint(red)` of `this.setScale(2).setTint(red)`. */
    looksOf(e: ts.Expression): readonly ts.CallExpression[] {
        const links = this.links(e), first = links[0] && bare(links[0].call.expression) as ts.PropertyAccessExpression, of = first && this.unskipped(first.expression), plan = of?.kind === A.ThisKeyword && this.planOf(of);
        if (!plan || !links.some(l => this.isPlaces(l.name, plan)) || !links.every(l => this.isPlaces(l.name, plan) || !isOther(l.name, plan))) return [];
        return links.filter(l => !this.isPlaces(l.name, plan)).map(l => l.call);
    }

    /** ...as a line of the sprite's function. */
    looks(calls: readonly ts.CallExpression[], into: Into): string {
        return `${into.sprite}${calls.map(c => `.${(bare(c.expression) as ts.PropertyAccessExpression).name.text}(${c.arguments.map(a => this.text(a, into)).join(", ")})`).join("")}`;
    }

    /** `this.setPosition(1, 2).setTint(red)`: where it is by itself, and its look by itself. */
    private called(e: ts.CallExpression, into: Into | null): string[] | null {
        const links = this.links(e);
        const first = links[0] && bare(links[0].call.expression) as ts.PropertyAccessExpression, of = first && this.unskipped(first.expression), plan = of && this.planOf(of);
        if (!plan || !this.isEngines(first!)) {
            const start = this.start(e);
            if (start) this.soft.add(start);
            return null;
        }
        if (links.length === 1 && links[0]!.name === "destroy") return [`${this.on(of!, into)}.destroy()`]; // (Simulated has its own)
        if (!links.some(l => this.isPlaces(l.name, plan))) {
            this.soft.add(first!);
            return null;
        }
        if (!isPath(of!)) return null;
        const all: string[] = [], on = this.on(of!, into), args = (call: ts.CallExpression) => call.arguments.map(a => this.text(a, into)).join(", ");
        let look = "";
        for (const { name, call } of links) {
            if (!this.isPlaces(name, plan)) {
                if (this.lookless.has(e)) continue;
                look = `${look || this.spriteOf(of!, plan, into)}.${name}(${args(call)})`;
                continue;
            }
            if (look) all.push(look), look = "";
            const made = BODIES.test(name) ? this.bodied(name, call, of!, plan, into) : this.placed(name, call, on, plan, into);
            if (!made) return null;
            all.push(...typeof made === "string" ? [made] : made);
        }
        return look ? [...all, look] : all;
    }

    /** What an Arcade sprite's own `name` does with its body: `this.setVelocity(1, 2)`, `this.disableBody(true, true)`. */
    private bodied(name: string, call: ts.CallExpression, on: ts.Expression, plan: Plan, into: Into | null): string[] | null {
        if (on.kind !== A.ThisKeyword) {
            this.say(call, `Only ${plan.line.top.name}'s own code has its body. Do this in ${plan.line.top.name}'s ${plan.line.ticks[0]?.name.getText() ?? "update"}.`);
            return null;
        }
        if (name !== "disableBody" && name !== "enableBody") return this.bodies().does(call, name, into);
        const isOn = name === "enableBody", [first, second, ...rest] = call.arguments, yes = (e: ts.Expression | undefined) => e?.kind === A.TrueKeyword, [goes, shows] = isOn ? rest.slice(1) : [first, second];
        if (yes(goes)) plan.needs.add("active");
        return [...isOn && yes(first) && second && rest[0] ? [`this.position = new ${this.use(call, "Vec3")}(${this.text(second, into)}, ${this.text(rest[0], into)}, 0)`, ...this.bodies().does(call, "stop", into)!] : [],
            ...this.bodies().does(call, isOn ? "on" : "off", into)!, ...yes(goes) ? [`this.${plan.active} = ${isOn}`] : [], ...yes(shows) ? [`this.${plan.visible} = ${isOn}`] : []];
    }

    private placed(name: string, call: ts.CallExpression, on: string, plan: Plan, into: Into | null): string | null {
        const given = call.arguments, [a, b] = given, vec = this.use(call, "Vec3");
        if (given.some(ts.isSpreadElement)) return null;
        if (name === "setPosition") return !a ? `${on}.position = ${vec}.zero` : b || isPure(this.checker, a) ? `${on}.position = new ${vec}(${this.text(a, into)}, ${this.text(b ?? a, into)}, 0)` : null;
        if (name === "setScale") return b ? `${on}.localScale = new ${vec}(${this.text(a!, into)}, ${this.text(b, into)}, 1)` : a ? this.place("scale", on, plan, A.EqualsToken, a, into, a) : `${on}.localScale = ${vec}.one`;
        const of = { setX: "x", setY: "y", setRotation: "rotation", setAngle: "angle", setActive: "active", setVisible: "visible" }[name]!;
        if (a) return this.place(of, on, plan, A.EqualsToken, a, into, a);
        if (of !== "rotation" && of !== "angle") return null;
        return this.turned(plan, on, "", "0", "0");
    }

    /** `of.name` where it's read, or where a line that stays starts. */
    private access(e: ts.PropertyAccessExpression, into: Into | null): void {
        const own = this.editsOf(e.getSourceFile()), { name } = e, symbol = this.checker.getSymbolAtLocation(name), kept = this.handing.get(e) ?? into?.kept.get(e.getText());
        if (kept) return own.put(e.getStart(), e.end, kept);
        if (this.bodies().read(e, into)) return;
        if (!into || into.isMatchs) this.asks(e);
        const gone = symbol && !this.planOf(e.expression) && this.goneText(symbol, into);
        if (gone) return own.put(e.getStart(), e.end, gone);
        // this.scene.time.now, how long the game runs in milliseconds
        if ((!into || into.isMatchs) && name.text === "now" && ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "time" && this.sceneOf(e.expression.expression)) return own.put(e.getStart(), e.end, this.within(e, `${own.use("Match")}.time * 1000`));
        const of = this.unskipped(e.expression), plan = this.planOf(of), isThis = of.kind === A.ThisKeyword;
        const isAlias = !!plan && !!symbol && this.gone.has(symbol);
        if (!plan || !isAlias && !this.isEngines(e)) {
            if (into && isThis) own.put(e.expression.getStart(), e.expression.end, into.self);
            else this.visit(e.expression, into);
            return;
        }
        const write = (by: string) => {
            own.put(name.getStart(), name.end, by);
            if (into && isThis) own.put(e.expression.getStart(), e.expression.end, into.self);
            else this.visit(e.expression, into);
        };
        const degrees = () => {
            const isIn = this.within(e, "") !== "";
            if (isIn) own.put(e.getStart(), e.getStart(), "(");
            write(`${plan.turn} * 180 / Math.PI${isIn ? ")" : ""}`);
        };
        switch (isAlias ? "scene" : name.text) {
            case "x": case "y": return write(`position.${name.text}`);
            case "scale": case "scaleX": case "scaleY":
                if (!plan.body) return write(`localScale.${name.text === "scaleY" ? "y" : "x"}`);
                break;
            case "destroy": return write("destroy");
            case "rotation": case "angle":
                plan.needs.add("turn");
                return name.text === "rotation" ? write(plan.turn) : degrees();
            case "active":
                plan.needs.add("active");
                return write(plan.active);
            case "visible":
                if (plan.needs.has("visible")) return write(plan.visible);
                break;
            case "scene": if (into && isThis) return own.put(e.getStart(), e.end, into.scene);
        }
        const is = isAlias ? "scene" : name.text;
        if (!into || !isThis) return write(`${plan.sprite}${this.soft.has(e) ? "?" : "!"}.${is}`);
        own.put(name.getStart(), name.end, is);
        own.put(e.expression.getStart(), e.expression.end, into.sprite);
    }

    /** Whether the line with `e`, an angle, needs it within half a turn: it does more than to set one by it, or to ask for its sine or the like, which are the same a whole turn further. */
    isHalf(e: ts.PropertyAccessExpression): boolean {
        const isTurn = (n: ts.Expression) => ts.isPropertyAccessExpression(n) && /^(?:rotation|angle|setRotation|setAngle)$/.test(n.name.text) && !!this.asked(n);
        for (let n: ts.Node = e, call = false; ts.isExpression(n.parent); n = n.parent) {
            const by = n.parent;
            if (ts.isBinaryExpression(by) && isSet(by.operatorToken.kind) && isTurn(bare(by.left)) || (ts.isPrefixUnaryExpression(by) || ts.isPostfixUnaryExpression(by)) && /^(?:\+\+|--)$/.test(ts.tokenToString(by.operator)!)) return false;
            if (!ts.isCallExpression(by)) continue;
            if (isTurn(bare(by.expression)) || !call && /^Math\.(?:sin|cos|tan)$|\bvelocityFrom(?:Rotation|Angle)$/.test(by.expression.getText())) return false;
            call = true;
        }
        return true;
    }

    /** What only this machine has of what `e` asks for, each with what to do instead. */
    private asks(e: ts.PropertyAccessExpression): void {
        const on = bare(e.expression), { text: name } = e.name, isSize = name === "width" || name === "height", plan = this.planOf(on);
        if (plan && this.isEngines(e) && (isSize || name === "displayWidth" || name === "displayHeight")) return this.say(e, `The match doesn't know how large the picture is. Write its ${name.replace("display", "").toLowerCase()} as a number.`, true);
        if (isSize) {
            // this.scene.sys.canvas.width, this.scene.scale.height, this.scene.cameras.main.width
            let of: ts.Expression = on, text = "";
            while (ts.isPropertyAccessExpression(of) && !this.sceneOf(of)) text = `${of.name.text}.${text}`, of = bare(of.expression);
            if (/^(?:(?:sys\.)?(?:game\.)?(?:canvas|scale|config|scale\.gameSize)|cameras\.main)\.$/.test(text) && this.sceneOf(of)) this.say(e, `The canvas has another size on each machine. Write its ${name} as a number.`, true);
            return;
        }
        if (ts.isPropertyAccessExpression(on) && on.name.text === "time" && /^(?:addEvent|delayedCall)$/.test(name) && this.sceneOf(on.expression)) this.say(e.parent, `A timer of the scene runs on this machine alone. Count the time down in ${this.tickAt(e)}.`);
        if (name === "registry" && this.sceneOf(on)) this.say(e.parent, "The scene's registry is this machine's. Keep the number in a field of the match.");
    }

    /** The tick of the class that `n` is in, by its name. */
    tickAt(n: ts.Node): string {
        const cls = ts.findAncestor(n, ts.isClassDeclaration), plan = cls && this.plans.get(cls);
        return plan?.line.ticks[0]?.name.getText() ?? "update";
    }

    /** ...in a function of the file's own, which is no class's: only its numbers by chance are the match's. */
    chances(n: ts.Node): void {
        if (!ts.isCallExpression(n) || !this.maths(n)) ts.forEachChild(n, c => this.chances(c));
    }

    /** Phaser's own numbers by chance, which are another on each machine, as the match's: `Phaser.Math.Between(1, 6)`. */
    private maths(e: ts.CallExpression): boolean {
        const [, chance, name] = /^Phaser\s*\.\s*Math\s*\.\s*(RND\s*\.\s*)?(\w+)$/.exec(e.expression.getText()) ?? [], [a, b] = e.arguments, own = this.editsOf(e.getSourceFile());
        if (!name || !chance && !/^(?:Float)?Between$/.test(name) || !isBuiltIn(this.checker, e)) return false;
        const isWhole = /^(?:Between|between|integerInRange)$/.test(name), isKnown = name === "frac" ? !e.arguments.length : (isWhole || /^(?:FloatBetween|realInRange)$/.test(name)) && e.arguments.length === 2 && isPure(this.checker, a!);
        if (!isKnown) {
            this.say(e, "Phaser's random numbers differ on each machine. Use Math.random().");
            return false;
        }
        if (name === "frac") own.put(e.getStart(), e.end, "Math.random()");
        else {
            const from = this.text(a!), to = this.text(b!), low = term(a!, from), numbers = [a!, b!].map(x => ts.isNumericLiteral(x) ? Number(x.text) : ts.isPrefixUnaryExpression(x) && x.operator === A.MinusToken && ts.isNumericLiteral(x.operand) ? -Number(x.operand.text) : NaN), more = isWhole ? 1 : 0;
            // (From a whole number on, what is taken away and the one more are one number: `(this.width - 99)` from 100 on)
            const size = numbers[1]! - numbers[0]! + more, less = Number.isInteger(numbers[0]) ? numbers[0]! - more : null, top = ts.isBinaryExpression(b!) && ![A.PlusToken, A.MinusToken, A.AsteriskToken, A.SlashToken, A.PercentToken].includes(b!.operatorToken.kind) || ts.isConditionalExpression(b!) ? `(${to})` : to;
            const by = Number.isInteger(size) ? `${size}` : less === 0 ? factor(b!, to) : less !== null ? `(${top} ${less > 0 ? "-" : "+"} ${Math.abs(less)})` : `(${top} - ${low}${isWhole ? " + 1" : ""})`, is = `Math.random() * ${by}${from === "0" ? "" : numbers[0]! < 0 ? ` - ${-numbers[0]!}` : ` + ${from}`}`;
            own.put(e.getStart(), e.end, isWhole ? `Math.floor(${is})` : from === "0" ? this.within(e, is) : ts.isBinaryExpression(e.parent) || ts.isPrefixUnaryExpression(e.parent) ? `(${is})` : is);
        }
        return true;
    }

    /** Whether `e` is the scene of a class that is split: `this.scene`, or what its constructor was handed. */
    sceneOf(e: ts.Expression): boolean {
        e = bare(e);
        const symbol = this.checker.getSymbolAtLocation(ts.isPropertyAccessExpression(e) ? e.name : e);
        return !!symbol && this.gone.get(symbol)?.isScene === true || ts.isPropertyAccessExpression(e) && e.name.text === "scene" && !!this.planOf(e.expression) && this.isEngines(e);
    }

    /** What stands for a parameter that goes, or for what a parameter had of it. */
    private goneText(symbol: ts.Symbol, into: Into | null): string | null {
        const gone = this.gone.get(symbol);
        return !gone ? null : !gone.isScene ? "undefined" : into ? into.scene : `this.${gone.plan.sprite}!.scene`;
    }

    /** `text`, a product, in what asks for it in brackets. */
    private within(e: ts.Expression, text: string): string {
        const by = e.parent;
        return ts.isBinaryExpression(by) && [A.AsteriskToken, A.SlashToken, A.PercentToken, A.AsteriskAsteriskToken].includes(by.operatorToken.kind) || ts.isPrefixUnaryExpression(by) || ts.isPropertyAccessExpression(by) ? `(${text})` : text;
    }

    /** `this` or a name by itself: the sprite where an engine asks for its own object, and the place where it asks for two numbers. */
    private named(e: ts.Expression, into: Into | null): void {
        const own = this.editsOf(e.getSourceFile()), symbol = ts.isIdentifier(e) ? this.checker.getSymbolAtLocation(e) : undefined, kept = ts.isIdentifier(e) ? into?.kept.get(e.text) : undefined;
        const by = e.parent, isValue = (ts.isCallExpression(by) || ts.isNewExpression(by)) && !!by.arguments?.includes(e) || ts.isPropertyAssignment(by) && by.initializer === e || ts.isArrayLiteralExpression(by)
            || ts.isBinaryExpression(by) && by.right === e || ts.isVariableDeclaration(by) && by.initializer === e || ts.isReturnStatement(by);
        if (kept) return own.put(e.getStart(), e.end, kept);
        if (ts.isIdentifier(e) && this.bodies().read(e, into)) return;
        if (symbol && !(ts.isPropertyAccessExpression(by) && by.name === e) && !(ts.isBindingElement(by) || ts.isParameter(by) || ts.isPropertyAssignment(by) && by.name === e)) {
            const gone = this.goneText(symbol, into);
            if (gone) return own.put(e.getStart(), e.end, gone);
        }
        const plan = isValue ? this.planOf(e) : undefined, asked = plan && this.checker.getContextualType(e);
        const self = into && e.kind === A.ThisKeyword ? into.self : null;
        // const { x, y } = this;
        if (ts.isVariableDeclaration(by) && by.initializer === e && ts.isObjectBindingPattern(by.name) && plan && by.name.elements.length && by.name.elements.every(p => !p.dotDotDotToken && /^[xy]$/.test((p.propertyName ?? p.name).getText()))) return own.put(e.getStart(), e.end, `${self ?? e.getText()}.position`);
        const isTarget = ts.isPropertyAssignment(by) && by.name.getText() === "targets";
        if (asked && this.isPlace(asked)) own.put(e.getStart(), e.end, `${self ?? e.getText()}.position`);
        else if (plan && (isTarget || asked && this.isPages(asked))) own.put(e.getStart(), e.end, self ? into!.sprite : `${e.getText()}.${plan.sprite}${isTarget ? "" : "!"}`);
        else if (self) own.put(e.getStart(), e.end, self);
    }

    /** An engine's class, and not one of the project's. */
    private isPages(type: ts.Type): boolean {
        return this.checker.getNonNullableType(type).getSymbol()?.declarations?.some(d => ts.isClassDeclaration(d) && d.getSourceFile().isDeclarationFile) === true;
    }

    /** `{ x, y }`, whatever has them: what an engine measures between. */
    private isPlace(type: ts.Type): boolean {
        const is = this.checker.getNonNullableType(type), names = is.getProperties().map(p => p.name);
        return names.length > 0 && names.length < 5 && names.includes("x") && names.every(n => /^[xyzw]$/.test(n)) && is.getSymbol()?.declarations?.some(d => d.getSourceFile().isDeclarationFile) === true;
    }

    /** What makes one of the split classes hands it no scene: `new Bullet({ scene: this.scene, x: 1 })`. */
    private handed(e: ts.NewExpression | ts.CallExpression, into: Into | null): void {
        const own = this.editsOf(e.getSourceFile()), signature = this.checker.getResolvedSignature(e)?.declaration, given = e.arguments ?? ts.factory.createNodeArray<ts.Expression>();
        const made = signature && ts.isConstructorDeclaration(signature) ? signature : undefined, plan = made && this.plans.get(made.parent);
        if (made && !plan && made.getSourceFile().isDeclarationFile && this.isOurs(e)) { // (A class with no constructor of its own, made as Phaser makes one)
            own.without(given, given.map((_, i) => i === 0));
            given.slice(1).forEach(arg => this.visit(arg, into));
            return;
        }
        if (!plan) return ts.forEachChild(e, c => this.visit(c, into));
        const isGone = (node: ts.Node | undefined) => {
            const symbol = node && this.checker.getSymbolAtLocation(node);
            return !!symbol && this.gone.has(symbol);
        };
        const goes = given.map((_, i) => isGone(made!.parameters[i]?.name));
        own.without(given, goes);
        given.forEach((arg, i) => {
            if (goes[i]) return;
            const list = bare(arg), type = ts.isObjectLiteralExpression(list) ? this.checker.getContextualType(list) ?? this.checker.getTypeAtLocation(made!.parameters[i] ?? list) : undefined;
            if (!type || !ts.isObjectLiteralExpression(list)) return this.visit(arg, into);
            const out = list.properties.map(p => {
                const symbol = p.name && ts.isIdentifier(p.name) ? this.checker.getPropertyOfType(type, p.name.text) : undefined;
                return !!symbol && this.gone.has(symbol);
            });
            own.without(list.properties, out);
            list.properties.forEach((p, k) => {
                if (!out[k]) this.visit(p, into);
            });
        });
        if (ts.isNewExpression(e)) this.visit(e.expression, into);
    }

    /** Whether `e` makes one of the split classes, or calls the constructor of one. */
    private isOurs(e: ts.NewExpression | ts.CallExpression): boolean {
        return !!this.planOf(e) || ts.isCallExpression(e) && !!this.planOf(e.expression);
    }
}

