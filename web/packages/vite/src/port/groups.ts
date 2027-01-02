// What is in a group of Phaser's, by the lines that put it there: `add.group({ classType: Bullet })`, `this.bullets.add(...)`. And
// which classes' `update` such a group calls itself: with `runChildUpdate`, each frame, with the time and the step in milliseconds.

import ts from "@typescript/typescript6";
import type { Calls } from "./calls.js";
import { bare } from "./draws.js";

export interface Group {
    readonly made: ReadonlySet<ts.Node>;
    readonly hasTiles: boolean;
    /** The page's own pictures are in it. */
    readonly hasOthers: boolean;
    /** Nothing says what else is in it. */
    readonly isOpen: boolean;
}

/** What a scene's layer of tiles is called, in Phaser 3 and 4. */
const TILES = /^(?:(?:Static|Dynamic)?TilemapLayer|TilemapGPULayer)$/;

export const isGroup = (type: ts.Type): boolean => /^(?:Group|StaticGroup|PhysicsGroup)$/.test(type.getSymbol()?.name ?? "") && !!type.getSymbol()!.declarations?.some(d => d.getSourceFile().isDeclarationFile);

/** `e` with the brackets and the types round it. */
export const outer = (e: ts.Node): ts.Expression => {
    while ((ts.isParenthesizedExpression(e.parent) || ts.isNonNullExpression(e.parent) || ts.isAsExpression(e.parent) || ts.isSatisfiesExpression(e.parent)) && e.parent.expression === e) e = e.parent;
    return e as ts.Expression;
};

/** What `classType` a group's settings say. */
const typeOf = (of: ts.ObjectLiteralExpression): ts.Expression | undefined => of.properties.filter(ts.isPropertyAssignment).find(p => p.name.getText() === "classType")?.initializer;

export class Groups {
    constructor(private readonly checker: ts.TypeChecker, private readonly calls: Calls) {}

    /** What is in `e`: one of the game's objects, a list of them, a group, or a layer of tiles. */
    of(e: ts.Expression, deep = 6): Group {
        const made = new Set<ts.Node>(), is = { hasTiles: false, hasOthers: false, isOpen: false }, add = (g: Group) => {
            g.made.forEach(m => made.add(m));
            for (const name of ["hasTiles", "hasOthers", "isOpen"] as const) is[name] ||= g[name];
        };
        const type = (t: ts.Type): void => {
            t = this.checker.getNonNullableType(t);
            if (t.isUnion()) return t.types.forEach(type);
            if (this.checker.isArrayType(t)) return this.checker.getTypeArguments(t as ts.TypeReference).forEach(type);
            const symbol = t.getSymbol(), cls = symbol?.declarations?.find(ts.isClassDeclaration), isPages = !!symbol?.declarations?.some(d => d.getSourceFile().isDeclarationFile);
            if (cls && !isPages) made.add(cls);
            else if (symbol && TILES.test(symbol.name)) is.hasTiles = true;
            else if (symbol && isPages) is.hasOthers = true;
            else is.isOpen = true;
        };
        const on = bare(e), held = ts.isCallExpression(on) && /\.getChildren$/.test(on.expression.getText()) ? (bare(on.expression) as ts.PropertyAccessExpression).expression : on;
        if (ts.isArrayLiteralExpression(on)) on.elements.forEach(x => add(this.of(x, deep - 1)));
        else if (!isGroup(this.checker.getTypeAtLocation(held))) type(this.checker.getTypeAtLocation(on));
        else if (!deep) is.isOpen = true;
        else this.held(held, deep, add, () => is.isOpen = true);
        return { made, ...is };
    }

