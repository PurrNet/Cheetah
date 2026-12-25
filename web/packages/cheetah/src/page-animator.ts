// The match's animator as the page has it (`hero.anim`, a @view's parameter): a PurrAnimator whose reads answer as the
// last frame showed it, a blend included, from the fields its `view Shown` fills (packages/animator/animator.purr).
// What changes it is the match's (animator.ts).

import { PurrAnimator, type AnimatorController, type AnimatorStateInfo, type AnimatorTransitionInfo } from "./animator.js";
import { boundEntities, type SimulatedHost } from "./authoring.js";
import { PurrError } from "./errors.js";

export const ANIMATED = "Animator.Animated";

const OF: unique symbol = Symbol("purr.animator");
interface PageAnimator extends PurrAnimator {
    readonly [OF]: { readonly host: SimulatedHost; readonly entity: object };
}

/** animator.purr's StateInfo, TransitionInfo and ShownState, the fields read here. */
interface State {
    readonly state: number; readonly fullPathHash: number; readonly shortNameHash: number; readonly tagHash: number;
    readonly normalizedTime: number; readonly length: number; readonly speed: number; readonly speedMultiplier: number; readonly loop: boolean;
}
interface Transition { readonly nameHash: number; readonly normalizedTime: number; readonly duration: number; readonly anyState: boolean }
interface Known { readonly hash: number; readonly pathHash: number; readonly layer: number }

/** Each name's hash asked for, so a read each frame hashes nothing. */
const hashes = new Map<string, number>();
function hashOf(name: string | number): number {
    if (typeof name === "number") return name;
    let hash = hashes.get(name);
    if (hash === undefined) {
        if (hashes.size === 1024) hashes.clear();
        hashes.set(name, hash = PurrAnimator.stringToHash(name));
    }
    return hash;
}

function field<T>(animator: PageAnimator, name: string): T | undefined {
    const { host, entity } = animator[OF];
    return host.componentField(entity, ANIMATED, name) as T | undefined;
}

/** A layer's state, or the one it goes over to: none past its layers or where there is none. */
function stateOf(animator: PageAnimator, layer: number, next: boolean): State | undefined {
    const states = field<readonly State[]>(animator, "shownStates"); // A layer each, then a layer each of the next ones
    const count = states ? states.length / 2 : 0;
    const state = layer >= 0 && layer < count ? states![next ? layer + count : layer] : undefined;
    return state && state.state >= 0 ? state : undefined;
}

function stateInfo(state: State | undefined): AnimatorStateInfo {
    return Object.freeze({
        fullPathHash: state?.fullPathHash ?? 0, shortNameHash: state?.shortNameHash ?? 0, tagHash: state?.tagHash ?? 0,
        normalizedTime: state?.normalizedTime ?? 0, length: state?.length ?? 0, speed: state?.speed ?? 1,
        speedMultiplier: state?.speedMultiplier ?? 1, loop: state?.loop ?? false,
        isName: (name: string) => state !== undefined && (state.shortNameHash === hashOf(name) || state.fullPathHash === hashOf(name)),
        isTag: (tag: string) => state !== undefined && state.tagHash === hashOf(tag),
    });
}

function transitionInfo(transition: Transition | undefined): AnimatorTransitionInfo {
    return Object.freeze({
        userNameHash: transition?.nameHash ?? 0, normalizedTime: transition?.normalizedTime ?? 0, duration: transition?.duration ?? 0,
        anyState: transition?.anyState ?? false,
        isUserName: (name: string) => transition !== undefined && transition.nameHash === hashOf(name),
    });
}

/** A parameter's value, 0 for one the animator hasn't. */
function valueOf(animator: PageAnimator, param: string | number): number {
    const at = field<readonly number[]>(animator, "parameterHashes")?.indexOf(hashOf(param)) ?? -1;
    return at < 0 ? 0 : field<readonly number[]>(animator, "values")?.[at] ?? 0;
}

/** One of the animator's settings, which the match's code alone changes. */
const setting = (name: "speed" | "applyRootMotion", without: unknown): PropertyDescriptor & ThisType<PageAnimator> => ({
    enumerable: true,
    get() { return field(this, name) ?? without; },
    set() {
        throw new PurrError("PWB0015", `The page can't set anim.${name}: the animator is the match's. ` +
            "Change it in a @simulate or @command method that asks for the PurrAnimator.");
    },
});
const read = (get: (this: PageAnimator) => unknown): PropertyDescriptor => ({ enumerable: true, get });

const PAGE_ANIMATOR = Object.create(PurrAnimator.prototype, {
    speed: setting("speed", 1),
    applyRootMotion: setting("applyRootMotion", false),
    layerCount: read(function () { return field<readonly string[]>(this, "layerNames")?.length ?? 0; }),
    parameterCount: read(function () { return field<readonly number[]>(this, "values")?.length ?? 0; }),
    isInitialized: read(function () { return field(this, "speed") !== undefined; }),
    controller: read(function (): AnimatorController | undefined {
        // defineEntity's, whose entity this is
        const { host, entity } = this[OF];
        for (const { def, info } of boundEntities) {
            const slot = info.slots.find(s => s.componentName === ANIMATED);
            if (slot && host.matchesGame(info.game) && host.valuesByName(entity, info.component.name)) return (def.components[slot.key] as PurrAnimator).controller;
        }
        return undefined;
    }),
}) as PageAnimator;
Object.assign(PAGE_ANIMATOR, {
    getFloat(param) { return valueOf(this, param); },
    getBool(param) { return valueOf(this, param) !== 0; },
    getInteger(param) { return Math.trunc(valueOf(this, param)); },
    getLayerWeight(layer) { return layer === 0 ? 1 : field<readonly number[]>(this, "weights")?.[layer] ?? 0; },
    getLayerIndex(name) { return field<readonly string[]>(this, "layerNames")?.indexOf(name) ?? -1; },
    getCurrentStateInfo(layer = 0) { return stateInfo(stateOf(this, layer, false)); },
    getNextStateInfo(layer = 0) { return stateInfo(stateOf(this, layer, true)); },
    getTransitionInfo(layer = 0) {
        return transitionInfo(stateOf(this, layer, true) && field<readonly Transition[]>(this, "shownTransitions")?.[layer]);
    },
    isInTransition(layer = 0) { return stateOf(this, layer, true) !== undefined; },
    hasState(layer, state) {
        const hash = hashOf(state);
        return field<readonly Known[]>(this, "states")?.some(s => s.layer === layer && (s.hash === hash || s.pathHash === hash)) ?? false;
    },
} satisfies Partial<PurrAnimator> & ThisType<PageAnimator>);

const animators = new WeakMap<object, PageAnimator>();

/** An entity's PurrAnimator, the same object for as long as it's there; undefined where it has none. */
export function animatorView(host: SimulatedHost, entity: object): PurrAnimator | undefined {
    if (host.componentField(entity, ANIMATED, "speed") === undefined) return undefined;
    let animator = animators.get(entity);
    if (!animator || animator[OF].host !== host) {
        animators.set(entity, animator = Object.create(PAGE_ANIMATOR, { [OF]: { value: { host, entity } } }) as PageAnimator);
    }
    return animator;
}
