// Deterministic match animator surface (`packages/animator`, `Animator.Animated`).
// Attach to an entity with `defineEntity({ anim: new PurrAnimator(), ... })` and access in simulated methods
// as a sibling parameter (`@simulate drive(anim: PurrAnimator)`).

import { PHYSICS_COMPONENT, type PhysicsComponent } from "./authoring.js";
import type { f32, i32 } from "./math.js";
import { simulatedOnly } from "./simulated-only.js";

/** Snapshot of a layer's current or next state on a `PurrAnimator` (`Animator.StateInfo`). */
export interface AnimatorStateInfo {
    /** The hash of the state's name with its layer's, like `Base.Run`. */
    readonly fullPathHash: i32;
    /** The hash of the state's name, without its layer. */
    readonly shortNameHash: i32;
    /** How far it has played: 0.5 is half way, and 1.5 is half way through the second loop. */
    readonly normalizedTime: f32;
    /** How long the state lasts, in seconds. */
    readonly length: f32;
    /** The state's own speed. 1 is normal. */
    readonly speed: f32;
    /** What a parameter multiplies the state's speed by. 1 if none does. */
    readonly speedMultiplier: f32;
    /** The hash of the state's tag. */
    readonly tagHash: i32;
    /** Whether the state starts over at its end. */
    readonly loop: boolean;
    /** Whether this is the state's name, with or without its layer's: `Run` or `Base.Run`. */
    isName(name: string): boolean;
    /** Whether this is the state's tag. */
    isTag(tag: string): boolean;
}

/** Snapshot of an active transition on a `PurrAnimator` (`Animator.TransitionInfo`). */
export interface AnimatorTransitionInfo {
    /** The hash of the transition's name. */
    readonly userNameHash: i32;
    /** How far the transition is, from 0 to 1. */
    readonly normalizedTime: f32;
    /** How long it takes, in seconds. */
    readonly duration: f32;
    /** Whether it can start from any state. */
    readonly anyState: boolean;
    /** Whether this is the transition's name. */
    isUserName(name: string): boolean;
}

/** What a parameter holds. A trigger is a bool that turns off when a transition uses it. */
export type AnimatorParamKind = "float" | "int" | "bool" | "trigger";

/** A parameter: what it holds, or that with the value it starts with. */
export type AnimatorParamDef =
    | AnimatorParamKind
    | {
        readonly type: AnimatorParamKind;
        readonly default?: f32 | i32 | boolean;
    };

/** An event sent when a state or a clip has played this far. */
export interface AnimatorClipEventDef {
    /** Seconds into the state/clip when the event fires. */
    readonly time: f32;
    /** MatchEvent class to dispatch when this time is crossed. */
    readonly event: abstract new (...args: never[]) => unknown;
    /** A number for the event's float field. */
    readonly float?: f32;
    /** A whole number for the event's int field. */
    readonly int?: i32;
    /** A text for the event's string field. */
    readonly string?: string;
}

/** One of the clips a 1D blend tree blends. */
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

/** Clips blended by one parameter, like walk and run by a speed. */
export interface AnimatorBlend1DDef {
    /** Name of a declared float parameter driving the 1D blend tree. */
    readonly parameter: string;
    /** Children blended by `parameter` (sorted ascending by `threshold`). */
    readonly children: readonly AnimatorBlend1DChildDef[];
}

/** A state of a layer: what it plays, how fast, and whether it loops. */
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

/** How a condition compares a parameter with its value. */
export type AnimatorConditionOp = ">" | ">=" | "<" | "<=" | "==" | "!=";

/** Condition clause: `"triggerOrBool"`, `"!bool"`, or `["param", op, value]`. */
export type AnimatorConditionDef =
    | string
    | readonly [string, AnimatorConditionOp, f32 | i32 | boolean];

/** A way from one state to another, and when it is taken. */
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

/** A layer: its states and the transitions between them. */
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

/** What `AnimatorController.define` takes: the parameters and the layers. */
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
    /** What it was defined with. */
    readonly definition: AnimatorControllerDef;

    private constructor(definition: AnimatorControllerDef) {
        this.definition = definition;
    }

    /** Declares a deterministic state machine controller to pass into `new PurrAnimator({ controller })`. */
    static define(definition: AnimatorControllerDef): AnimatorController {
        return new AnimatorController(definition);
    }
}

