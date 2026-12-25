// Deterministic match animator surface (`packages/animator`, `Animator.Animated`).
// Attach to an entity with `defineEntity({ anim: new PurrAnimator(), ... })` and access in simulated methods
// as a sibling parameter (`@simulate drive(anim: PurrAnimator)`).

import { PHYSICS_COMPONENT, type PhysicsComponent } from "./authoring.js";
import type { f32, i32 } from "./math.js";
import { simulatedOnly } from "./simulated-only.js";

/** Snapshot of a layer's current or next state on a `PurrAnimator` (`Animator.StateInfo`). */
export interface AnimatorStateInfo {
    readonly fullPathHash: i32;
    readonly shortNameHash: i32;
    readonly normalizedTime: f32;
    readonly length: f32;
    readonly speed: f32;
    readonly speedMultiplier: f32;
    readonly tagHash: i32;
    readonly loop: boolean;
    isName(name: string): boolean;
    isTag(tag: string): boolean;
}

/** Snapshot of an active transition on a `PurrAnimator` (`Animator.TransitionInfo`). */
export interface AnimatorTransitionInfo {
    readonly userNameHash: i32;
    readonly normalizedTime: f32;
    /** How long it takes, in seconds. */
    readonly duration: f32;
    readonly anyState: boolean;
    isUserName(name: string): boolean;
}

export type AnimatorParamKind = "float" | "int" | "bool" | "trigger";

export type AnimatorParamDef =
    | AnimatorParamKind
    | {
        readonly type: AnimatorParamKind;
        readonly default?: f32 | i32 | boolean;
    };

export interface AnimatorClipEventDef {
    /** Seconds into the state/clip when the event fires. */
    readonly time: f32;
    /** MatchEvent class to dispatch when this time is crossed. */
    readonly event: abstract new (...args: never[]) => unknown;
    readonly float?: f32;
    readonly int?: i32;
    readonly string?: string;
}

export interface AnimatorBlend1DChildDef {
    /** Parameter threshold where this child has full weight. */
    readonly threshold: f32;
    /** Optional clip name when paired with a `.glb`/`.gltf` clip source. */
    readonly clip?: string;
    /** Duration in seconds (default `1`, or sampled from GLB clip). */
    readonly duration?: f32;
    /** Whether this child clip loops (default `true`). */
    readonly loop?: boolean;
    /** Playback time scale multiplier (default `1`). */
    readonly speed?: f32;
    /** Clip events fired when playback crosses their timestamps. */
    readonly events?: readonly AnimatorClipEventDef[];
}

export interface AnimatorBlend1DDef {
    /** Name of a declared float parameter driving the 1D blend tree. */
    readonly parameter: string;
    /** Children blended by `parameter` (sorted ascending by `threshold`). */
    readonly children: readonly AnimatorBlend1DChildDef[];
}

export interface AnimatorStateDef {
    /** Duration in seconds (default `1`). */
    readonly duration?: f32;
    /** Whether the state loops (default `false`). */
    readonly loop?: boolean;
    /** Playback speed multiplier (default `1`). */
    readonly speed?: f32;
    /** Optional tag tested by `stateInfo.isTag(...)`. */
    readonly tag?: string;
    /** Optional clip name when paired with a `.glb`/`.gltf` clip source. */
    readonly clip?: string;
    /** Clip events fired when playback crosses their timestamps. */
    readonly events?: readonly AnimatorClipEventDef[];
    /** Optional 1D blend tree driving this state's motion instead of a single clip. */
    readonly blend1D?: AnimatorBlend1DDef;
}

export type AnimatorConditionOp = ">" | ">=" | "<" | "<=" | "==" | "!=";

/** Condition clause: `"triggerOrBool"`, `"!bool"`, or `["param", op, value]`. */
export type AnimatorConditionDef =
    | string
    | readonly [string, AnimatorConditionOp, f32 | i32 | boolean];

export interface AnimatorTransitionDef {
    /** Source state name, or `"*"` for Any State. */
    readonly from: string;
    /** Destination state name, or `"Exit"` to exit the layer/sub-state machine. */
    readonly to: string;
    /** All conditions that must hold for the transition to fire. */
    readonly when?: readonly AnimatorConditionDef[];
    /** Transition blend duration in seconds (default `0`). */
    readonly duration?: f32;
    /** When `true` (default), `duration` is seconds; when `false`, normalized to source length. */
    readonly fixedDuration?: boolean;
    /** Optional normalized exit time (e.g. `1.0` to transition at end of state). */
    readonly exitTime?: f32;
    /** Normalized offset into the destination state (default `0`). */
    readonly offset?: f32;
    /** For `"*"` (Any State) transitions, whether the state can transition to itself (default `false`). */
    readonly canTransitionToSelf?: boolean;
    /** Optional user name tested by `transitionInfo.isUserName(...)`. */
    readonly name?: string;
}

export interface AnimatorLayerDef {
    /** Layer name (default `"Base"` for layer 0, or `"LayerN"`). */
    readonly name?: string;
    /** Layer weight (default `1` for base layer, `1` for additional layers unless specified). */
    readonly weight?: f32;
    /** Blending mode: `"override"` (default) or `"additive"`. */
    readonly blending?: "override" | "additive";
    /** Default initial state name (defaults to the first state in `states`). */
    readonly initial?: string;
    /** States in this layer, keyed by state name. */
    readonly states: Readonly<Record<string, AnimatorStateDef>>;
    /** Transitions between states (or from `"*"` for Any State). */
    readonly transitions?: readonly AnimatorTransitionDef[];
}

