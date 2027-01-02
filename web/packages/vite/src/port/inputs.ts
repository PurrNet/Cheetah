// What a class of the match's reads of this machine's devices: a `Keys` that listens to the page's keydown, Phaser's cursors, or a
// record of keys that a listener of the page's writes. In a match that's an Input, which each player sends, and nothing else says so
// where the class has it: each line that reads a key would be looked into by itself.

import ts from "@typescript/typescript6";
import type { Calls } from "./calls.js";
import { engineBase } from "./units.js";

/** What `name` is of: a class that reads the device itself, or what something else writes of it. */
export interface Device {
    readonly name: string;
    readonly is: string;
    /** The project's class that reads it. */
    readonly by: ts.ClassLikeDeclaration | null;
}

const KEYBOARD = "keyboard", MOUSE = "mouse", TOUCH = "touch screen", GAMEPAD = "gamepad";
const EVENTS: readonly (readonly [RegExp, string])[] = [[/^(?:on)?key(?:down|up|press)$/, KEYBOARD], [/^(?:on)?gamepad/, GAMEPAD], [/^(?:on)?(?:mouse|pointer|wheel|click|dblclick|contextmenu)/, MOUSE], [/^(?:on)?touch/, TOUCH]];
/** Phaser's own, by their names. */
const PHASER: readonly (readonly [RegExp, string])[] = [[/^(?:CursorKeys|Key|KeyCombo|KeyboardPlugin|KeyboardManager)$/, KEYBOARD], [/^Gamepad(?:Plugin)?$/, GAMEPAD], [/^(?:Pointer|MouseManager)$/, MOUSE], [/^(?:InputPlugin|InputManager)$/, "devices"]];
/** A class that shows things listens to a device for the page's sake. */
const SHOWS = /camera|hud|\bui\b|menu|render|scene|screen|^app$|^game$|world|level/i;

const deviceOf = (event: string): string | null => EVENTS.find(([is]) => is.test(event))?.[1] ?? null;

export class Inputs {
    private readonly classes = new Map<ts.ClassLikeDeclaration, string | null>();
    /** The variables and fields that a listener writes, with what it listens to. */
    private written: Map<ts.Symbol, string> | undefined;

    constructor(private readonly checker: ts.TypeChecker, private readonly calls: Calls) {}

