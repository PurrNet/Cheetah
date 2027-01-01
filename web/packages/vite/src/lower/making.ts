// What makes an object of a simulated class: its constructor, and the starts of its fields that aren't constants. They run as
// JavaScript runs them: the constructor of the class above, then the class's own fields in the order they're written, then the
// parameters that are fields, then the constructor's body. A class whose fields all start at constants and that has no
// constructor, nor a class above it with one, needs none of this: its component starts so by itself.

import ts from "@typescript/typescript6";
import type { Classes } from "./classes.js";
import { Constants } from "./constants.js";
import type { Begins, Problem, SimClass, SimEntity, SimField, SimMethod } from "./model.js";
import { VOID } from "./model.js";
import { handedType } from "./params.js";

/** The name a constructor has among its class's methods. */
export const CONSTRUCTOR = "constructor";

/** The constructor that an object of `cls` is made by: its own, or the nearest above it. */
export function makerOf(cls: SimClass | null): SimMethod | undefined {
    for (let at = cls; at; at = at.base) {
        const own = at.methods.find(m => m.begins);
        if (own) return own;
    }
    return undefined;
}

/**
 * The constructors that a spawn of `entity` runs, one for each class it has, in the order defineEntity has them. `last`:
 * the class whose `new` or `spawn` makes it, which comes after the others, so that what it sets is how the entity starts.
 */
export function makersOf(entity: SimEntity, last?: SimClass): { readonly cls: SimClass; readonly maker: SimMethod }[] {
    const all = entity.slots.flatMap(slot => {
        const maker = slot.kind === "simulated" ? makerOf(slot.cls) : undefined;
        return maker && slot.kind === "simulated" ? [{ cls: slot.cls, maker }] : [];
    });
    return last ? [...all.filter(m => m.cls !== last), ...all.filter(m => m.cls === last)] : all;
}

/** The constructor in the game's code whose parameters `maker`'s are: its own, or the one above that it hands its values to. */
export function writtenOf(maker: SimMethod): ts.ConstructorDeclaration | undefined {
    return writerOf(maker)?.begins!.written ?? undefined;
}

/** ...and the class's method that it is. */
export function writerOf(maker: SimMethod): SimMethod | undefined {
    for (let at: SimMethod | undefined = maker; at; at = makerOf(at.owner.base)) if (at.begins!.written) return at;
    return undefined;
}

/** The code of `maker` itself, in the order it runs, but for its parameters' defaults: the fields' starts and the body. */
export function partsOf(maker: SimMethod): ts.Node[] {
    const { starts, written } = maker.begins!;
    return [...starts.flatMap(s => s.field.node.initializer ?? []), ...written?.body ? [written.body] : []];
}

/** The simulated class of a field that `declared` declares: a property, or a constructor's parameter that is one. */
export function classOfField(declared: ts.Node | undefined): ts.ClassDeclaration | undefined {
    if (!declared) return undefined;
    const cls = ts.isPropertyDeclaration(declared) ? declared.parent : ts.isParameter(declared) && ts.isConstructorDeclaration(declared.parent)
        && ts.getModifiers(declared)?.length ? declared.parent.parent : undefined;
    return cls && ts.isClassDeclaration(cls) ? cls : undefined;
}

/** Whether a class's fields are set to their starts one by one as JavaScript has it since 2022, `x: i32;` too, and before the parameters that are fields. */
export function definesFields({ useDefineForClassFields, target }: ts.CompilerOptions): boolean {
    return useDefineForClassFields ?? (target === undefined || target >= ts.ScriptTarget.ES2022);
}

/**
 * Says which starts each class's constructor works out, and gives one to a class that has none written and needs it: a field
 * of it starts at what isn't known before the match (`shots = this.barrels * 2`), or a class above it has one.
 */