    /** What the lines that name the group `e` put in it. */
    private held(e: ts.Expression, deep: number, add: (g: Group) => void, open: () => void): void {
        e = bare(e);
        if (ts.isCallExpression(e)) {
            const f = this.checker.getResolvedSignature(e)?.declaration, given = e.arguments[0] && bare(e.arguments[0]);
            if (f && !f.getSourceFile().isDeclarationFile) { // this.player.getBullets()
                const backs: ts.Expression[] = [], look = (n: ts.Node): void => { if (ts.isReturnStatement(n) && n.expression) backs.push(n.expression); ts.forEachChild(n, look); };
                if ("body" in f && f.body) look(f.body as ts.Node);
                return backs.length ? backs.forEach(b => this.held(b, deep - 1, add, open)) : open();
            }
            const all = [given, e.arguments[1] && bare(e.arguments[1])], type = all.flatMap(x => x && ts.isObjectLiteralExpression(x) ? [x] : []).map(typeOf).find(Boolean);
            if (given && ts.isArrayLiteralExpression(given)) add(this.of(given, deep - 1));
            if (type) add(this.typed(type));
            return;
        }
        const name = ts.isPropertyAccessExpression(e) ? e.name : ts.isIdentifier(e) ? e : null, symbol = name && this.checker.getSymbolAtLocation(name);
        if (!symbol) return open();
        let some = false;
        const put = (g: Group) => { some = true; add(g); };
        for (const at of this.calls.places(symbol)) {
            const of = outer(ts.isPropertyAccessExpression(at.parent) && at.parent.name === at ? at.parent : at), by = of.parent;
            if (ts.isBinaryExpression(by) && by.left === of || ts.isVariableDeclaration(by) && by.name === at || ts.isPropertyDeclaration(by) && by.name === at) {
                const from = ts.isBinaryExpression(by) ? by.right : by.initializer;
                if (from && ts.isCallExpression(bare(from))) this.held(from, deep - 1, put, () => undefined);
            }
            const call = ts.isPropertyAccessExpression(by) && by.expression === of && ts.isCallExpression(by.parent) && by.parent.expression === by ? by.parent : null;
            if (call && /^(?:add|addMultiple)$/.test((by as ts.PropertyAccessExpression).name.text) && call.arguments[0]) put(this.of(call.arguments[0], deep - 1));
            else if (call && /^(?:create|createMultiple)$/.test((by as ts.PropertyAccessExpression).name.text)) put({ made: new Set(), hasTiles: false, hasOthers: true, isOpen: false });
        }
        if (!some) open();
    }

    private typed(type: ts.Expression): Group {
        const cls = this.checker.getTypeAtLocation(type).getSymbol()?.declarations?.find(ts.isClassDeclaration), isPages = !cls || cls.getSourceFile().isDeclarationFile;
        return { made: new Set(isPages ? [] : [cls]), hasTiles: false, hasOthers: isPages, isOpen: false };
    }

    /** The `update`s that a group with `runChildUpdate` calls. */
    get run(): ReadonlySet<ts.Node> {
        if (this.hasRun) return this.hasRun;
        const all = this.hasRun = new Set<ts.Node>(), add = (g: Group) => g.made.forEach(cls => {
            const update = this.updateOf(cls as ts.ClassDeclaration);
            if (update) all.add(update);
        });
        for (const at of this.calls.named("runChildUpdate")) {
            const by = at.parent, isOn = (e: ts.Expression) => bare(e).kind === ts.SyntaxKind.TrueKeyword;
            if (ts.isPropertyAccessExpression(by)) { // this.bullets.runChildUpdate = true
                const put = outer(by).parent;
                if (ts.isBinaryExpression(put) && put.operatorToken.kind === ts.SyntaxKind.EqualsToken && bare(put.left) === by && isOn(put.right)) this.held(by.expression, 6, add, () => undefined);
                continue;
            }
            if (!ts.isPropertyAssignment(by) || !isOn(by.initializer) || !ts.isObjectLiteralExpression(by.parent)) continue;
            const type = typeOf(by.parent), made = outer(by.parent).parent;
            if (type) add(this.typed(type));
            // const settings = { runChildUpdate: true }; ... add.group(settings)
            const named = ts.isVariableDeclaration(made) && this.checker.getSymbolAtLocation(made.name);
            for (const call of named ? this.calls.places(named).map(x => outer(x).parent) : [made]) {
                if (!ts.isCallExpression(call) && !ts.isNewExpression(call) || !call.arguments?.length || !isGroup(this.checker.getTypeAtLocation(call))) continue;
                for (const list of call.arguments) if (ts.isArrayLiteralExpression(bare(list))) add(this.of(list));
                const to = outer(call).parent, on = ts.isBinaryExpression(to) && to.operatorToken.kind === ts.SyntaxKind.EqualsToken ? to.left : (ts.isVariableDeclaration(to) || ts.isPropertyDeclaration(to)) && ts.isIdentifier(to.name) ? to.name : null;
                if (on) this.held(on, 6, add, () => undefined);
            }
        }
        return all;
    }

    private hasRun: Set<ts.Node> | undefined;

    /** The `update` that an object of `cls` has: its own, or the one of a class above it. */
    private updateOf(cls: ts.ClassLikeDeclaration): ts.MethodDeclaration | undefined {
        return this.checker.getTypeAtLocation(cls).getProperty("update")?.declarations?.find((d): d is ts.MethodDeclaration => ts.isMethodDeclaration(d) && !d.getSourceFile().isDeclarationFile);
    }
}