export interface AnimatorControllerDef {
    /** Optional path to a `.glb`/`.gltf` file supplying clip tracks. */
    readonly clips?: string;
    /** Declared animator parameters keyed by name. */
    readonly params?: Readonly<Record<string, AnimatorParamDef>>;
    /** Animator layers (at least one). */
    readonly layers: readonly AnimatorLayerDef[];
}

/** Deterministic animator controller baked at build time by `@purrnet/vite` into `Animator.Controller`. */
export class AnimatorController {
    readonly definition: AnimatorControllerDef;

    private constructor(definition: AnimatorControllerDef) {
        this.definition = definition;
    }

    /** Declares a deterministic state machine controller to pass into `new PurrAnimator({ controller })`. */
    static define(definition: AnimatorControllerDef): AnimatorController {
        return new AnimatorController(definition);
    }
}

export interface PurrAnimatorOptions {
    /** Controller defined with `AnimatorController.define({ ... })`. */
    readonly controller?: AnimatorController | undefined;
    /** Whether root motion is applied (default `false`). */
    readonly applyRootMotion?: boolean;
    /** Playback speed multiplier (default `1`). */
    readonly speed?: f32;
}

/** Deterministic match animator (`Animator.Animated`). */
export class PurrAnimator implements PhysicsComponent<PurrAnimatorOptions> {
    readonly [PHYSICS_COMPONENT] = "Animator.Animated";
    declare readonly __override?: PurrAnimatorOptions;
    readonly controller: AnimatorController | undefined;
    applyRootMotion: boolean;
    speed: f32;
    readonly layerCount: i32 = 0;
    readonly parameterCount: i32 = 0;
    readonly isInitialized: boolean = true;

    constructor(options: PurrAnimatorOptions = {}) {
        this.controller = options.controller;
        this.applyRootMotion = options.applyRootMotion ?? false;
        this.speed = options.speed ?? 1;
    }

    /** CRC-32 hash matching Unity's `Animator.StringToHash` and `packages/animator`. */
    static stringToHash(name: string): i32 {
        const bytes = new TextEncoder().encode(name);
        let crc = 0xFFFFFFFF;
        for (const b of bytes) {
            crc ^= b;
            for (let k = 0; k < 8; k++) {
                crc = (crc & 1) !== 0 ? (crc >>> 1) ^ 0xEDB88320 : crc >>> 1;
            }
        }
        return (~crc) | 0;
    }

    getFloat(_param: string | i32): f32 { throw simulatedOnly("PurrAnimator.getFloat(...)"); }
    getBool(_param: string | i32): boolean { throw simulatedOnly("PurrAnimator.getBool(...)"); }
    getInteger(_param: string | i32): i32 { throw simulatedOnly("PurrAnimator.getInteger(...)"); }

    setFloat(_param: string | i32, _value: f32, _dampTime?: f32, _deltaTime?: f32): void { throw simulatedOnly("PurrAnimator.setFloat(...)"); }
    setBool(_param: string | i32, _value: boolean): void { throw simulatedOnly("PurrAnimator.setBool(...)"); }
    setInteger(_param: string | i32, _value: i32): void { throw simulatedOnly("PurrAnimator.setInteger(...)"); }
    setTrigger(_param: string | i32): void { throw simulatedOnly("PurrAnimator.setTrigger(...)"); }
    resetTrigger(_param: string | i32): void { throw simulatedOnly("PurrAnimator.resetTrigger(...)"); }

    getLayerWeight(_layer: i32): f32 { throw simulatedOnly("PurrAnimator.getLayerWeight(...)"); }
    setLayerWeight(_layer: i32, _weight: f32): void { throw simulatedOnly("PurrAnimator.setLayerWeight(...)"); }
    getLayerIndex(_name: string): i32 { throw simulatedOnly("PurrAnimator.getLayerIndex(...)"); }

    getCurrentStateInfo(_layer?: i32): AnimatorStateInfo { throw simulatedOnly("PurrAnimator.getCurrentStateInfo(...)"); }
    getNextStateInfo(_layer?: i32): AnimatorStateInfo { throw simulatedOnly("PurrAnimator.getNextStateInfo(...)"); }
    getTransitionInfo(_layer?: i32): AnimatorTransitionInfo { throw simulatedOnly("PurrAnimator.getTransitionInfo(...)"); }
    isInTransition(_layer?: i32): boolean { throw simulatedOnly("PurrAnimator.isInTransition(...)"); }
    hasState(_layer: i32, _state: string | i32): boolean { throw simulatedOnly("PurrAnimator.hasState(...)"); }

    play(_state: string | i32, _layer?: i32, _normalizedTime?: f32): void { throw simulatedOnly("PurrAnimator.play(...)"); }
    crossFade(_state: string | i32, _duration: f32, _layer?: i32, _normalizedOffset?: f32): void { throw simulatedOnly("PurrAnimator.crossFade(...)"); }
    crossFadeInFixedTime(_state: string | i32, _duration: f32, _layer?: i32, _normalizedOffset?: f32): void { throw simulatedOnly("PurrAnimator.crossFadeInFixedTime(...)"); }
    rebind(): void { throw simulatedOnly("PurrAnimator.rebind(...)"); }
}
