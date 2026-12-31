// What the page reads as undefined. The match keeps only that a place has no value, and TypeScript has two words for it:
// `aim?: Vec3` is undefined then, and `aim: Vec3 | null` is null. The page's reader knows a place by its type's name and
// its field's, as the game's schema has them, and gives null unless it's named here.

import ts from "@typescript/typescript6";
import type { Classes } from "./classes.js";
import { noneIn, type None } from "./maybe.js";
import { purrWord, schemaName, viewCallEvent, viewCallRoot, type Shown } from "./model.js";

/** The fields that are undefined where they have no value, by their type's name in the game's schema. */
export type Unset = Readonly<Record<string, readonly string[]>>;

export function unsetOf(checker: ts.TypeChecker, classes: Classes, shown: readonly Shown[]): Unset {
    const found: Record<string, string[]> = {};
    const add = (type: string, field: string, none: None | null) => {
        if (none === "undefined" || none === "either") (found[type] ??= []).push(field);
    };
    const at = (node: ts.Node) => noneIn(checker.getTypeAtLocation(ts.isPropertyDeclaration(node) || ts.isPropertySignature(node) || ts.isParameter(node) ? node.name : node))
        ?? (classes.nones.onPage(node) ? "undefined" : null);
    for (const struct of new Set(classes.structs.values())) {
        if (!struct.own) for (const f of struct.fields) add(struct.name, schemaName(purrWord(f.name)), at(f.node));
    }
    for (const cls of classes.all) {
        for (const f of cls.fields) add(cls.name, schemaName(f.purr), at(f.node));
        for (const f of cls.statics) add(cls.staticsName, schemaName(f.purr), at(f.node));
        for (const m of cls.methods) {
            if (m.kind === "viewCall" && viewCallRoot(m) === m) {
                // (one with a default always has a value: the match works it out)
                m.params.forEach((p, i) => p.start || add(viewCallEvent(m).event, `a${i}`, at(p.node)));
            } else if (m.kind === "worker") {
                const made = checker.getSignatureFromDeclaration(m.node)?.getReturnType();
                add(`${m.purr}.result`, "value", noneIn(made && checker.getAwaitedType(made) || checker.getVoidType()));
            } else if (m.kind === "local" && m.changedField) {
                const none = at(m.changedField.field.node);
                add(m.event!, "old", none);
                add(m.event!, "value", none);
            }
        }
    }
    for (const s of shown) for (const f of s.fields) add(s.event, f.name, f.none);
    return found;
}
