// What of a method may still run after a place in it, by how its statements follow one another: what a value given away
// (`this.state = next;`), or an object whose place has another now, is used by. Where it can't say, it says it may.

import ts from "@typescript/typescript6";

/** The first of `uses` that may run once `n` has, within `root`: the method, or the block a variable is declared in. */
export function runsAfter(n: ts.Node, root: ts.Node, uses: readonly ts.Node[]): ts.Node | undefined {
    const within = (part: ts.Node | undefined) => part && uses.find(u => u.pos >= part.pos && u.end <= part.end);
    const followed = new Set<ts.Node>();
    /** From a `break` or a `continue`: past its loop or its switch, or round the loop again. Out of `root`, where that is what a loop runs, nothing does. */
    const follow = (jump: ts.Node): ts.Node | undefined => {
        if (followed.has(jump) || !ts.isBreakOrContinueStatement(jump)) return undefined; // A return is the end
        followed.add(jump);
        let of: ts.Node = jump.parent;
        while (of !== root && !ts.isIterationStatement(of, false) && !(ts.isBreakStatement(jump) && ts.isSwitchStatement(of))) of = of.parent;
        if (of === root && !ts.isIterationStatement(of, false)) return undefined;
        return (ts.isContinueStatement(jump) ? again(of) : undefined) ?? (of === root ? undefined : climb(of));
    };
    const again = (loop: ts.Node): ts.Node | undefined => ts.isForStatement(loop) ? within(loop.condition) ?? within(loop.statement) ?? within(loop.incrementor)
        : ts.isForOfStatement(loop) || ts.isForInStatement(loop) ? within(loop.statement) : within(loop);
    const climb = (from: ts.Node): ts.Node | undefined => {
        for (let at = from; at !== root; at = at.parent) {
            const up = at.parent;
            if (!up || ts.isReturnStatement(at) || ts.isThrowStatement(at)) return undefined;
            let found: ts.Node | undefined;
            if (ts.isBlock(up) || ts.isCaseOrDefaultClause(up)) {
                const jumps: ts.Node[] = [];
                for (const next of up.statements.slice(up.statements.indexOf(at as ts.Statement) + 1)) {
                    found = within(next);
                    if (found) return found;
                    jumps.push(...jumpsOf(next));
                    if (!leaves(next)) continue;
                    for (const jump of jumps) {
                        const past = follow(jump);
                        if (past) return past;
                    }
                    return undefined;
                }
            } else if (ts.isIfStatement(up)) {
                if (at === up.expression) found = within(up.thenStatement) ?? within(up.elseStatement);
            } else if (ts.isConditionalExpression(up)) {
                if (at === up.condition) found = within(up.whenTrue) ?? within(up.whenFalse);
            } else if (ts.isIterationStatement(up, false)) found = again(up);
            else if (ts.isCaseBlock(up)) continue;
            else if (ts.isFunctionLike(up)) found = up === root ? undefined : within((up as ts.ArrowFunction).body); // One a list runs for each item
            else if (ts.isBinaryExpression(up) && at === up.right && up.operatorToken.kind === ts.SyntaxKind.EqualsToken) found = within(up.left);
            else ts.forEachChild(up, c => { if (c.pos >= at.end) found ??= within(c); });
            if (found) return found;
        }
        return undefined;
    };
    return climb(n);
}

/** Whether nothing after `s` runs once `s` has: every way through it ends in a jump. */
export function leaves(s: ts.Statement): boolean {
    if (ts.isReturnStatement(s) || ts.isThrowStatement(s) || ts.isBreakOrContinueStatement(s)) return true;
    if (ts.isBlock(s)) return s.statements.some(leaves);
    if (ts.isSwitchStatement(s)) { // A break in it goes on right after it
        const { clauses } = s.caseBlock, jumps: ts.Node[] = [];
        for (const clause of clauses) clause.statements.forEach(part => jumpsIn(part, jumps));
        return clauses.some(ts.isDefaultClause) && !jumps.length && clauses.every((clause, i) => clause.statements.some(leaves) || i < clauses.length - 1);
    }
    return ts.isIfStatement(s) && !!s.elseStatement && leaves(s.thenStatement) && leaves(s.elseStatement);
}

/** The `break`s in `s` that are of the switch it is in. */
function jumpsIn(s: ts.Node, into: ts.Node[]): void {
    if (ts.isBreakStatement(s)) into.push(s);
    else if (!ts.isIterationStatement(s, false) && !ts.isFunctionLike(s) && !ts.isSwitchStatement(s)) ts.forEachChild(s, c => jumpsIn(c, into));
}

const jumping = new WeakMap<ts.Node, readonly ts.Node[]>();

/** The jumps in `s`. One whose loop is in it goes nowhere past it. */
function jumpsOf(s: ts.Node): readonly ts.Node[] {
    const had = jumping.get(s);
    if (had) return had;
    const all: ts.Node[] = [], look = (n: ts.Node): void => {
        if (ts.isBreakOrContinueStatement(n)) all.push(n);
        else if (!ts.isIterationStatement(n, false) && !ts.isFunctionLike(n)) ts.forEachChild(n, look);
    };
    look(s);
    jumping.set(s, all);
    return all;
}
