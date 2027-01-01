// How often a page calls a tick: each frame, or in a time of its own, as with `setInterval(() => snake.update(), 150)` and where a
// frame asks if long enough has gone by. The match calls it each tick, so one that reads no time would go many times as fast, and
// nothing would say so.

import ts from "@typescript/typescript6";
import type { Calls } from "./calls.js";
import { engineBase, number, type Units } from "./units.js";

/** Not each frame: every `ms`, or null where that isn't known. */
export interface Pace {
    readonly ms: number | null;
}

/** Undefined where nothing says so, and null for each frame. */
type Told = Pace | null | undefined;

const WAITS: ReadonlySet<string> = new Set(["setInterval", "setTimeout"]), EVENTS: ReadonlySet<string> = new Set(["addEventListener", "on", "once"]);
const FRAMES: ReadonlySet<string> = new Set(["requestAnimationFrame", "setAnimationLoop", "useFrame", "runRenderLoop"]);
/** The longest step between frames: 30 a second. */
const FRAME = 34;
/** What keeps how long it has been, by its name. */
const COUNTS = /last|prev|delta|elapsed|accum|^acc$|frames?$|counter|interval|delay|timer|waited/i;

export class Paces {
    constructor(private readonly checker: ts.TypeChecker, private readonly calls: Calls, private readonly units: Units) {}

    /** How often the page's `call` of a tick runs, where that isn't each frame. */
    of(call: ts.CallExpression): Pace | null {
        return this.up(call, new Set()) ?? null;
    }

    /** ...by what is around it, and by what calls the function it's in. */
    private up(from: ts.Node, seen: Set<ts.Node>): Told {
        for (let at = from, by = at.parent; by; at = by, by = at.parent) {
            const late = ts.isIfStatement(by) && at !== by.expression ? [by.expression]
                : ts.isBlock(by) ? by.statements.slice(0, by.statements.indexOf(at as ts.Statement)).flatMap(s => ts.isIfStatement(s) && leaves(s.thenStatement) ? [s.expression] : []) : [];
            for (const asked of late) {
                const waits = this.waits(asked);
                if (waits) return waits;
            }
            if (ts.isFunctionLike(by)) return this.function(by, seen);
        }
        return undefined;
    }

    private function(f: ts.SignatureDeclaration, seen: Set<ts.Node>): Told {
        if (seen.has(f)) return undefined;
        seen.add(f);
        // (Phaser calls a scene's update itself)
        if (ts.isMethodDeclaration(f) && ts.isClassLike(f.parent) && /^(?:update|preUpdate)$/.test(f.name.getText()) && engineBase(this.checker, f.parent)?.startsWith("Phaser.")) return null;
        const told = [...this.calls.handed(f).map(use => this.handed(use)), ...this.calls.of(f).map(call => this.up(call, seen))].filter(t => t !== undefined);
        return told.includes(null) ? null : told[0];
    }

    /** ...and the function that `use` hands over, `setInterval(game.update, 150)`. */
    given(use: ts.Node): Pace | null {
        return this.handed(use) ?? null;
    }

    /** What is called with the function that `use` names. */
    private handed(use: ts.Node): Told {
        const at = whole(use), by = at.parent;
        if (ts.isPropertyAssignment(by) && by.name.getText() === "callback") { // Phaser's { delay: 150, callback: () => ..., loop: true }
            const delay = by.parent.properties.find((p): p is ts.PropertyAssignment => ts.isPropertyAssignment(p) && p.name.getText() === "delay");
            return delay && this.every(delay.initializer);
        }
        if (!ts.isCallExpression(by) || !by.arguments.includes(at as ts.Expression)) return undefined;
        const name = (ts.isPropertyAccessExpression(by.expression) ? by.expression.name : by.expression).getText();
        if (FRAMES.has(name) || name === "add") return null; // (PixiJS's ticker.add)
        if (WAITS.has(name)) return by.arguments[1] ? this.every(by.arguments[1]) : null;
        return EVENTS.has(name) ? /update|tick|frame/i.test(by.arguments[0]!.getText()) ? null : { ms: null } : undefined;
    }

    private every(delay: ts.Expression): Told {
        const ms = this.number(delay);
        return ms !== null && ms <= FRAME ? null : { ms };
    }

    /** A number as written, `1000 / 8` too. */
    private number(e: ts.Expression): number | null {
        if (!ts.isBinaryExpression(e) || e.operatorToken.kind !== ts.SyntaxKind.SlashToken) return number(e, this.checker);
        const [a, b] = [number(e.left, this.checker), number(e.right, this.checker)];
        return a === null || !b ? null : a / b;
    }

    /** Whether `asked`, of an `if`, is whether long enough has gone by: `now - last < 150`, `frames % 8 === 0`. */
    private waits(asked: ts.Expression): Pace | null {
        if (ts.isParenthesizedExpression(asked)) return this.waits(asked.expression);
        if (ts.isPrefixUnaryExpression(asked)) return this.waits(asked.operand);
        if (!ts.isBinaryExpression(asked)) return null;
        const { left, right, operatorToken: { kind } } = asked;
        if (kind === ts.SyntaxKind.AmpersandAmpersandToken || kind === ts.SyntaxKind.BarBarToken) return this.waits(left) ?? this.waits(right);
        if (kind === ts.SyntaxKind.EqualsEqualsEqualsToken || kind === ts.SyntaxKind.EqualsEqualsToken || kind === ts.SyntaxKind.ExclamationEqualsEqualsToken) return isRest(left) ? { ms: null } : null;
        if (kind < ts.SyntaxKind.LessThanToken || kind > ts.SyntaxKind.GreaterThanEqualsToken) return null;
        for (const [time, most] of [[left, right], [right, left]] as const) {
            const is = this.units.is(time), n = this.number(most);
            if (is && is.in !== "frames") return { ms: n === null ? null : n * (is.in === "s" ? 1000 : 1) };
            if (counts(time)) return { ms: null };
        }
        return null;
    }
}

/** What is handed over where `use` names a function: itself, or `use.bind(this)`. */
function whole(use: ts.Node): ts.Node {
    let at = use;
    if (ts.isPropertyAccessExpression(at.parent) && at.parent.name.text === "bind" && ts.isCallExpression(at.parent.parent)) at = at.parent.parent;
    while (ts.isParenthesizedExpression(at.parent) || ts.isNonNullExpression(at.parent)) at = at.parent;
    return at;
}

/** Whether the page, or an engine, calls the function that `use` names: each frame, after a time, or when something happens. */
export function takes(use: ts.Node): boolean {
    const at = whole(use), by = at.parent;
    if (ts.isPropertyAssignment(by)) return by.name.getText() === "callback";
    if (!ts.isCallExpression(by) || !by.arguments.includes(at as ts.Expression)) return false;
    const on = by.expression, name = (ts.isPropertyAccessExpression(on) ? on.name : on).getText();
    return FRAMES.has(name) || WAITS.has(name) || EVENTS.has(name) || name === "add" && ts.isPropertyAccessExpression(on) && /ticker/i.test(on.expression.getText());
}

/** `++frames % 8`. */
function isRest(e: ts.Expression): boolean {
    while (ts.isParenthesizedExpression(e)) e = e.expression;
    return ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.PercentToken;
}

function counts(n: ts.Node): boolean {
    return ts.isIdentifier(n) && COUNTS.test(n.text) || !!ts.forEachChild(n, counts);
}

function leaves(s: ts.Statement): boolean {
    return ts.isReturnStatement(s) || ts.isContinueStatement(s) || ts.isBlock(s) && s.statements.some(leaves);
}
