// Nothing in a line is lost: a line can be written and a call inside it dropped, where its text was made and what was
// made of it left it out. So each expression that does something (a call, a `new` of the game's own, an assignment, `++`,
// an await) is held to account by itself. Its Purr carries a mark, which every line written is searched for and rid of
// (Out.line): an effect whose mark came out in none is lost, at its own line and column, unless what left it out said why
// (Code.because, Code.leftOut) or it is known to do nothing (Code.onlyAsks). Each front end does the same.

import ts from "@typescript/typescript6";
import { runsAsRead } from "./accessors.js";

/** A mark is an effect's number between these two: control characters, which Purr's text can't hold, so none of the game's has one here (purrText). */
const WITNESS = "\u0002", MARK_END = "\u0003", MARK = /\u0002(\d+)\u0003/g;

export function isAssignment(kind: ts.SyntaxKind): boolean {
    return kind >= ts.SyntaxKind.FirstAssignment && kind <= ts.SyntaxKind.LastAssignment;
}

export function skipOuter(node: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(node) || ts.isNonNullExpression(node)) node = node.expression;
    return node;
}

/** Whether a value is made of anything a call before it could have changed: a field, an element. */
export function readsState(node: ts.Node): boolean {
    return (ts.isPropertyAccessExpression(node) || ts.isElementAccessExpression(node)) && !(ts.isCallExpression(node.parent) && node.parent.expression === node)
        || !!ts.forEachChild(node, n => readsState(n) || undefined);
}

/** Whether something in it is asked with `?.`. */
export function holdsChain(node: ts.Node): boolean {
    return ts.isOptionalChain(node) || !!ts.forEachChild(node, n => holdsChain(n) || undefined);
}

export function isEffect(node: ts.Node): boolean {
    switch (node.kind) { // Asked of every node of the match's code, several times over
        case ts.SyntaxKind.PostfixUnaryExpression: case ts.SyntaxKind.CallExpression: case ts.SyntaxKind.NewExpression: case ts.SyntaxKind.AwaitExpression:
            return true;
        case ts.SyntaxKind.PropertyAccessExpression: return runsAsRead(node as ts.PropertyAccessExpression); // A getter that does something
        case ts.SyntaxKind.PrefixUnaryExpression: {
            const { operator } = node as ts.PrefixUnaryExpression;
            return operator === ts.SyntaxKind.PlusPlusToken || operator === ts.SyntaxKind.MinusMinusToken;
        }
        case ts.SyntaxKind.BinaryExpression: return isAssignment((node as ts.BinaryExpression).operatorToken.kind);
        default: return false;
    }
}

/** What runs a method, a constructor or a getter. */
type Run = ts.CallExpression | ts.NewExpression | ts.PropertyAccessExpression;

/** A call's name: `raise` of `other?.raise(1)`. */
function nameOf(call: Run): string | null {
    const of = ts.isPropertyAccessExpression(call) ? call : skipOuter(call.expression);
    return ts.isPropertyAccessExpression(of) ? of.name.text : ts.isIdentifier(of) ? of.text : null;
}

/** How often `line` calls `name`. */
function calls(line: string, name: string): number {
    let count = 0;
    for (let at = line.indexOf(name); at >= 0; at = line.indexOf(name, at + name.length)) {
        if ((at === 0 || !/[A-Za-z0-9]/.test(line[at - 1]!)) && "(<".includes(line[at + name.length] ?? " ")) count++;
    }
    return count;
}

export class Effects {
    private readonly marked: ts.Node[] = [];
    /** Each one's mark: an expression that is asked twice has the same text both times. */
    private readonly marks = new Map<ts.Node, string>();
    /** Those some line has. */
    private readonly came = new Set<ts.Node>();
    /** Those an expression was made of. */
    private readonly tried = new Set<ts.Node>();
    /** What was left out for a reason, with all that's in it. */
    private readonly excused = new Set<ts.Node>();

    /** Lines that the effects inside the one being made wrote. */
    private nested = 0;