/** What `new PurrAnimator()` takes. */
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
    /** The controller it plays. */
    readonly controller: AnimatorController | undefined;
    /** Moves the entity by the animation's own movement. */
    applyRootMotion: boolean;
    /** How fast the animator plays. 1 is normal, 0 stops it. */
    speed: f32;
    /** How many layers it has. */
    readonly layerCount: i32 = 0;
    /** How many parameters it has. */
    readonly parameterCount: i32 = 0;
    /** Whether it is ready to be used. */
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

    /** A float parameter's value. Only in simulated code. */
    getFloat(_param: string | i32): f32 { throw simulatedOnly("PurrAnimator.getFloat(...)"); }
    /** A bool parameter's value. Only in simulated code. */
    getBool(_param: string | i32): boolean { throw simulatedOnly("PurrAnimator.getBool(...)"); }
    /** An int parameter's value. Only in simulated code. */
    getInteger(_param: string | i32): i32 { throw simulatedOnly("PurrAnimator.getInteger(...)"); }

    /**
     * Sets a float parameter. With a damp time it moves there smoothly, in about that many seconds: call it every tick,
     * with `Match.deltaTime`. Only in simulated code.
     */
    setFloat(_param: string | i32, _value: f32, _dampTime?: f32, _deltaTime?: f32): void { throw simulatedOnly("PurrAnimator.setFloat(...)"); }
    /** Sets a bool parameter. Only in simulated code. */
    setBool(_param: string | i32, _value: boolean): void { throw simulatedOnly("PurrAnimator.setBool(...)"); }
    /** Sets an int parameter. Only in simulated code. */
    setInteger(_param: string | i32, _value: i32): void { throw simulatedOnly("PurrAnimator.setInteger(...)"); }
    /** Sets a trigger, which stays on until a transition uses it. Only in simulated code. */
    setTrigger(_param: string | i32): void { throw simulatedOnly("PurrAnimator.setTrigger(...)"); }
    /** Turns a trigger off before a transition uses it. Only in simulated code. */
    resetTrigger(_param: string | i32): void { throw simulatedOnly("PurrAnimator.resetTrigger(...)"); }

    /** How much a layer shows, from 0 to 1. Only in simulated code. */
    getLayerWeight(_layer: i32): f32 { throw simulatedOnly("PurrAnimator.getLayerWeight(...)"); }
    /** Sets how much a layer shows, from 0 to 1. Only in simulated code. */
    setLayerWeight(_layer: i32, _weight: f32): void { throw simulatedOnly("PurrAnimator.setLayerWeight(...)"); }
    /** A layer's index, or -1 if there is none by that name. Only in simulated code. */
    getLayerIndex(_name: string): i32 { throw simulatedOnly("PurrAnimator.getLayerIndex(...)"); }

    /** The state a layer is in. Only in simulated code. */
    getCurrentStateInfo(_layer?: i32): AnimatorStateInfo { throw simulatedOnly("PurrAnimator.getCurrentStateInfo(...)"); }
    /** The state a layer is changing to. Empty when it isn't changing. Only in simulated code. */
    getNextStateInfo(_layer?: i32): AnimatorStateInfo { throw simulatedOnly("PurrAnimator.getNextStateInfo(...)"); }
    /** The transition a layer is in. Empty when it isn't in one. Only in simulated code. */
    getTransitionInfo(_layer?: i32): AnimatorTransitionInfo { throw simulatedOnly("PurrAnimator.getTransitionInfo(...)"); }
    /** Whether a layer is changing from one state to another. Only in simulated code. */
    isInTransition(_layer?: i32): boolean { throw simulatedOnly("PurrAnimator.isInTransition(...)"); }
    /** Whether a layer has a state by that name. Only in simulated code. */
    hasState(_layer: i32, _state: string | i32): boolean { throw simulatedOnly("PurrAnimator.hasState(...)"); }

    /**
     * Goes to a state right away, with no blend. A normalized time of 0.5 starts it half way through. Only in simulated
     * code.
     */
    play(_state: string | i32, _layer?: i32, _normalizedTime?: f32): void { throw simulatedOnly("PurrAnimator.play(...)"); }
    /**
     * Blends to a state. The duration is a part of the current state's length: 0.25 is a quarter of it. Only in
     * simulated code.
     */
    crossFade(_state: string | i32, _duration: f32, _layer?: i32, _normalizedOffset?: f32): void { throw simulatedOnly("PurrAnimator.crossFade(...)"); }
    /** Blends to a state over this many seconds. Only in simulated code. */
    crossFadeInFixedTime(_state: string | i32, _duration: f32, _layer?: i32, _normalizedOffset?: f32): void { throw simulatedOnly("PurrAnimator.crossFadeInFixedTime(...)"); }
    /**
     * Starts the animator over: every layer in its first state, every parameter as it was defined. Only in simulated
     * code.
     */
    rebind(): void { throw simulatedOnly("PurrAnimator.rebind(...)"); }
}
