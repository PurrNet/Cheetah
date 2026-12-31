// A field that a class declares again: `hp: i32 = 3` in a class under one that has an hp. An object has one field of a name in
// JavaScript, which starts as the class above says and is given the start of the class under it once the constructor above has run.

import ts from "@typescript/typescript6";
import type { PType, SimClass, SimField, SimPlain } from "./model.js";
import { valueOf } from "./maybe.js";
import { sameKept } from "./model.js";

const single = new WeakSet<ts.TypeChecker>();

/** `checker`, with one symbol for a field that several classes of a line declare: the one of the class highest up. */
export function oneField(checker: ts.TypeChecker): ts.TypeChecker {
    if (single.has(checker)) return checker;
    single.add(checker);
    const symbolAt = checker.getSymbolAtLocation.bind(checker), firsts = new WeakMap<ts.Node, ts.Symbol | null>();
    checker.getSymbolAtLocation = node => {
        const symbol = symbolAt(node), made = symbol?.valueDeclaration;
        if (!made || !isField(made)) return symbol;
        let first = firsts.get(made);
        if (first === undefined) firsts.set(made, first = firstOf(made, symbol!.name, checker, symbolAt));
        return first ?? symbol;
    };
    return checker;
}

/** Whether `made` declares a field of a class's objects: a property, or a constructor's parameter that is one. */
function isField(made: ts.Declaration): made is ts.PropertyDeclaration | ts.ParameterPropertyDeclaration {
    return ts.isPropertyDeclaration(made) ? !(ts.getCombinedModifierFlags(made) & ts.ModifierFlags.Static) : ts.isParameterPropertyDeclaration(made, made.parent);
}

/** The field `name` of the highest class above the one that `made` is in: null where none above has it. */
function firstOf(made: ts.PropertyDeclaration | ts.ParameterPropertyDeclaration, name: string, checker: ts.TypeChecker, symbolAt: ts.TypeChecker["getSymbolAtLocation"]): ts.Symbol | null {
    const classAbove = (of: ts.ClassLikeDeclaration): ts.ClassLikeDeclaration | null => {
        const written = of.heritageClauses?.find(h => h.token === ts.SyntaxKind.ExtendsKeyword)?.types[0]?.expression, named = written && symbolAt(written);
        const at = (named && named.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(named) : named)?.valueDeclaration;
        return at && ts.isClassLike(at) ? at : null;
    };
    let first: ts.Symbol | null = null;
    const seen = new Set<ts.Node>();
    for (let at = classAbove((ts.isPropertyDeclaration(made) ? made.parent : made.parent.parent) as ts.ClassLikeDeclaration); at && !seen.has(at); at = classAbove(at)) {
        seen.add(at);
        const field = (at as { symbol?: ts.Symbol }).symbol?.members?.get(name as ts.__String);
        if (field?.valueDeclaration && isField(field.valueDeclaration)) first = field;
    }
    return first;
}

/** The field `name` of the nearest class above `cls` that has one, whatever it is there. */
export function fieldAbove(cls: SimClass, name: string): { readonly owner: SimClass; readonly field: SimField | undefined; readonly isLocal: boolean } | null {
    for (let owner = cls.base; owner; owner = owner.base) {
        const field = owner.fields.find(f => f.name === name), isLocal = owner.locals.includes(name);
        if (field || isLocal || owner.statics.some(f => f.name === name)) return { owner, field, isLocal };
    }
    return null;
}

/** What the field `name` is in the classes above `plain`, which one struct holds with it. */
export function typeAbove(plain: SimPlain, name: string): PType | undefined {
    return plain.above?.has.has(name) ? plain.struct.fields.find(f => f.name === name)?.type : undefined;
}

/** Whether the start that `node` gives a field of `cls`'s objects is worked out as each is made. */
export function isWorked(cls: SimClass | undefined, node: ts.PropertyDeclaration): boolean {
    return !!cls && (cls.fields.some(f => f.node === node && f.worked) || !!cls.again?.some(({ field }) => field.node === node && field.worked));
}

/** Whether a field that is `held` may be declared again as `own`: the same, or a class under the one it is. TypeScript then knows which at each use. */
export function isNarrower(own: PType, held: PType): boolean {
    if (sameKept(own, held)) return true;
    if (own.k === "maybe" && (held.k !== "maybe" || own.none !== held.none)) return false;
    const [a, b] = [valueOf(own), valueOf(held)];
    if (a.k !== "entity" || b.k !== "entity" || own.k !== held.k) return false;
    for (let at = a.of ?? null; at; at = at.base) if (at === b.of) return true;
    return !b.of;
}