    /**
     * Makes an effect's Purr by `make`, marked by `marked`. One with no place for a mark came where it wrote lines of its
     * own (`lines`: how many there are).
     */
    made<T>(node: ts.Expression, lines: () => number, make: () => T, marked: (made: T, mark: (...texts: string[]) => string[]) => T): T {
        if (!isEffect(node)) return make();
        const before = lines(), around = this.nested;
        this.nested = 0;
        const made = make(), wrote = lines() - before;
        this.tried.add(node);
        const own = wrote > this.nested;
        this.nested = around + wrote;
        const out = marked(made, (...texts) => this.mark(node, texts));
        if (!this.marks.has(node) && own) this.wrote(node);
        return out;
    }

    /** `texts`, which are `node`'s Purr, with its mark: inside its parentheses or its `++`, where it is at no end of the text. */
    private mark(node: ts.Node, texts: string[]): string[] {
        const known = this.marks.get(node), mark = known ?? WITNESS + this.marked.length + MARK_END;
        let any = false;
        const out = texts.map(text => {
            const by = ts.isPostfixUnaryExpression(node) ? /[+-]$/ : ts.isPrefixUnaryExpression(node) ? /(?<=^\(*)[+-]/ : null;
            const at = by && /\+\+|--/.test(text) ? text.search(by) + (ts.isPrefixUnaryExpression(node) ? 1 : 0) : text.lastIndexOf(")");
            if (at < 0) return text;
            any = true;
            return text.slice(0, at) + mark + text.slice(at);
        });
        if (any && !known) {
            this.marked.push(node);
            this.marks.set(node, mark);
        }
        return out;
    }

    /** `text` without the marks in it, whose effects came out. */
    out(text: string): string {
        if (!text.includes(WITNESS)) return text;
        return text.replace(MARK, (_, which: string) => {
            this.wrote(this.marked[Number(which)]!);
            return "";
        });
    }

    /** `node`, which the code that read it wrote by itself, with no text of its own to carry a mark. */
    wrote(node: ts.Node): void {
        this.came.add(node);
        if (ts.isAwaitExpression(node)) this.came.add(skipOuter(node.expression)); // One with its call
    }

    excuse(node: ts.Node): void {
        this.excused.add(node);
    }

    /** The effect that a statement is: what it wrote is that one's, where no expression was made of it. */
    wroteWith(statement: ts.Node): void {
        if (ts.isForStatement(statement) && statement.incrementor && !this.tried.has(statement.incrementor)) this.came.add(statement.incrementor);
        const e = ts.isExpressionStatement(statement) ? skipOuter(statement.expression) : statement;
        if (isEffect(e) && !this.tried.has(e)) this.wrote(e);
    }

    /**
     * The calls of the statement `of` that were written by code that reads them itself, with no text of their own to
     * carry a mark: each is in the statement's `own` lines by its name, as often as it's called.
     */
    wroteByName(of: ts.Node, own: readonly string[]): void {
        if (!own.length) return;
        const all: Run[] = [];
        const visit = (n: ts.Node): void => {
            if (ts.isCallExpression(n) || ts.isNewExpression(n) || ts.isPropertyAccessExpression(n) && isEffect(n)) all.push(n);
            ts.forEachChild(n, child => { if (!ts.isStatement(child)) visit(child); });
        };
        visit(of);
        const left = new Map<string, number>();
        for (const call of all) {
            const name = nameOf(call);
            if (!name || this.came.has(call) || this.tried.has(call)) continue;
            const said = left.get(name) ?? own.reduce((n, line) => n + calls(line, name), 0)
                - all.filter(other => this.came.has(other) && nameOf(other) === name).length;
            if (said > 0) this.came.add(call);
            left.set(name, said - 1);
        }
    }

    /** Each effect in `body` that came to nothing, those in its functions too. `asks`: whether one does nothing. */
    lost(body: ts.Node, asks: (node: ts.Node) => boolean): ts.Node[] {
        const found: ts.Node[] = [];
        const visit = (node: ts.Node): void => {
            if (this.excused.has(node)) return;
            if (isEffect(node) && !this.came.has(node) && !asks(node)) found.push(node);
            ts.forEachChild(node, visit);
        };
        ts.forEachChild(body, visit);
        return found;
    }
}
