/**
 * A line that keeps what it takes out of a list: `const [card] = this.deck.splice(i, 1);`, `const hand = this.deck.splice(0, 3);`.
 * It's read as one that keeps those items, and one that takes them out (rewritten.ts): `const card = this.deck[i]; this.deck.splice(i, 1);`.
 */
import ts from "@typescript/typescript6";
import { skipOuter } from "./lost.js";

/** Before the place that such a `splice` is given: what it was given is worked out on the line before. */
export const CUT = "/*purr:cut*/";

export interface Cut {
    readonly made: ts.VariableDeclaration;
    readonly call: ts.CallExpression;
    readonly list: ts.Expression;
    /** The variable that gets the only item: `card`. Undefined where it's all of them that are kept. */
    readonly one?: ts.Identifier;
    /** 0 of `const [card = 0] = ...`. */
    readonly or?: ts.Expression;
    /** Whether it says that there is one: `this.deck.splice(i, 1)[0]!`. */
    readonly isSure: boolean;
}

/** What the line `node` takes out, or null. */
export function cutOf(node: ts.VariableStatement): Cut | null {
    const [made, more] = node.declarationList.declarations, from = made?.initializer;
    if (!from || more) return null;
    const e = skipOuter(from), isSure = ts.isNonNullExpression(from), first = ts.isElementAccessExpression(e) && !e.questionDotToken && ts.isNumericLiteral(e.argumentExpression) && e.argumentExpression.text === "0";
    const call = first ? skipOuter(e.expression) : e;
    if (!ts.isCallExpression(call) || !isSplice(call)) return null;
    const found = { made, call, list: (call.expression as ts.PropertyAccessExpression).expression, isSure }, { name } = made;
    if (first) return takesOne(call) && ts.isIdentifier(name) ? { ...found, one: name } : null;
    const item = ts.isArrayBindingPattern(name) && name.elements.length === 1 ? name.elements[0]! : null;
    if (item && ts.isBindingElement(item) && !item.dotDotDotToken && ts.isIdentifier(item.name) && takesOne(call)) return { ...found, one: item.name, ...item.initializer ? { or: item.initializer } : {} };
    return found;
}

/** Whether `e` is a `splice`, whose list nothing else has: `this.events.splice(0)`. */
export function isCut(e: ts.Expression): boolean {
    const call = skipOuter(e);
    return ts.isCallExpression(call) && isSplice(call);
}

function isSplice({ expression: on, arguments: given, questionDotToken: maybe }: ts.CallExpression): boolean {
    return ts.isPropertyAccessExpression(on) && !maybe && !on.questionDotToken && on.name.text === "splice" && given.length > 0 && !given.slice(0, 2).some(ts.isSpreadElement);
}

/** What the last `?.` of the chain `e` asks for: `this.near` of `this.near?.bag.splice(0, 1)`. */
export function askedFirst(e: ts.Expression): ts.Expression | null {
    for (let at = e; ts.isCallExpression(at) || ts.isPropertyAccessExpression(at) || ts.isElementAccessExpression(at) || ts.isNonNullExpression(at); at = at.expression) {
        if (!ts.isNonNullExpression(at) && at.questionDotToken) return at.expression;
    }
    return null;
}

/** Whether the `splice` takes one item and puts none in. */
export function takesOne({ arguments: given }: ts.CallExpression): boolean {
    return given.length === 2 && ts.isNumericLiteral(given[1]!) && given[1].text === "1";
}

/** Of `value`, what the line `const hand = this.deck.splice(0, 3);` keeps: the statement after it, which takes that out. Null for any other. */
export function takenBy(value: ts.Node): ts.Statement | null {
    const line = ts.findAncestor(value, ts.isVariableStatement), around = line?.parent;
    if (!line || !(ts.isBlock(around!) || ts.isCaseOrDefaultClause(around!))) return null;
    const next = around.statements[around.statements.indexOf(line) + 1];
    return next && ts.isExpressionStatement(next) && next.getText().includes(`.splice(${CUT}`) ? next : null;
}

/** What the `splice` with `given` was given in the developer's line, where that keeps what it takes out. */
export function givenToCut(given: readonly ts.Expression[]): readonly ts.Expression[] {
    const [first] = given, line = first && ts.findAncestor(first, ts.isExpressionStatement), around = line?.parent;
    if (!first || !around || !(ts.isBlock(around) || ts.isCaseOrDefaultClause(around)) || !first.getSourceFile().text.slice(first.pos, first.getStart()).endsWith(CUT)) return given;
    const before = around.statements[around.statements.indexOf(line) - 1];
    return before && ts.isVariableStatement(before) ? before.declarationList.declarations.flatMap(d => d.initializer ?? []) : given;
}
