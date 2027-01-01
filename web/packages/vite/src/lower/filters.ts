// What a `@shouldPredict` method can't do. It says whether a player's machine predicts an object, asked at the start of each run
// of predicted ticks, so it only reads the match: it changes nothing, sends nothing, rolls nothing and doesn't wait. It may log,
// which changes nothing. What is found here is said in the words of the line. What the methods it calls do is looked for in them, each as what it calls
// (Writer.filterReach), and purrc checks the Purr of them all again.

import ts from "@typescript/typescript6";
import type { Classes } from "./classes.js";
import { ownName } from "./classes.js";
import { writes } from "./effects.js";
import { fullName, isHarmless } from "./harmless.js";
import { CHANGES, type Helpers } from "./helpers.js";

/** Cheetah's members that change the match, start something or roll, by their full names. Those that change what they're called on alone (a list's push) are in CHANGES. */
const ACTS: Readonly<Record<string, string>> = {
    Simulated: "destroy giveOwnership removeOwnership send setParent snap spawn",
    EntityHandle: "destroy giveOwnership removeOwnership send snap",
    Entity: "setParent",
    DefinedEntity: "spawn",
    Match: "finish nextTick send wait",
    Math: "random",
    BehaviorTree: "reset run",
    Chunks: "attach removeViewer setViewer",
    Navigation: "removeObstacle setGround setLinks setObstacle",
    PurrAnimator: "crossFade crossFadeInFixedTime play rebind resetTrigger setBool setFloat setInteger setLayerWeight setTrigger",
    PurrMeshCollider: "clear set",
    PurrNavMeshAgent: "activateCurrentOffMeshLink completeOffMeshLink move resetPath setDestination warp",
    Visibility: "createGroup destroyGroup resetComponent set setComponent setGroup",
    Physics2D: "distanceJoint fixedJoint hingeJoint ignoreCollision motorJoint sliderJoint wheelJoint",
    "Physics2D.TilemapCollider": "setSolid",
    Physics3D: "ballJoint distanceJoint fixedJoint hingeJoint ignoreCollision sliderJoint wheelJoint",
    "Physics3D.CharacterController": "move simpleMove",
    "Physics3D.WheelCollider": "configureVehicleSubsteps resetSprungMasses",
};

/** Each of them, for the test that there is one (web/tests/effects_coverage.mjs). */
export const actingNames: readonly string[] = Object.entries(ACTS).flatMap(([type, names]) => names.split(" ").map(name => `${type}.${name}`));
const acting = new Set(actingNames);

/** What a line does that only code of a tick can, where it's written: "change hp", "call this.send". `fix`: what to write, where that isn't the same line in a tick. */
export interface Act {
    readonly node: ts.Node;
    readonly does: string;
    readonly fix?: string;
}

/** The first of `node`'s own: a statement inside it is asked by itself, but for a function's that it hands on. */
export function actIn(node: ts.Node, checker: ts.TypeChecker, classes: Classes, helpers: Helpers): Act | null {
    const look = (n: ts.Node): Act | null => {
        if (ts.isTypeNode(n) || n !== node && ts.isStatement(n) && !ts.isFunctionLike(n.parent)) return null;
        return actOf(n, checker, classes, helpers) ?? ts.forEachChild(n, c => look(c) ?? undefined) ?? null;
    };
    return look(node);
}

/** Whether a place is in what the method made for itself: `const mesh = new Geometry.Mesh(); mesh.vertices = ...`. */
function isItsOwn(place: ts.Expression, checker: ts.TypeChecker): boolean {
    let at = place;
    while (ts.isPropertyAccessExpression(at) || ts.isElementAccessExpression(at) || ts.isParenthesizedExpression(at) || ts.isNonNullExpression(at) || ts.isAsExpression(at)) at = at.expression;
    const made = at !== place && ts.isIdentifier(at) ? checker.getSymbolAtLocation(at)?.valueDeclaration : undefined;
    if (!made || !ts.isVariableDeclaration(made) || !made.initializer) return false;
    if (ts.isNewExpression(made.initializer)) return true;
    const type = checker.getTypeAtLocation(at).getSymbol()?.declarations?.[0]; // What a method gives of these is a copy
    return ts.isCallExpression(made.initializer) && !!type && ["Geometry.Mesh", "Navigation.NavMesh"].includes(fullName(type) ?? "");
}

