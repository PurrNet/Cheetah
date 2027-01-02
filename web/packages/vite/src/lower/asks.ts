/**
 * Which lines ask if a value is there: `this.first() ?? "none"`, `const t = this.first(); if (t === undefined)`, `this.show(t)`
 * of a parameter that may be left out. Where one does, what gives the value has undefined too, whatever its type says (gives.ts).
 */
import ts from "@typescript/typescript6";

export class Asks {
    private readonly named = new Map<ts.Symbol, readonly ts.Identifier[]>();

    constructor(private readonly checker: ts.TypeChecker) {}

    /** Whether the code asks if `e`, or a variable that has it, is there. `isHanded` is told where it's given back. `seen`: the variables that have it. */
    of(e: ts.Expression, isHanded: () => void, seen: Set<ts.Symbol> = new Set()): boolean {
        let up: ts.Node = e.parent;
        for (; ts.isParenthesizedExpression(up); up = up.parent) e = up;
        const put = this.putIn(e);
        if (put) return this.isForNone(e) || this.uses(put, seen).some(u => this.of(u, isHanded, seen));
        if (ts.isBinaryExpression(up)) {
            const op = up.operatorToken.kind, other = up.left === e ? up.right : up.left;
            if (op === ts.SyntaxKind.QuestionQuestionToken || op === ts.SyntaxKind.QuestionQuestionEqualsToken) return up.left === e || this.of(up, isHanded, seen);
            if (op === ts.SyntaxKind.EqualsToken) return up.right === e && this.isForNone(e);
            if (up.left === e && (op === ts.SyntaxKind.AmpersandAmpersandToken || op === ts.SyntaxKind.BarBarToken)) return this.isTruth(e);
            return other.kind === ts.SyntaxKind.NullKeyword || ts.isIdentifier(other) && other.text === "undefined";
        }
        if (ts.isPropertyAccessExpression(up) || ts.isElementAccessExpression(up)) return up.expression === e && !!up.questionDotToken;
        if (ts.isTypeOfExpression(up) || isShown(this.checker, e)) return true;
        if (ts.isReturnStatement(up) || ts.isArrowFunction(up)) isHanded();
        if (ts.isConditionalExpression(up) && up.condition !== e) return this.of(up, isHanded, seen);
        if (this.isForNone(e)) return true;
        return (ts.isPrefixUnaryExpression(up) && up.operator === ts.SyntaxKind.ExclamationToken || ts.isIfStatement(up) || ts.isWhileStatement(up) || ts.isDoStatement(up)
            || (ts.isConditionalExpression(up) || ts.isForStatement(up)) && up.condition === e) && this.isTruth(e);
    }

    /** The variables that have `e` as it is, those that have one of them too, each once. */
    having(e: ts.Expression, all: Set<ts.VariableDeclaration>): void {
        for (let up: ts.Node = e.parent; ts.isParenthesizedExpression(up) || ts.isConditionalExpression(up) && up.condition !== e
            || ts.isBinaryExpression(up) && up.operatorToken.kind === ts.SyntaxKind.QuestionQuestionToken && up.right === e; up = up.parent) e = up as ts.Expression;
        const made = this.putIn(e);
        if (!made || all.has(made)) return;
        all.add(made);
        for (const use of this.uses(made)) this.having(use, all);
    }

    /** The variable that a line gives `e`, which says no type: `const t = e;`, `t = e`, `[t, u] = [u, e]`. */
    private putIn(e: ts.Expression): ts.VariableDeclaration | null {
        const { parent: up } = e;
        if (ts.isVariableDeclaration(up)) return up.initializer === e && !up.type && ts.isIdentifier(up.name) ? up : null;
        const list = ts.isArrayLiteralExpression(up) ? up : null, by = list ? list.parent : up;
        if (!ts.isBinaryExpression(by) || by.operatorToken.kind !== ts.SyntaxKind.EqualsToken || by.right !== (list ?? e)) return null;
        const to = !list ? by.left : ts.isArrayLiteralExpression(by.left) ? by.left.elements[list.elements.indexOf(e)] : undefined;
        const made = to && ts.isIdentifier(to) ? this.checker.getSymbolAtLocation(to)?.valueDeclaration : undefined;
        return made && ts.isVariableDeclaration(made) && !made.type && !!made.initializer && ts.isIdentifier(made.name) ? made : null;
    }

    /** Where the function around it reads the variable `made`, and where it's set. None the second time, of those `seen`. */
    private uses(made: ts.VariableDeclaration, seen?: Set<ts.Symbol>): readonly ts.Identifier[] {
        const symbol = this.checker.getSymbolAtLocation(made.name);
        if (!symbol || seen?.has(symbol)) return [];
        seen?.add(symbol);
        let found = this.named.get(symbol);
        if (!found) {
            const all: ts.Identifier[] = [], { text } = made.name as ts.Identifier, visit = (n: ts.Node): void => {
                if (ts.isIdentifier(n) && n.text === text && n !== made.name && valueOf(this.checker, n) === symbol) all.push(n);
                ts.forEachChild(n, visit);
            };
            visit(ts.findAncestor(made, n => ts.isFunctionLike(n) || ts.isSourceFile(n))!);
            this.named.set(symbol, found = all);
        }
        return found;
    }

    /** Whether `if (e)` asks if it's there. (0, "" and false are what the match has there, and as false as undefined is) */
    private isTruth(e: ts.Expression): boolean {
        return !(this.checker.getTypeAtLocation(e).flags & (ts.TypeFlags.NumberLike | ts.TypeFlags.StringLike | ts.TypeFlags.BooleanLike));
    }

    /** Whether `e` is given to what may have nothing, as a parameter that may be left out: the project's own, as the others take 0 for it. */
    private isForNone(e: ts.Expression): boolean {
        const { parent } = e, runs = ts.isCallExpression(parent) || ts.isNewExpression(parent) ? this.checker.getResolvedSignature(parent)?.declaration : undefined;
        if (ts.isCallExpression(parent) && (!runs || runs.getSourceFile().isDeclarationFile)) return false;
        const type = this.checker.getContextualType(e);
        return !!type && type.isUnion() && type.types.some(t => t.flags & (ts.TypeFlags.Undefined | ts.TypeFlags.Null));
    }
}

/** Whether `e` is put in a text as it is, which shows a missing one as undefined: `${e}`, `"slot " + e`, `String(e)`. */
export function isShown(checker: ts.TypeChecker, e: ts.Expression): boolean {
    while (ts.isParenthesizedExpression(e.parent)) e = e.parent;
    const up = e.parent, isText = (n: ts.Expression): boolean => !!(checker.getTypeAtLocation(n).flags & ts.TypeFlags.StringLike);
    if (ts.isTemplateSpan(up)) return true;
    if (ts.isCallExpression(up)) return ts.isIdentifier(up.expression) && up.expression.text === "String" && up.arguments[0] === e;
    return ts.isBinaryExpression(up) && (up.operatorToken.kind === ts.SyntaxKind.PlusToken ? isText(up) : up.operatorToken.kind === ts.SyntaxKind.PlusEqualsToken && up.right === e && isText(up.left));
}

/** What the name `n` is of, and that of `{ n }`. */
export function valueOf(checker: ts.TypeChecker, n: ts.Identifier): ts.Symbol | undefined {
    return ts.isShorthandPropertyAssignment(n.parent) && n.parent.name === n ? checker.getShorthandAssignmentValueSymbol(n.parent) : checker.getSymbolAtLocation(n);
}