export function addConstructors(classes: Classes): void {
    const { defines } = classes;
    const said: Problem[] = [], constants = new Constants(classes, said);
    const worked = (field: SimField): boolean => {
        said.length = 0;
        constants.constant(field.node.initializer!, field.type);
        return said.some(p => p.code === "PTS0002");
    };
    const depth = (c: SimClass) => { let n = 0; for (let at = c.base; at; at = at.base) n++; return n; };
    for (const cls of [...classes.all].sort((a, b) => depth(a) - depth(b))) {
        if (cls.kind !== "simulated" || cls.nativeOnly) continue;
        const above = makerOf(cls.base);
        const own = [...cls.fields.map(field => ({ field, owner: cls })), ...cls.again ?? []].sort((a, b) => a.field.node.pos - b.field.node.pos)
            .filter(({ field: { node } }) => ts.isPropertyDeclaration(node) && !(ts.getCombinedModifierFlags(node) & (ts.ModifierFlags.Ambient | ts.ModifierFlags.Abstract)));
        for (const { field } of own) if (field.node.initializer && worked(field)) field.worked = true;
        // The first that is worked out may read the ones after it, which have nothing yet
        const from = above ? 0 : own.findIndex(f => f.field.worked);
        const starts = own.filter(({ field, owner }, i) => (from >= 0 && i >= from || owner !== cls) && (field.node.initializer || defines))
            .map(({ field, owner }) => ({ field, owner, value: field.node.initializer && !field.worked ? constants.constant(field.node.initializer, field.type) : null }));
        const written = cls.methods.find(m => m.begins);
        if (written) {
            written.begins!.starts.push(...starts);
            written.begins!.keptFirst = !defines;
        } else if (starts.length) {
            const begins: Begins = { written: null, starts, kept: [], keptFirst: !defines };
            cls.methods.push({
                // (It hands on what it's given. What lowers a method reads its declaration's name and body: this one has none)
                name: CONSTRUCTOR, node: cls.node as unknown as ts.MethodDeclaration, owner: cls, kind: "helper", isStatic: false, begins, event: null, eventOf: null,
                verified: false, withOwnership: false, isAsync: false, sender: null, returns: VOID, doc: "", purr: classes.functions.method(cls, CONSTRUCTOR, false),
                params: above?.params.map(p => ({ name: p.name, node: p.node, type: handedType(p), ...(p.loose ? { loose: true as const } : {}) })) ?? [],
                after: [], before: [], isAbstract: false,
            });
        }
    }
}

/** The constructors that `n` runs: `new Enemy(3)` and `Enemy.spawn({ ... })`, with those of its entity's other classes, `Crate.spawn()`, and `super(speed)` in one. */
export function begunBy(n: ts.Node, checker: ts.TypeChecker, classes: Classes): readonly SimMethod[] {
    const of = (cls: SimClass | null): readonly SimMethod[] => {
        const whole = cls ? classes.entitiesOf(cls) : [], maker = makerOf(cls);
        return whole.length === 1 ? makersOf(whole[0]!, cls!).map(m => m.maker) : maker ? [maker] : [];
    };
    if (ts.isNewExpression(n)) return of(simulated(classes.classOf(checker.getSymbolAtLocation(n.expression))));
    if (!ts.isCallExpression(n)) return [];
    if (n.expression.kind === ts.SyntaxKind.SuperKeyword) {
        let around: ts.Node = n;
        while (around.parent && !ts.isClassLike(around)) around = around.parent;
        const maker = makerOf(simulated(classes.byNode.get(around as ts.ClassDeclaration))?.base ?? null);
        return maker ? [maker] : [];
    }
    if (!ts.isPropertyAccessExpression(n.expression) || n.expression.name.text !== "spawn") return [];
    const symbol = checker.getSymbolAtLocation(n.expression.expression), entity = classes.entityOf(symbol);
    return entity ? makersOf(entity).map(m => m.maker) : of(simulated(classes.classOf(symbol)));
}

function simulated(cls: SimClass | undefined): SimClass | null {
    return cls?.kind === "simulated" ? cls : null;
}

/** Whether `n` sets where something is, or how it's turned or how big it is. */
export function setsPose(n: ts.Node): boolean {
    const left = ts.isBinaryExpression(n) && n.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && n.operatorToken.kind <= ts.SyntaxKind.LastAssignment ? n.left
        : ts.isPrefixUnaryExpression(n) || ts.isPostfixUnaryExpression(n) ? n.operand : undefined;
    for (let at = left; at; at = ts.isPropertyAccessExpression(at) || ts.isNonNullExpression(at) || ts.isParenthesizedExpression(at) ? at.expression : undefined) {
        if (ts.isPropertyAccessExpression(at) && /^(?:position|rotation|angle|localPosition|localRotation|localScale)$/.test(at.name.text)) return true;
    }
    return false;
}

/** The fields of `cls` alone that its constructor sets, and that are nothing until it does: a constant in its component otherwise. */
export function emptyUntilMade(cls: SimClass): SimField[] {
    return cls.methods.find(m => m.begins)?.begins!.starts.filter(s => s.value !== null && s.owner === cls).map(s => s.field) ?? [];
}
