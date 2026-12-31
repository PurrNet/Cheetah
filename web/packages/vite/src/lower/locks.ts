// What the page's bundle locks of the constants outside the classes: the parts of each that the match reads (Outside.reads), which have the
// value there that they had as the game was built. A line that changes one is an error of the build where it's found (changes.ts), and
// one that isn't throws as it runs.

import ts from "@typescript/typescript6";
import type { At } from "./changes.js";
import type { Outside } from "./outside.js";

export interface Lock {
    /** Where the constant's value is written. Without a `start` it's what `of` names after `end`: a static, and one taken out of another. */
    readonly start?: number;
    readonly end: number;
    readonly of: string;
    readonly parts: readonly At[];
}

/** Each constant's, by the file it's in. */
export function locksOf({ reads }: Outside): { readonly file: ts.SourceFile; readonly name: string; readonly lock: Lock }[] {
    return [...reads].flatMap(([{ name, node }, read]) => {
        const all = [...read.values()], parts = all.filter(p => !all.some(o => o.length < p.length && o.every((key, i) => key === p[i]))), file = node.getSourceFile();
        const as = (lock: Lock) => [{ file, name, lock }];
        if (ts.isPropertyDeclaration(node)) { // static readonly LIST = [4, 6]: another list in its place is a change too
            const { name: cls, end } = node.parent as ts.ClassDeclaration;
            return cls ? as({ end, of: cls.text, parts: parts.map(p => [name, ...p]) }) : [];
        }
        if (ts.isBindingElement(node)) return as({ end: ts.findAncestor(node, ts.isVariableStatement)!.end, of: name, parts });
        const value = ts.isExportAssignment(node) ? node.expression : node.initializer!;
        return as({ start: value.getStart(file), end: value.end, of: name, parts });
    });
}
