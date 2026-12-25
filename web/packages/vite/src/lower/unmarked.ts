// A method with no mark runs where another calls it. One that changes the match and that nothing calls never runs, which
// is most often a forgotten @simulate: an error (PTS0015), as every engine's is.

import ts from "@typescript/typescript6";
import { problemAt, type Problem, type SimClass, type SimMethod } from "./model.js";
import type { Tree } from "./tree.js";

/** Calls on an entity or a class that the end of the tick does, which no field shows. */
const PUT_OFF = new Set(["spawn", "destroy", "send", "snap", "setParent", "giveOwnership", "removeOwnership"]);

/** A method and those that override it, which one call may run. */
interface Family {
    readonly top: SimMethod;
    readonly methods: SimMethod[];
}

/** An error for each unmarked method that changes the match and that nothing in `sources` calls. `writes`: whether one
 *  changes what the match keeps, by what the lowering found it to reach. */
export function unmarkedMethods(checker: ts.TypeChecker, all: readonly SimClass[], tree: Tree, sources: readonly ts.SourceFile[],
                                writes: (m: SimMethod) => boolean): Problem[] {
    const families = new Map<SimMethod, Family>();
    const byNode = new Map<ts.Node, Family>();
    const byName = new Map<string, Family[]>();
    for (const cls of all) {
        if (cls.kind !== "simulated") continue;
        for (const m of cls.methods) {
            if (m.kind !== "helper") continue;
            let top = m;
            for (let at = cls.base; at && !m.isStatic; at = at.base) top = at.methods.find(x => x.name === m.name && !x.isStatic) ?? top;
            let family = families.get(top);
            if (!family) {
                families.set(top, family = { top, methods: [] });
                const named = byName.get(m.name) ?? [];
                named.push(family);
                byName.set(m.name, named);
            }
            family.methods.push(m);
            byNode.set(m.node, family);
        }
    }
    const silent = new Set([...families.values()].filter(f => !f.top.isAbstract && !promised(checker, f)
        && f.methods.some(m => !m.isAbstract && writes(m) || putsOff(m, tree, new Set()))));
    if (!silent.size) return [];
    // What a state machine or a behavior tree that nothing runs calls never runs either
    const unrun = new Map<ts.Node, string>();
    for (const cls of all) {
        for (const form of [...cls.behaviorTrees, ...cls.stateMachines]) if (!form.used) unrun.set(form.node, `${cls.name}.${form.name}`);
    }
    const waits = new Map<Family, string>();
    let within: string | undefined;
    const called = (family: Family | undefined, at: ts.Node) => {
        if (family && within) waits.set(family, within);
        // What only calls itself still never runs
        else if (family && !family.methods.some(m => m.node.getSourceFile() === at.getSourceFile() && m.node.pos <= at.pos && at.end <= m.node.end))
            silent.delete(family);
    };
    const visit = (node: ts.Node): void => {
        const form = unrun.get(node);
        if (form) {
            within = form;
            ts.forEachChild(node, visit);
            within = undefined;
            return;
        }
        if (ts.isIdentifier(node) || ts.isStringLiteralLike(node)) {
            const named = byName.get(node.text);
            if (named) {
                const parent = node.parent;
                const symbol = checker.getSymbolAtLocation(node);
                if (ts.isPropertyAccessExpression(parent) && parent.name === node && symbol) {
                    for (const d of symbol.declarations ?? []) called(byNode.get(d), node);
                } else if (ts.isPropertyAccessExpression(parent) && parent.name === node || ts.isElementAccessExpression(parent)
                    || ts.isBindingElement(parent)) {
                    // By its name alone: any of that name may be the one
                    for (const family of named) called(family, node);
                }
            }
        }
        ts.forEachChild(node, visit);
    };
    for (const file of sources) visit(file);
    return [...silent].map(family => {
        const { top } = family, form = waits.get(family);
        return problemAt("PTS0015", top.node.name, form ? `Nothing runs ${form}, which calls ${top.name}, so ${top.name} never runs. Call ${form}.run(this) in a @simulate method.`
            : `Nothing calls ${top.name}, so it never runs. ` + (couldBeMarked(top) ? "Mark it @simulate to run it every tick."
            : "Call it from a @simulate, @on or @command method" + (top.returns.k === "void" && !top.isStatic ? ", or mark it @command for a player to send." : ".")));
    });
}

/** Only an entity's own parts are given to a method a tick runs: one that asks for a value waits for a caller. */
function couldBeMarked(m: SimMethod): boolean {
    return !m.isAsync && m.returns.k === "void" && m.params.every(p => p.component || p.type.k === "physicsComp" || p.type.k === "animator");
}

/** An interface its class implements asks for it: the call may be on the interface. */
function promised(checker: ts.TypeChecker, family: Family): boolean {
    return family.methods.some(m => m.owner.node.heritageClauses?.some(h => h.token === ts.SyntaxKind.ImplementsKeyword
        && h.types.some(t => checker.getTypeAtLocation(t).getProperty(m.name))));
}

/** The method, or one it calls on `this`, spawns, destroys, sends or hands something over. */
function putsOff(m: SimMethod, tree: Tree, seen: Set<SimMethod>): boolean {
    if (seen.has(m)) return false;
    seen.add(m);
    const visit = (n: ts.Node): boolean => {
        if (ts.isCallExpression(n)) {
            // What a View shows is the page's
            if (ts.isIdentifier(n.expression) && n.expression.text === "View") return false;
            if (ts.isPropertyAccessExpression(n.expression)) {
                const name = n.expression.name.text;
                const own = n.expression.expression.kind === ts.SyntaxKind.ThisKeyword ? tree.method(name, m.owner, m.isStatic) : undefined;
                if (own ? putsOff(own, tree, seen) : PUT_OFF.has(name)) return true;
            }
        }
        return !!ts.forEachChild(n, c => visit(c) || undefined);
    };
    return !!m.node.body && visit(m.node.body);
}