    /** What the field or the parameter `node` has of a device. */
    of(node: ts.PropertyDeclaration | ts.ParameterDeclaration): Device | null {
        if (!ts.isIdentifier(node.name)) return null;
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(node)), cls = type.getSymbol()?.declarations?.find(ts.isClassLike);
        if (cls && !cls.getSourceFile().isDeclarationFile) {
            const is = this.reads(cls);
            return is ? { name: cls.name?.text ?? node.name.text, is, by: cls } : null;
        }
        const own = this.checker.getSymbolAtLocation(node.name), is = own && this.listened().get(own) || this.phasers(type) || (type.flags & ts.TypeFlags.Object ? this.from(own, new Set()) : type.flags & ts.TypeFlags.Any ? this.asked(own) : null);
        return is ? { name: node.name.text, is, by: null } : null;
    }

    /** The names of `node` that are variables of the page's which a listener writes, each where it's first read. */
    readIn(node: ts.Node): { readonly at: ts.Identifier; readonly device: Device }[] {
        const names = new Set([...this.listened().keys()].map(s => s.name)), all = new Map<ts.Symbol, { at: ts.Identifier; device: Device }>();
        const look = (n: ts.Node): void => {
            if (ts.isIdentifier(n) && names.has(n.text) && !(ts.isPropertyAccessExpression(n.parent) && n.parent.name === n)) {
                const symbol = this.symbolOf(n), is = symbol && this.listened().get(symbol);
                if (is && !all.has(symbol!) && symbol!.valueDeclaration && ts.isVariableDeclaration(symbol!.valueDeclaration)) all.set(symbol!, { at: n, device: { name: n.text, is, by: null } });
            }
            ts.forEachChild(n, look);
        };
        if (names.size) look(node);
        return [...all.values()];
    }

    /** The device that `cls`, or a class above it, listens to. */
    private reads(cls: ts.ClassLikeDeclaration): string | null {
        const kept = this.classes.get(cls);
        if (kept !== undefined) return kept;
        this.classes.set(cls, null);
        const found = new Set<string>(), look = (n: ts.Node): void => {
            const is = this.listens(n)?.is;
            if (is) found.add(is);
            ts.forEachChild(n, look);
        };
        if (!SHOWS.test(cls.name?.text ?? "") && !engineBase(this.checker, cls)) for (const m of cls.members) look(m);
        const base = cls.heritageClauses?.find(c => c.token === ts.SyntaxKind.ExtendsKeyword)?.types[0], above = base && this.checker.getTypeAtLocation(base).getSymbol()?.declarations?.find(ts.isClassLike);
        const is = [KEYBOARD, GAMEPAD, MOUSE, TOUCH].find(one => found.has(one)) ?? (above && !above.getSourceFile().isDeclarationFile ? this.reads(above) : null);
        this.classes.set(cls, is);
        return is;
    }

    /** `addEventListener("keydown", on)`, `window.onkeydown = on` and `navigator.getGamepads()`: what is listened to, and by what. */
    private listens(n: ts.Node): { readonly is: string; readonly on: ts.Node | null } | null {
        if (ts.isCallExpression(n)) {
            const name = (ts.isPropertyAccessExpression(n.expression) ? n.expression.name : n.expression).getText(), [event, on] = n.arguments;
            if (name === "getGamepads") return { is: GAMEPAD, on: null };
            const is = name === "addEventListener" && event && ts.isStringLiteralLike(event) ? deviceOf(event.text) : null;
            return is ? { is, on: on ?? null } : null;
        }
        if (!ts.isBinaryExpression(n) || n.operatorToken.kind !== ts.SyntaxKind.EqualsToken || !ts.isPropertyAccessExpression(n.left)) return null;
        const is = /^on/.test(n.left.name.text) ? deviceOf(n.left.name.text) : null;
        return is ? { is, on: n.right } : null;
    }

    /** What of Phaser's own `type` is, or has in it: `{ jump: Key }`. */
    private phasers(type: ts.Type, inside = true): string | null {
        for (const symbol of [type.aliasSymbol, type.getSymbol()]) {
            const is = symbol?.declarations?.some(d => /[\\/]phaser[\\/]/.test(d.getSourceFile().fileName)) && PHASER.find(([name]) => name.test(symbol.name));
            if (is) return is[1];
        }
        if (!inside || type.flags & ts.TypeFlags.Union) return null;
        const own = [...type.aliasTypeArguments ?? [], ...type.getSymbol()?.name === "__type" || type.getSymbol()?.name === "__object" ? type.getProperties().slice(0, 8).map(p => this.checker.getTypeOfSymbol(p)) : []];
        for (const one of own) {
            const is = this.phasers(one, false);
            if (is) return is;
        }
        return null;
    }

    /** Phaser's own that lines put in `symbol`, a field of no type: `private cursors: any`, with `this.scene.input.keyboard.createCursorKeys()` in it. */
    private asked(symbol: ts.Symbol | undefined): string | null {
        for (const put of symbol ? this.calls.puts(symbol) : []) {
            const e = put?.by, on = e && ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) ? e.expression.expression : undefined;
            const is = e && (this.phasers(this.checker.getTypeAtLocation(e)) ?? (on && this.phasers(this.checker.getNonNullableType(this.checker.getTypeAtLocation(on)))));
            if (is) return is;
        }
        return null;
    }

    /** The device of what `symbol` is given: itself, or what its calls hand it and its lines put in it. */
    private from(symbol: ts.Symbol | undefined, seen: Set<ts.Symbol>): string | null {
        if (!symbol || seen.has(symbol)) return null;
        seen.add(symbol);
        const is = this.listened().get(symbol), made = symbol.valueDeclaration;
        if (is) return is;
        const given: (ts.Expression | undefined)[] = this.calls.puts(symbol).map(put => put?.by);
        if (made && (ts.isPropertyDeclaration(made) || ts.isVariableDeclaration(made))) given.push(made.initializer);
        if (made && ts.isParameter(made)) {
            const f = made.parent, i = f.parameters.indexOf(made);
            const calls = ts.isConstructorDeclaration(f) ? this.calls.made(f.parent as ts.ClassLikeDeclaration) : this.calls.of(f);
            given.push(...calls.map(call => call.arguments?.[i]));
        }
        for (let e of given) {
            while (e && (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e))) e = e.expression;
            if (!e || !ts.isIdentifier(e) && !ts.isPropertyAccessExpression(e)) continue;
            const found = this.from(this.symbolOf(ts.isIdentifier(e) ? e : e.name), seen);
            if (found) return found;
        }
        return null;
    }

    private listened(): Map<ts.Symbol, string> {
        if (this.written) return this.written;
        const all = this.written = new Map<ts.Symbol, string>();
        const names = ["addEventListener", "onkeydown", "onkeyup", "onmousemove", "onmousedown", "onmouseup", "onpointerdown", "onpointermove", "onpointerup"];
        for (const at of names.flatMap(name => this.calls.named(name))) {
            const e = ts.isPropertyAccessExpression(at.parent) ? at.parent : at, heard = this.listens(e.parent), on = heard?.on;
            if (!on) continue;
            const f = ts.isFunctionLike(on) ? on : this.functionOf(on);
            if (f) this.writes(f as ts.FunctionLikeDeclaration, heard!.is, all, 2);
        }
        return all;
    }

    /** Puts in `all` what `f` writes of its event, and what the functions that it hands it to do. What it does for it, `this.jump()`, is the game's. */
    private writes(f: ts.FunctionLikeDeclaration, is: string, all: Map<ts.Symbol, string>, deep: number): void {
        const given = new Set(f.parameters.flatMap(p => ts.isIdentifier(p.name) ? [p.name.text] : ts.isObjectBindingPattern(p.name) ? p.name.elements.map(e => e.name.getText()) : []));
        const isEvents = (n: ts.Node): boolean => ts.isIdentifier(n) && given.has(n.text) || n.kind === ts.SyntaxKind.TrueKeyword || n.kind === ts.SyntaxKind.FalseKeyword || !!ts.forEachChild(n, isEvents);
        const put = (e: ts.Expression): void => {
            while (ts.isElementAccessExpression(e) || ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isPropertyAccessExpression(e) && !this.isThis(e.expression)) e = e.expression;
            const symbol = this.symbolOf(ts.isPropertyAccessExpression(e) ? e.name : e);
            if (symbol && !all.has(symbol)) all.set(symbol, is);
        };
        const look = (n: ts.Node): void => {
            if (ts.isBinaryExpression(n) && n.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && n.operatorToken.kind <= ts.SyntaxKind.LastAssignment && isEvents(n)) put(n.left);
            if (ts.isDeleteExpression(n) && isEvents(n)) put(n.expression);
            if (ts.isCallExpression(n) && n.arguments.some(isEvents)) {
                if (ts.isPropertyAccessExpression(n.expression) && /^(?:add|delete|set)$/.test(n.expression.name.text)) put(n.expression.expression);
                const called = deep > 0 ? this.functionOf(n.expression) : undefined;
                if (called) this.writes(called as ts.FunctionLikeDeclaration, is, all, deep - 1);
            }
            ts.forEachChild(n, look);
        };
        if (f.body) look(f.body);
    }

    private isThis(e: ts.Expression): boolean {
        return e.kind === ts.SyntaxKind.ThisKeyword;
    }

    /** The project's function that `e` names. */
    private functionOf(e: ts.Node): ts.SignatureDeclaration | undefined {
        if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "bind") e = e.expression.expression;
        const made = (ts.isIdentifier(e) || ts.isPropertyAccessExpression(e) ? this.symbolOf(ts.isIdentifier(e) ? e : e.name) : undefined)?.valueDeclaration;
        if (!made || made.getSourceFile().isDeclarationFile) return undefined;
        const f = (ts.isVariableDeclaration(made) || ts.isPropertyDeclaration(made)) && made.initializer ? made.initializer : made;
        return ts.isFunctionLike(f) ? f : undefined;
    }

    private symbolOf(n: ts.Node): ts.Symbol | undefined {
        const symbol = this.checker.getSymbolAtLocation(n);
        return symbol && symbol.flags & ts.SymbolFlags.Alias ? this.checker.getAliasedSymbol(symbol) : symbol;
    }
}