/** A member's full name, with the object's that holds it: `Match.send`, `Simulated.spawn`. */
function memberName(declaration: ts.Node | undefined): string | null {
    if (!declaration || fullName(declaration) === null) return null; // One of the game's own
    const names: string[] = [];
    for (let at = declaration; !ts.isSourceFile(at); at = at.parent) {
        if ((ts.isFunctionLike(at) || ts.isClassLike(at) || ts.isInterfaceDeclaration(at) || ts.isModuleDeclaration(at) || ts.isPropertySignature(at) || ts.isVariableDeclaration(at)) && at.name) {
            names.unshift(at.name.getText());
        }
    }
    return names.join(".");
}

/** What the match's log has before a console method's text: it has one kind of line. */
const LOGS: Readonly<Record<string, string>> = { log: "", info: "", debug: "", warn: "Warning: ", error: "Error: " };

/** `console.log(...)` and its like, which a `@shouldPredict` method may call: what goes before its text. Null for any other. */
export function logOf(n: ts.Node, checker: ts.TypeChecker): string | null {
    if (!ts.isCallExpression(n) || !ts.isPropertyAccessExpression(n.expression) || !isConsole(n.expression.expression, checker)) return null;
    return Object.hasOwn(LOGS, n.expression.name.text) ? LOGS[n.expression.name.text]! : null;
}

/** JavaScript's own console, not something of the game's by that name. */
export function isConsole(n: ts.Node, checker: ts.TypeChecker): boolean {
    return ts.isIdentifier(n) && n.text === "console" && !!checker.getSymbolAtLocation(n)?.declarations?.every(d => d.getSourceFile().isDeclarationFile);
}

function actOf(n: ts.Node, checker: ts.TypeChecker, classes: Classes, helpers: Helpers): Act | null {
    const changedOf = (place: ts.Expression): string | null => isItsOwn(place, checker) ? null : helpers.matchField(place);
    const written = writes(n), changed = written && changedOf(written);
    if (changed) return { node: n, does: `change ${changed}` };
    if (ts.isAwaitExpression(n)) return { node: n, does: "wait", fix: "It's asked again and again, so read how things are now." };
    if (ts.isNewExpression(n)) {
        const made = classes.classOf(checker.getSymbolAtLocation(n.expression));
        return made?.kind === "simulated" ? { node: n, does: `make ${/^[aeiou]/i.test(made.name) ? "an" : "a"} ${made.name}` } : null;
    }
    if (!ts.isCallExpression(n)) return null;
    const callee = n.expression, does = `call ${callee.getText().replace(/\s+/g, "")}`;
    if (ts.isIdentifier(callee)) return ownName(checker, checker.getSymbolAtLocation(callee)) === "View" ? { node: n, does, fix: "Show it from a @simulate or @view method." } : null;
    if (!ts.isPropertyAccessExpression(callee)) return null;
    const on = callee.expression;
    const name = memberName(checker.getResolvedSignature(n)?.declaration);
    if (name && acting.has(name)) {
        return { node: n, does, ...(name === "Math.random" ? { fix: "Roll in a @simulate method, and keep the number in a field." }
            : name === "Match.wait" || name === "Match.nextTick" ? { fix: "It's asked again and again, so read how things are now." } : {}) };
    }
    const changes = classes.plainMethod(callee.name) ? classes.plainCallChanges(callee.name) : CHANGES.has(callee.name.text) && !isHarmless(checker, n);
    const field = changes ? changedOf(on) : null;
    return field ? { node: n, does: `change ${field}` } : null;
}
