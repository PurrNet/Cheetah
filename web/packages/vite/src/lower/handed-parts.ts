// A component of the entity's own that a tick hands a helper: `this.move(body)`. In TypeScript both have the one body, so
// what move sets on it counts. Where every call of a method hands on the entity's own, and the method sets something on it,
// it's given the component as its caller is, and not a copy of it. Any other call may hand it another entity's.

import ts from "@typescript/typescript6";
import type { Classes } from "./classes.js";
import type { Helpers } from "./helpers.js";
import { isAssignment } from "./lost.js";
import type { SimMethod, SimParam } from "./model.js";

/** A parameter of a helper that is handed a component. */
interface Part {
    readonly of: SimMethod;
    readonly at: number;
    readonly name: ts.Symbol;
    sets: boolean;
    /** Whether a call hands it something else than the entity's own. */
    other: boolean;
    /** The helpers' parameters that the calls hand on here, and those this one is handed on to. */
    readonly from: Part[];
    readonly to: Part[];
}

/** The methods of a component that change it. */
const SETS: ReadonlySet<string> = new Set(["move", "simpleMove"]);

/** What `e` is, without the parentheses, `!` and types round it. */
function bare(e: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) e = e.expression;
    return e;
}

/** Whether the line that names a component as `n` sets something on it: `body.velocity = ...`, `body.velocity.x += 1`, `controller.move(...)`. */
function setsOn(n: ts.Identifier): boolean {
    let at: ts.Node = n, deep = 0;
    for (; ; at = at.parent) {
        const up = at.parent;
        if (ts.isPropertyAccessExpression(up) && up.expression === at || ts.isElementAccessExpression(up) && up.expression === at) deep++;
        else if (!ts.isParenthesizedExpression(up) && !ts.isNonNullExpression(up)) break;
    }
    if (!deep) return false;
    const by = at.parent;
    return ts.isBinaryExpression(by) ? by.left === at && isAssignment(by.operatorToken.kind)
        : ts.isPrefixUnaryExpression(by) || ts.isPostfixUnaryExpression(by) ? by.operator === ts.SyntaxKind.PlusPlusToken || by.operator === ts.SyntaxKind.MinusMinusToken
        : ts.isCallExpression(by) && by.expression === at && deep === 1 && SETS.has((at as ts.PropertyAccessExpression).name?.text);
}

/** Whether `f` is what a forEach runs for each of a list, which is a loop of the method it's in. */
function isEach(f: ts.Node): boolean {
    return ts.isArrowFunction(f) && ts.isCallExpression(f.parent) && ts.isPropertyAccessExpression(f.parent.expression) && f.parent.expression.name.text === "forEach";
}

/** Gives each helper that changes a component it's handed that component itself, where every call hands it the entity's own. */
export function giveParts(checker: ts.TypeChecker, classes: Classes, helpers: Helpers): void {
    const parts = new Map<SimMethod, (Part | undefined)[]>(), all: Part[] = [];
    for (const cls of classes.all) {
        for (const of of cls.kind === "simulated" ? cls.methods : []) {
            if (of.kind !== "helper" || of.isStatic || of.isAsync || of.begins || of.makes || !of.node.body) continue;
            of.params.forEach((p, at) => {
                const name = p.type.k === "physicsComp" && !p.component && !p.loose && checker.getSymbolAtLocation(p.node.name);
                if (!name) return;
                const part: Part = { of, at, name, sets: false, other: false, from: [], to: [] };
                let own = parts.get(of);
                if (!own) parts.set(of, own = []);
                own[at] = part;
                all.push(part);
            });
        }
    }
    if (!all.length) return;
    for (const part of all) {
        const visit = (n: ts.Node): void => {
            if (ts.isIdentifier(n) && n.text === part.name.name && checker.getSymbolAtLocation(n) === part.name && setsOn(n)) part.sets = true;
            if (!part.sets) ts.forEachChild(n, visit);
        };
        visit(part.of.node.body!);
    }
    if (!all.some(p => p.sets)) return;
    const names = new Set(all.map(p => p.of.name));
    const visit = (n: ts.Node): void => {
        if (ts.isIdentifier(n) && names.has(n.text) && !ts.isMethodDeclaration(n.parent)) {
            const to = helpers.named(n);
            for (const part of to ? helpers.family(to).flatMap(ran => parts.get(ran) ?? []) : []) {
                const given = part && owns(checker, helpers, n, part, parts);
                if (given === null) part!.other = true;
                else if (given && given !== true) {
                    part!.from.push(given);
                    given.to.push(part!);
                }
            }
        }
        ts.forEachChild(n, visit);
    };
    for (const file of helpers.sources) if ([...names].some(name => file.text.includes(name))) visit(file);
    // One that hands it on to another that sets it sets it too, and one that may be handed another's hands that on
    const spread = (first: readonly Part[], next: (p: Part) => readonly Part[], mark: (p: Part) => boolean) => {
        const open = [...first];
        for (let p = open.pop(); p; p = open.pop()) for (const on of next(p)) if (mark(on)) open.push(on);
    };
    spread(all.filter(p => p.sets), p => p.from, p => !p.sets && (p.sets = true));
    spread(all.filter(p => p.other), p => p.to, p => !p.other && (p.other = true));
    for (const { of, at, sets, other } of all) {
        if (sets && !other) (of.params as SimParam[])[at] = { ...of.params[at]!, component: "physics", handed: true };
    }
}

/** What the call of `part`'s method at `node` hands it: true for the entity's own component, the helper's parameter that has it, or null for anything else. */
function owns(checker: ts.TypeChecker, helpers: Helpers, node: ts.Node, part: Part, parts: ReadonlyMap<SimMethod, readonly (Part | undefined)[]>): Part | true | null {
    const callee = node.parent, call = callee.parent;
    if (!ts.isPropertyAccessExpression(callee) || !ts.isCallExpression(call) || call.expression !== callee) return null;
    if (callee.expression.kind !== ts.SyntaxKind.ThisKeyword && callee.expression.kind !== ts.SyntaxKind.SuperKeyword) return null;
    const arg = call.arguments[part.at] && bare(call.arguments[part.at]!);
    if (!arg || !ts.isIdentifier(arg)) return null;
    const made = checker.getSymbolAtLocation(arg)?.valueDeclaration, round = ts.findAncestor(node, at => ts.isFunctionLike(at) && !isEach(at));
    if (!made || !round || !ts.isParameter(made) || made.parent !== round) return null;
    const by = helpers.methodAt(round), at = by ? by.params.findIndex(p => p.node === made) : -1, p = by?.params[at];
    if (!p) return null;
    if (p.component) return p.component === "physics" && !p.part && p.type.k === "physicsComp" ? true : null;
    return parts.get(by!)?.[at] ?? null;
}
