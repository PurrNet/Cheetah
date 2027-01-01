// What a call hands a method: a value for each parameter, or none for one it leaves out (`hit(by?: i32)`, `hit(by: i32 = 1)`),
// which Purr's `T?` says. A default is worked out in the method, as JavaScript does: at each call that needs it, after every
// value the call gives. Methods that stand in for each other are called through one signature.

import { sameType, type PType, type SimMethod, type SimParam } from "./model.js";
import { leftOut, valueOf } from "./maybe.js";
import type { Tree } from "./tree.js";

/** What a call hands over in one place. `of`: the method's own parameter, null where only another class's has one there. */
export interface Hand {
    readonly name: string;
    readonly type: PType;
    readonly of: SimParam | null;
}

/** What a call hands `p`: none where it leaves it out. */
export function handedType(p: SimParam): PType {
    return p.given ?? p.type;
}

/** The fewest values a call of `method` gives. */
export function leastGiven(params: readonly SimParam[]): number {
    let least = params.length;
    while (least > 0 && params[least - 1]!.loose) least--;
    return least;
}

/** What `a` and `b` can both be handed as: null where nothing is. */
function wider(a: PType, b: PType): PType | null {
    if (sameType(a, b)) return a;
    return sameType(valueOf(a), valueOf(b)) ? a.k === "maybe" ? a : b : null;
}

/** The methods that stand in for one, the topmost's first, and for each place the first that has a parameter there, and what all that do can be handed: null for nothing. */
interface Standing {
    readonly all: readonly SimMethod[];
    readonly places: readonly { readonly first: SimParam; readonly type: PType | null }[];
}

/** Of the topmost method: looked for once, as every call of any of them asks. */
const standing = new WeakMap<Tree, Map<SimMethod, Standing>>();

/** The method `name` of each class that stands in for the same one. */
function standingIn(tree: Tree, method: SimMethod): Standing {
    const own = (cls: SimMethod["owner"]) => cls.methods.find(m => m.name === method.name && !m.isStatic && m.kind === "helper");
    const isAlone = method.isStatic || method.kind !== "helper" || method.owner.kind === "plain" || !!method.begins;
    let root = method;
    if (!isAlone) for (let at = method.owner.base; at; at = at.base) root = own(at) ?? root;
    let roots = standing.get(tree);
    if (!roots) standing.set(tree, roots = new Map());
    let found = roots.get(root);
    if (!found) {
        const all = isAlone ? [method] : tree.subtree(root.owner).flatMap(cls => own(cls) ?? []), most = Math.max(...all.map(m => m.params.length));
        roots.set(root, found = { all, places: Array.from({ length: most }, (_, i) => {
            const those = all.flatMap(m => m.params[i] ?? []), first = those[0]!;
            return { first, type: those.reduce<PType | null>((type, p) => type && wider(type, handedType(p)), handedType(first)) };
        }) });
    }
    return found;
}

/** What every call of `method`, or of one that stands in for it, hands over. */
export function handsOf(tree: Tree, method: SimMethod): Hand[] {
    return standingIn(tree, method).places.map(({ first, type }, i): Hand => {
        const own = method.params[i] ?? null, left = own ? null : leftOut(first.type);
        return { name: own?.name ?? `purrMore${i}`, type: (own ? type : type && left && wider(left, type)) ?? handedType(own ?? first), of: own };
    });
}

/** The parameter of `method` that needs a value where a call may leave it out: a call goes by the method above it, which says so. */
export function neededBelow(tree: Tree, method: SimMethod): { readonly needs: SimParam; readonly above: SimMethod } | null {
    for (const above of standingIn(tree, method).all) {
        if (above === method || !tree.isUnder(method.owner, above.owner)) continue;
        const needs = method.params.find((p, i) => !p.loose && above.params[i]?.loose);
        if (needs) return { needs, above };
    }
    return null;
}
