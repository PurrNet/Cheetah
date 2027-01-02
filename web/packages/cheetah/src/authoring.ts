// What simulated TypeScript is written with: a class that extends Simulated is one of the
// match's kinds of entity. Its fields are the match's state, its marked methods run in the match's ticks (lowered to
// Purr by @purrnet/vite), and on the page an object of the class is one entity of the match, its fields read live.

import type { Chunk } from "./chunks.js";
import { described, PurrError } from "./errors.js";
import { simulatedOnly as onlySimulated } from "./simulated-only.js";
import type { FieldAt } from "./values.js";

/** Compile a synchronous static method, callable without starting a simulation. */
export function native(_method: Function, context: ClassMethodDecoratorContext): void {
    throw new PurrError("PWB0020", `@native ${String(context.name)} needs compiled code. Enable @purrnet/vite and rebuild the game.`);
}
import { Quat, Vec2, Vec3, type f32, type i32 } from "./math.js";
import type { Component, Command, Entity, Game, Singleton } from "./types.js";

declare const playerBrand: unique symbol;

/** A player's number in the match, from 1. `noPlayer` (0) means none. */
export type PlayerID = number & { readonly [playerBrand]: true };

/** No player. The owner of an entity that belongs to the server. */
export const noPlayer = 0 as PlayerID;

/**
 * The player who sent a command, as its last parameter: `sender: Sender`, or `sender?: Sender` when the page calls it.
 * A command needs either this or `@withOwnership`.
 */
export type Sender = PlayerID;

/** The match's clock, waits and match-wide events. Only in simulated code. */
export const Match: {
    /** Sends `event` to the whole match, heard by static `@on(...)` methods. */
    send<E extends MatchEvent>(event: abstract new () => E, values?: EventValues<E>): void;
    /** Length of this tick in seconds, scaled by `Match.timeScale`. In physics touch handlers, length of the fixed step. */
    readonly deltaTime: f32;
    /** Length of a tick in seconds, ignoring `Match.timeScale`. */
    readonly fixedDeltaTime: f32;
    /** Seconds since the match started, scaled by `Match.timeScale`. */
    readonly time: f32;
    /** Match time at the last fixed step, in seconds. */
    readonly fixedTime: f32;
    /** Unscaled length of this tick in seconds. */
    readonly unscaledDeltaTime: f32;
    /** Unscaled seconds since the match started. */
    readonly unscaledTime: f32;
    /** Speed of the match. 0 pauses, 1 is normal speed, and values between slow it down. */
    timeScale: f32;
    /** The current tick, counting from 0. */
    readonly tick: i32;
    /** Length of a tick in seconds. */
    readonly dt: f32;
    /** Seconds since the match started. */
    readonly t: f32;
    /** Waits `seconds` of match time, rounded to whole ticks. Use it in `async` simulated methods. */
    wait(seconds: f32): Promise<void>;
    /** Waits one tick. Use it in `async` simulated methods. */
    nextTick(): Promise<void>;
    /** Ends the match for everyone, once this tick is over. Its result is what the `@matchResult` static holds then. */
    finish(): void;
} = Object.freeze({
    send<E extends MatchEvent>(_event: abstract new () => E, _values?: EventValues<E>): void {
        throw simulatedOnly("Match.send(...)");
    },
    get deltaTime(): never { throw simulatedOnly("Match.deltaTime", "Read it in a simulated method."); },
    get fixedDeltaTime(): never { throw simulatedOnly("Match.fixedDeltaTime", "Read it in a simulated method."); },
    get time(): never { throw simulatedOnly("Match.time", "Read it in a simulated method."); },
    get fixedTime(): never { throw simulatedOnly("Match.fixedTime", "Read it in a simulated method."); },
    get unscaledDeltaTime(): never { throw simulatedOnly("Match.unscaledDeltaTime", "Read it in a simulated method."); },
    get unscaledTime(): never { throw simulatedOnly("Match.unscaledTime", "Read it in a simulated method."); },
    get timeScale(): never { throw simulatedOnly("Match.timeScale", "Read it in a simulated method."); },
    set timeScale(_value: f32) { throw simulatedOnly("Match.timeScale", "Set it in a simulated method."); },
    get tick(): never { throw simulatedOnly("Match.tick", "Read it in a simulated method."); },
    get dt(): never { throw simulatedOnly("Match.dt", "Read it in a simulated method."); },
    get t(): never { throw simulatedOnly("Match.t", "Read it in a simulated method."); },
    wait(_seconds: f32): Promise<void> { throw simulatedOnly("Match.wait(...)", "Await it in an async simulated method."); },
    nextTick(): Promise<void> { throw simulatedOnly("Match.nextTick()", "Await it in an async simulated method."); },
    finish(): void { throw simulatedOnly("Match.finish()", "Call it in a simulated method."); },
});

/** Built-in events to hear with `@on(Events.X)`. */
export namespace Events {
    /** The match started, before any player joined. Needs a static method: `@on(Events.Started) static start()`. */
    export class Started { private declare readonly started: never; }
    /** The entity spawned. Others spawned with it may not be ready yet. */
    export class EarlySpawned { private declare readonly early: never; }
    /** The entity spawned, after `EarlySpawned` ran on everything spawned with it. */
    export class Spawned { private declare readonly spawned: never; }
    /** The entity is being destroyed. */
    export class Destroyed { private declare readonly destroyed: never; }
    /** A player joined the match. */
    export class PlayerJoined {
        declare readonly player: PlayerID;
        /** Whether they were in this match before. False for somebody new, even one given the number of a player who left. */
        declare readonly rejoined: boolean;
    }
    /** A player left the match. */
    export class PlayerLeft { declare readonly player: PlayerID; }
    /**
     * This machine started showing the entity, because it spawned, this machine joined late or a rollback brought it back.
     * Use it with `@local`: `@on(Events.Shown) @local shown()`.
     */
    export class Shown { private declare readonly shown: never; }
    /**
     * This machine stopped showing the entity, which wasn't destroyed: a rollback took it back, say. One that is destroyed has
     * `Events.Destroyed` instead, so free in both what `Events.Shown` made. Use it with `@local`.
     */
    export class Hidden { private declare readonly hidden: never; }
}

/** A button or key, as of this tick. */
export interface Button {
    /** Held at any point since the last tick, so quick taps aren't missed. */
    readonly pressed: boolean;
    /** Pressed this tick. */
    readonly down: boolean;
    /** Released this tick. */
    readonly up: boolean;
}

export interface Keyboard {
    // <embed_api webKeyboard>
    readonly a: Button; readonly b: Button; readonly c: Button; readonly d: Button; readonly e: Button;
    readonly f: Button; readonly g: Button; readonly h: Button; readonly i: Button; readonly j: Button;
    readonly k: Button; readonly l: Button; readonly m: Button; readonly n: Button; readonly o: Button;
    readonly p: Button; readonly q: Button; readonly r: Button; readonly s: Button; readonly t: Button;
    readonly u: Button; readonly v: Button; readonly w: Button; readonly x: Button; readonly y: Button;
    readonly z: Button; readonly digit0: Button; readonly digit1: Button; readonly digit2: Button;
    readonly digit3: Button; readonly digit4: Button; readonly digit5: Button; readonly digit6: Button;
    readonly digit7: Button; readonly digit8: Button; readonly digit9: Button; readonly space: Button;
    readonly enter: Button; readonly escape: Button; readonly tab: Button; readonly backspace: Button;
    readonly insert: Button; readonly delete: Button; readonly home: Button; readonly end: Button;
    readonly pageUp: Button; readonly pageDown: Button; readonly upArrow: Button; readonly downArrow: Button;
    readonly leftArrow: Button; readonly rightArrow: Button; readonly leftShift: Button;
    readonly rightShift: Button; readonly leftCtrl: Button; readonly rightCtrl: Button; readonly leftAlt: Button;
    readonly rightAlt: Button; readonly capsLock: Button; readonly f1: Button; readonly f2: Button;
    readonly f3: Button; readonly f4: Button; readonly f5: Button; readonly f6: Button; readonly f7: Button;
    readonly f8: Button; readonly f9: Button; readonly f10: Button; readonly f11: Button; readonly f12: Button;
    readonly minus: Button; readonly equals: Button; readonly leftBracket: Button; readonly rightBracket: Button;
    readonly backslash: Button; readonly semicolon: Button; readonly quote: Button; readonly comma: Button;
    readonly period: Button; readonly slash: Button; readonly backquote: Button; readonly numpad0: Button;
    readonly numpad1: Button; readonly numpad2: Button; readonly numpad3: Button; readonly numpad4: Button;
    readonly numpad5: Button; readonly numpad6: Button; readonly numpad7: Button; readonly numpad8: Button;
    readonly numpad9: Button; readonly numpadEnter: Button; readonly numpadPlus: Button;
    readonly numpadMinus: Button; readonly numpadMultiply: Button; readonly numpadDivide: Button;
    readonly numpadPeriod: Button;
    // </embed_api>
}

export interface Mouse {
    /** Position on the game's element in pixels, from the bottom left (`y` goes up). */
    readonly position: import("./math.js").Vec2;
    readonly delta: import("./math.js").Vec2;
    readonly scroll: import("./math.js").Vec2;
    // <embed_api webMouse>
    readonly left: Button; readonly right: Button; readonly middle: Button; readonly back: Button;
    readonly forward: Button;
    // </embed_api>
}

export interface Gamepad {
    readonly connected: boolean;
    readonly leftStick: import("./math.js").Vec2;
    readonly rightStick: import("./math.js").Vec2;
    readonly leftTrigger: f32;
    readonly rightTrigger: f32;
    // <embed_api webPad>
    readonly buttonSouth: Button; readonly buttonEast: Button; readonly buttonWest: Button;
    readonly buttonNorth: Button; readonly leftShoulder: Button; readonly rightShoulder: Button;
    readonly leftStickButton: Button; readonly rightStickButton: Button; readonly start: Button;
    readonly select: Button;
    readonly dpad: {
        readonly up: Button; readonly down: Button; readonly left: Button; readonly right: Button;
    };
    // </embed_api>
}

export interface Pointer {
    readonly position: import("./math.js").Vec2;
    readonly delta: import("./math.js").Vec2;
    readonly press: Button;
    /** True when the pointer is a touch. */
    readonly touch: boolean;
}

/** A ray in the world: where it starts and the way it goes (a unit vector). */
export interface Ray {
    readonly origin: import("./math.js").Vec3;
    readonly direction: import("./math.js").Vec3;
    /**
     * Where the ray meets the level plane `y = height`, or `null` where it never does: it points away from the plane,
     * runs level with it, or the page hasn't said which camera it draws with yet (as Unity's `Plane.Raycast` gives
     * false). Check it before using it: `const p = ray.pointAtHeight(0); if (p) this.aim = p;`.
     */
    pointAtHeight(height: f32): import("./math.js").Vec3 | null;
}

/**
 * The camera the page draws the game with, as the player's own machine has it each tick (with `@purrnet/three`, the
 * camera the scene was last drawn with). What `sample` works out with it is sent as the player's input, so every
 * machine uses the owner's answer.
 */
export interface Camera {
    /**
     * Where the camera is in the world, as a Three.js camera's world position. This and the members below read the
     * camera every input carries (`PlayerCamera`), as this frame's: rounded to a tenth of a millimetre and 1/16777216
     * of a turn, so the input's fields set from them are what any machine's `PlayerCamera.of` agrees with.
     */
    readonly position: import("./math.js").Vec3;
    /** The way it's turned in the world: it looks along its own -z, as a Three.js camera's world quaternion. */
    readonly quaternion: import("./math.js").Quat;
    /** The vertical field of view in degrees, as a Three.js PerspectiveCamera's `fov`; 0 for an orthographic one. */
    readonly fov: f32;
    /** Width over height. */
    readonly aspect: f32;
    readonly near: f32;
    readonly far: f32;
    /**
     * The way it looks in the world, a unit vector: its own -z, as Three.js's `camera.getWorldDirection(target)`, given
     * rather than written into a target since a `Vec3` is a value.
     */
    getWorldDirection(): import("./math.js").Vec3;
    /** The ray from the camera through the pointer (the mouse, or the finger on a touchscreen). */
    pointerRay(): Ray;
    /**
     * The place in the world at `screenPoint` (pixels from the bottom left, as `mouse.position`), `depth` along the
     * camera's view from the camera.
     */
    screenToWorld(screenPoint: import("./math.js").Vec2, depth: f32): import("./math.js").Vec3;
}

/** The game's screen on the player's machine: the canvas, or the page's window. */
export interface Screen {
    /** In pixels, as `mouse.position` counts them. */
    readonly width: f32;
    readonly height: f32;
}

/** The player's devices, read in an input's `sample`. */
export interface Devices {
    readonly keyboard: Keyboard;
    readonly mouse: Mouse;
    readonly gamepad: Gamepad;
    readonly pointer: Pointer;
    /** The camera the page draws with, on this player's machine. */
    readonly camera: Camera;
    readonly screen: Screen;
}

/**
 * Where something that's tracked is and how it's turned: a headset, a hand, a controller. In an input it takes about a
 * third of what a `Vec3` and a `Quat` do to send, and while a player's input is late the others see it go on moving for
 * a moment and then stay, instead of stopping dead or going back to its default. Its place is rounded to a tenth of a
 * millimetre (`@precision` for coarser) and its turn to about a hundredth of a degree.
 */
export interface TrackedTransform {
    position: Vec3;
    rotation: Quat;
}

/**
 * A player's camera, as their input says: every input carries the camera its player's page draws with, rounded to a
 * tenth of a millimetre and 1/16777216 of a turn, so any machine knows what each player sees. Read it with
 * `PlayerCamera.of(player)` in a `@simulate`, `@on`, `@command` or `@shouldPredict` method's own body (not a method it
 * calls); a remote player's is as late as their input.
 */
export class PlayerCamera {
    /** Where the camera is in the world. */
    declare readonly position: Vec3;
    /** The way it's turned in the world: it looks along its own -z, as a Three.js camera. */
    declare readonly quaternion: Quat;
    /** The vertical field of view in degrees, as a Three.js PerspectiveCamera's `fov`; 0 for an orthographic one. */
    declare readonly fov: f32;
    /** Width over height. */
    declare readonly aspect: f32;
    declare readonly near: f32;
    declare readonly far: f32;
    declare readonly orthographic: boolean;
    /** Half the height an orthographic camera sees, `(top - bottom) / 2 / zoom`; 0 for a perspective one. */
    declare readonly size: f32;

    private constructor() {}

    /** `player`'s camera, from their input in the match: zeros before their page has drawn. */
    static of(_player: PlayerID): PlayerCamera {
        throw simulatedOnly("PlayerCamera.of(player)", "Read it in a @simulate, @on, @command or @shouldPredict method.");
    }
}

/**
 * A player's input. Its `sample(devices: Devices)` fills its fields from the player's devices each tick, on their
 * machine, starting from what the page last set with `sim.setInput(controls)`. Leave `sample` out if the page sets every
 * field. A method like `@simulate run(controls: Controls)` gets the input of the entity's owner.
 */
export abstract class Input {
    /** Never set. Tells an input from other objects for TypeScript. */
    declare readonly __input?: never;
}

/** Runs every tick on every machine, for each matching entity. A static method without component parameters runs once. */
export function simulate(_method: Function, _context: ClassMethodDecoratorContext): void {}

/**
 * Says whether this player's machine predicts the object, in place of `prediction` and `predictionRange`:
 * `@shouldPredict chasesMe(player: PlayerID): boolean { return this.target === player; }`. It only reads the match, and may
 * call `console.log`.
 */
export function shouldPredict(_method: Function, _context: ClassMethodDecoratorContext): void {}

/** Runs when the match hears `event`. Static methods can pick entities with component parameters. */
export function on<E>(_event: abstract new (...args: never[]) => E):
    <First extends E | Simulated | PhysicsComponent>(
        method: (this: never, first: First, ...components: never[]) => void,
        context: ClassMethodDecoratorContext,
    ) => void {
    return () => {};
}

/**
 * Runs when `field` changes. Takes `()`, `(newValue)` or `(oldValue, newValue)`.
 * Add `@local` to run on this machine only, and `@verified` to wait for the server.
 */
export function onChanged(_field: string):
    (method: Function, context: ClassMethodDecoratorContext) => void {
    return () => {};
}

/**
 * An action the page calls on an entity, like `runner.goTo(at)`. It's sent to the server and runs in the match on every
 * machine. Needs `sender: Sender`, `sender?: Sender` or `@withOwnership`.
 */
export function command(_method: Function, _context: ClassMethodDecoratorContext): void {}

/** Include this command in development builds and list it in the console. */
export function dev(_method: Function, _context: ClassMethodDecoratorContext): void {}

/** With `@command`: only the entity's owner may send it. */
export function withOwnership(_method: Function, _context: ClassMethodDecoratorContext): void {}

/**
 * With `@command`: keeps it on the server. No other player gets what it was called with, even one who sees its entity.
 * They get its results, of what they can see. In a game that hides nothing it changes nothing.
 */
export function secret(_method: Function, _context: ClassMethodDecoratorContext): void {}

/** Runs every frame on this machine. Instance methods get the entity's model. Static methods get matching components. */
export function view(_method: Function, _context: ClassMethodDecoratorContext): void {}

/**
 * Only on this machine. A `@local` field is never sent, rolled back or hashed. With `@on(...)`, the method runs on this
 * machine when it hears the event: `@on(Hit) @local flash(hit: Hit)`.
 */
export function local(_member: undefined | Function, _context: ClassFieldDecoratorContext | ClassMethodDecoratorContext): void {}

/**
 * On an input's field: while another player's input is late and guessed, the guess keeps this field as it was last,
 * however long it goes on. For where something is or which one (an aim, a weapon chosen): `@absolute at = Vec3.zero`.
 */
export function absolute(_member: undefined, _context: ClassFieldDecoratorContext): void {}

/**
 * On an input's field: while another player's input is late and guessed, the guess has this field at its default from
 * the first tick, so a jump isn't held down for others: `@dontExtrapolate jump = false`.
 */
export function dontExtrapolate(_member: undefined, _context: ClassFieldDecoratorContext): void {}

/**
 * On an input's field: each `sim.setInput` adds to it, and the next tick takes the whole sum. For what happened rather
 * than how something is: how far the mouse moved, `@accumulate look = Vec2.zero`, or a tap, `@accumulate jump = false`,
 * which is true if any was. After `setInput` the field is zero (or false) in your object, so add to it in your event
 * handlers and never reset it. A tick whose input is late has zero, and a later one has what it missed, so each is in
 * one tick.
 */
export function accumulate(_member: undefined, _context: ClassFieldDecoratorContext): void {}

/**
 * On an input's `TrackedTransform`: how finely its place is sent, in metres from 0.0001 (what it has without this) to
 * 0.1. Coarser takes less to send, and its turn is rounded more too: `@precision(0.001) leftHand: TrackedTransform = ...`.
 */
export function precision(_metres: number): (member: undefined, context: ClassFieldDecoratorContext) => void {
    return () => {};
}

/** Smooths prediction corrections on a number, Vec2 or Vec3 in views. Simulated code still reads the exact value. */
export function position(_member: undefined, _context: ClassFieldDecoratorContext): void {}

/** Smooths corrections on a Quat or an angle in radians in views, turning the short way. */
export function rotation(_member: undefined, _context: ClassFieldDecoratorContext): void {}

/**
 * What the match came to, on one static of a type of your own: who won, the scores, the places.
 * `@matchResult static result: RaceResult = { winner: noPlayer, placements: [] }`
 *
 * Set or change it on any tick. What it holds when the match finishes is the result, and a replay of the match gives
 * the same one.
 */
export function matchResult(_member: undefined, _context: ClassFieldDecoratorContext): void {}

/**
 * With `@on(...) @local`: waits until the server confirms the event, so it never runs for a wrong prediction.
 * `@on(Died) @local @verified showDeath(d: Died)`
 */
export function verified(_method: Function, _context: ClassMethodDecoratorContext): void {}

/**
 * Long work off the page's thread, as building a terrain's heights: a `static async` method that returns what it made.
 * Its body is simulated code that has only what it is passed. Calling it starts it in the running game, and a `@view`
 * or the page's own code awaits it: `const heights = await Terrain.buildHeights(seed, 32)`. Never part of the match.
 * `@worker({ priority: "background" })` is the priority of every call of it that doesn't say its own.
 */
export function worker(method: Function, context: ClassMethodDecoratorContext): void;
export function worker(options: WorkerStartOptions): (method: Function, context: ClassMethodDecoratorContext) => void;
export function worker(first: Function | WorkerStartOptions, _context?: ClassMethodDecoratorContext):
    void | ((method: Function, context: ClassMethodDecoratorContext) => void) {
    if (typeof first !== "function") return () => {};
}

/**
 * Which work gets a free thread first: `"urgent"` before `"normal"` before `"background"`. Work that already runs is
 * never interrupted for it.
 */
export type WorkerPriority = "normal" | "urgent" | "background";

/** What `@worker({ ... })` and `Workers.start(worker, { ... }, ...)` take. */
export interface WorkerStartOptions {
    /** Without it: the worker's own (`@worker({ priority })`), which is `"normal"` where it says none. */
    readonly priority?: WorkerPriority;
}

/**
 * A worker's work that was started with `Workers.start`: awaited like a Promise (`const heights = await task`), and
 * stopped with `cancel()`.
 */
export interface WorkerTask<R> extends PromiseLike<R> {
    then<A = R, B = never>(done?: ((value: R) => A | PromiseLike<A>) | null,
        failed?: ((error: unknown) => B | PromiseLike<B>) | null): Promise<A | B>;
    catch<B = never>(failed?: ((error: unknown) => B | PromiseLike<B>) | null): Promise<R | B>;
    finally(after?: (() => void) | null): Promise<R>;
    /**
     * Stops the work: one that waits for a thread never starts, and one that runs stops soon. What awaits the task
     * never goes on (it isn't rejected), and a `@view async` that awaits it is called again. Does nothing once the
     * work is done or cancelled.
     */
    cancel(): void;
    /** Changes the priority of work that still waits for a thread. Does nothing once it runs, is done or is cancelled. */
    setPriority(priority: WorkerPriority): void;
}

/** Starts a class's `@worker` where a plain call isn't enough: with this call's own priority, and a task to cancel. */
export namespace Workers {
    /**
     * Starts `worker` with `values` and returns its task: `Workers.start(Terrain.buildHeights, { priority: "urgent" },
     * seed, 32)`. `{}` keeps the worker's own priority. The task is awaited like the plain call, and `task.cancel()`
     * stops it.
     */
    export function start<A extends readonly unknown[], R>(
        worker: (...values: A) => Promise<R>, options: WorkerStartOptions, ...values: A): WorkerTask<R> {
        const begin = typeof worker === "function" ? (worker as { [BEGIN]?: BeginWork })[BEGIN] : undefined;
        if (!begin) {
            throw new PurrError("PWB0013", `Workers.start's first value must be a class's @worker method, as in ` +
                `Workers.start(Terrain.buildHeights, { priority: "urgent" }, seed, 32), not ${described(worker)}. ` +
                "A @worker is a `static async` method of a class that extends Simulated, in a project built with purr() of @purrnet/vite.");
        }
        if (options === null || typeof options !== "object") {
            throw new PurrError("PWB0013", `Workers.start's second value must be its options, { priority: "urgent" } or {}, ` +
                `not ${described(options)}. The worker's own values come after it: Workers.start(worker, {}, ...values).`);
        }
        const priority = options.priority === undefined ? -1 : priorityNumber(options.priority, "Workers.start's priority");
        return new Task<R>(begin, values, priority);
    }
}

const PRIORITIES: readonly WorkerPriority[] = ["normal", "urgent", "background"];

/** A priority as the game counts it (0 normal, 1 urgent, 2 background). */
function priorityNumber(priority: unknown, what: string): number {
    const number = PRIORITIES.indexOf(priority as WorkerPriority);
    if (number < 0) {
        throw new PurrError("PWB0013", `${what} must be "normal", "urgent" or "background", not ${described(priority)}`);
    }
    return number;
}

/** A bound `@worker`'s static method carries what starts it with a priority and hears its end (bindSimulated). */
const BEGIN: unique symbol = Symbol("purr.beginWork");

export type WorkerHost = Pick<SimulatedHost, "startWork" | "workPriority" | "endWork">;

/**
 * Starts the worker with what it was `given`, at `priority` (-1: its own), and returns the game's handle to it. Throws
 * where it can't start. `done` or `failed` is called once, in the frame it ends, unless the work was ended first.
 */
type BeginWork = (given: readonly unknown[], priority: number, done: (value: unknown) => void,
    failed: (error: unknown) => void) => { readonly host: WorkerHost; readonly work: object };

/** The call of a `@view async` method that runs now, here or in what goes on after one of its awaits of a worker. */
let running: ViewWait | null = null;

/** @internal One object's wait in a `@view async` method (ViewWaits). */
export interface ViewWait {
    pending: boolean;
    /** Counts the view's calls for this object, so a task an older call awaited can't end a newer call's wait. */
    serial: number;
    /** What ran when this call began, put back when it returns. */
    before: ViewWait | null;
    readonly forget: () => void;
    readonly done: () => void;
    readonly failed: (error: unknown) => void;
}

/**
 * Calls `call` as part of the view call `wait` was when `serial` was read, and so does what `call` wakes (an `await`
 * goes on in a microtask of its own, queued by `call`): a task that code awaits is that view's. JavaScript carries
 * nothing across an `await`, so the two microtasks around what `call` queued do.
 */
function resumed<V, T>(wait: ViewWait, serial: number, call: (value: V) => T, value: V): T {
    if (wait.serial !== serial || !wait.pending) return call(value);
    let outside: ViewWait | null = null;
    queueMicrotask(() => {
        outside = running;
        running = wait;
    });
    const before = running;
    running = wait;
    try {
        return call(value);
    } finally {
        running = before;
        queueMicrotask(() => { running = outside; });
    }
}

/** A WorkerTask: the work `Workers.start` started, or a rejection where it couldn't start. */
class Task<R> implements WorkerTask<R> {
    private readonly promise: Promise<R>;
    /** The running game and its handle to the work, until the work is done or cancelled. */
    private host: WorkerHost | null = null;
    private work: object | null = null;
    /** The view calls that await this, each with the call's number, until it is done or cancelled. */
    private awaited: { readonly wait: ViewWait; readonly serial: number }[] | null = [];

    constructor(begin: BeginWork, given: readonly unknown[], priority: number) {
        this.promise = new Promise<R>((resolve, reject) => {
            const started = begin(given, priority, value => {
                this.over();
                resolve(value as R);
            }, error => {
                this.over();
                reject(error);
            });
            this.host = started.host;
            this.work = started.work;
        });
        if (!this.work) this.over(); // It couldn't start: the Promise says why
    }

    private over(): void {
        this.host = null;
        this.work = null;
        this.awaited = null;
    }

    /**
     * Read where the task is awaited (`await task` reads it at that line), so a view call that awaits it is known
     * here, and is called again if the task is cancelled.
     */
    get then(): WorkerTask<R>["then"] {
        const promise = this.promise;
        const wait = running;
        if (!wait) return (done, failed) => promise.then(done, failed);
        const serial = wait.serial;
        const awaited = this.awaited;
        if (awaited && !awaited.some(one => one.wait === wait && one.serial === serial)) awaited.push({ wait, serial });
        return (done, failed) => promise.then(
            done ? value => resumed(wait, serial, done, value) : done,
            failed ? error => resumed(wait, serial, failed, error) : failed);
    }

    catch<B = never>(failed?: ((error: unknown) => B | PromiseLike<B>) | null): Promise<R | B> {
        return this.then(undefined, failed);
    }

    finally(after?: (() => void) | null): Promise<R> {
        if (!after) return this.then();
        return this.then(
            value => Promise.resolve(after()).then(() => value),
            error => Promise.resolve(after()).then(() => { throw error; }));
    }

    cancel(): void {
        const { host, work, awaited } = this;
        if (!host || !work) return;
        this.over();
        host.endWork(work);
        // What awaits this never goes on: a view that does is called again
        for (const { wait, serial } of awaited ?? []) {
            if (wait.serial === serial && wait.pending) wait.forget();
        }
    }

    setPriority(priority: WorkerPriority): void {
        const number = priorityNumber(priority, "A task's priority");
        if (this.host && this.work) this.host.workPriority(this.work, number);
    }
}

declare const stageBrand: unique symbol;

/** A part of the tick to use with `@before` and `@after`, like `Stages.Tick`. */
export interface Stage { readonly [stageBrand]: true }

/** Parts of the tick to use with `@before` and `@after`. */
export namespace Stages {
    /** All @simulate methods. `@before(Stages.Tick)` runs before them and `@after(Stages.Tick)` after. */
    export const Tick = Object.freeze({}) as Stage;
    /** The physics step. `@before(Stages.Physics)` runs before it and `@after(Stages.Physics)` after. */
    export const Physics = Object.freeze({}) as Stage;
    /** The animators' step, before the physics. `@after(Stages.Animation)` runs once this tick's animation has played. */
    export const Animation = Object.freeze({}) as Stage;
}

/**
 * A method (`Wolf.prototype.move`), a simulated class (`Sheep`), a stage (`Stages.Tick`), or an arrow that returns one
 * (`() => Ball.prototype.first`). Use an arrow for the same class or one declared later in the file.
 */
export type OrderTarget = Function | Stage | (() => Function | Stage);

/**
 * Runs this method after others in the tick. Give it a method (`Wolf.prototype.move`), a class for all its @simulate
 * methods (`Sheep`), or `Stages.Tick` for every other one. An `@on(X)` method can only be ordered against others for X.
 * Without it, methods run in the order they're written.
 */
export function after(..._what: readonly OrderTarget[]): (method: Function, context: ClassMethodDecoratorContext) => void {
    return () => {};
}

/** Runs this method before others in the tick. Takes the same targets as `@after`. */
export function before(..._what: readonly OrderTarget[]): (method: Function, context: ClassMethodDecoratorContext) => void {
    return () => {};
}

/** Options for `View(() => ...)`. */
export interface ViewOptions {
    /** Wait until the server confirms the tick. */
    readonly verified?: boolean;
}

/**
 * Runs page code from simulated code: `View(() => sound.play())`. It runs on each machine after the tick, as predicted.
 * `View({ verified: true }, () => ...)` waits until the server confirms the tick. Values it reads, like `this.hp`, are
 * copied at that line.
 */
export function View(show: () => void): void;
export function View(options: ViewOptions, show: () => void): void;
export function View(_first: (() => void) | ViewOptions, _second?: () => void): void {
    throw simulatedOnly("View(() => ...)", "Page code can call the function directly.");
}

/**
 * A View with a name: page code simulated code calls. `@viewCall playHit(amount: i32) { hitSound.play(); }`, called as
 * `this.playHit(3)`, `rival.playHit(1)` or, a static one, `Hud.flash(2)`, runs on each machine after the tick, on that
 * entity's object, with the arguments as that line had them. Page code that calls it runs it at once.
 * `@viewCall({ verified: true })` waits until the server confirms the tick.
 */
export function viewCall(method: Function, context: ClassMethodDecoratorContext): void;
export function viewCall(options: ViewOptions): (method: Function, context: ClassMethodDecoratorContext) => void;
export function viewCall(first: Function | ViewOptions, _context?: ClassMethodDecoratorContext):
    void | ((method: Function, context: ClassMethodDecoratorContext) => void) {
    if (typeof first !== "function") return () => {};
}

/**
 * An event in the match. Extend it and add fields for its values. Simulated code sends it with
 * `target.send(Hit, { damage: 2 })` or `Match.send(Hit, { ... })`. Handle it with `@on(Hit)` in the match, or
 * `@on(Hit) @local` to show it on each machine.
 */
export abstract class MatchEvent {
    constructor() {
        if (!making) {
            const name = new.target ? nameOf(new.target) : "An event";
            throw new PurrError("PWB0015", `${name} is an event, so only simulated code can send it: Match.send(${name}, { ... }). ` +
                `To show it on the page, use @on(${name}) @local.`);
        }
    }
}

/** The values to send an event with. */
export type EventValues<E> = Partial<{ -readonly [K in keyof E as E[K] extends Function ? never : K]: E[K] }>;

/** What a simulated class's `spawn` takes: its fields, position, rotation and owner. */
export type SpawnValues<T> = Partial<FieldsOf<T>> & {
    readonly position?: Vec3;
    readonly rotation?: Quat;
    readonly parent?: Simulated | Entity | null;
    readonly localPosition?: Vec3;
    readonly localRotation?: Quat;
    readonly localScale?: Vec3;
    readonly owner?: PlayerID;
    readonly inChunk?: Chunk;
};

/** A simulated class's own fields, without its methods. */
export type FieldsOf<T> = { -readonly [K in keyof T as K extends keyof Simulated ? never
    : T[K] extends Function ? never : K]: T[K] };

/** A class that extends Simulated. */
export type SimulatedClass<T extends Simulated = Simulated> = (abstract new (...args: never[]) => T) & Pick<typeof Simulated, keyof typeof Simulated>;

/** @internal Install compiled worker calls on either an ordinary class or a simulated class. */
export function bindWorkers(type: Function, info: Pick<SimulatedInfo, "workers" | "game" | "name">, standalone?: WorkerHost): void {
    // A @worker: the build left its body out of the bundle (the game has it), and its call starts it there
    for (const { method, worker, values: named, loose = [], priority } of info.workers ?? []) {
        const values = Object.keys(named), sentAs = Object.values(named);
        const asking = `${info.name}.${method}`;
        const own = priority ? PRIORITIES.indexOf(priority) : 0;
        // A value whose name is a word of the game's (`input`) is `input_` there: a message says the name written
        const written: Record<string, string> = {};
        values.forEach((value, i) => { if (sentAs[i] !== value) written[sentAs[i]!] = value; });
        const begin: BeginWork = (given, asked, done, failed) => {
            const host = hosts.find(h => h.matchesGame(info.game)) ?? standalone;
            if (!host) {
                throw new PurrError("PWB0018", `${asking} needs a compiled worker. Rebuild the Cheetah game and reload the page.`);
            }
            const sent: Record<string, unknown> = {};
            for (let i = 0; i < values.length; i++) {
                if (given[i] !== undefined) sent[sentAs[i]!] = given[i];
                else if (!loose.includes(values[i]!)) throw new PurrError("PWB0013", `${asking} needs ${values[i]}. It takes ${values.join(", ")}.`);
            }
            if (given.length > values.length) {
                throw new PurrError("PWB0013", `${asking} takes ${values.length ? values.join(", ") : "nothing"}, ` +
                    `not ${given.length} values`);
            }
            return { host, work: host.startWork(worker, asking, sent, written, asked < 0 ? own : asked, done, failed) };
        };
        // The plain call: a Promise, at the worker's own priority. What it throws on its way to start is its rejection
        const call = (...given: unknown[]): Promise<unknown> => new Promise<unknown>((resolve, reject) => {
            const wait = running;
            if (!wait) {
                begin(given, -1, resolve, reject);
                return;
            }
            // Called in a view's call: what awaits it goes on as part of that call, so a task awaited after it is the view's
            const serial = wait.serial;
            const failed = (error: unknown) => { resumed(wait, serial, reject, error); };
            try {
                begin(given, -1, value => { resumed(wait, serial, resolve, value); }, failed);
            } catch (error) {
                failed(error);
            }
        });
        Object.defineProperty(call, BEGIN, { value: begin });
        Object.defineProperty(call, "name", { value: method });
        Object.defineProperty(type, method, { configurable: true, writable: true, value: call });
    }
}

export interface SimulatedInfo {
    readonly workerHost?: WorkerHost;
    readonly name: string;
    readonly game: Game;
    readonly component: Component;
    readonly statics: Singleton | null;
    /** Each field, its name in TypeScript to its name in the game (a Purr keyword gets a _); so too below. */
    readonly fields: Readonly<Record<string, string>>;
    readonly staticFields: Readonly<Record<string, string>>;
    readonly commands: Readonly<Record<string, { readonly command: Command; readonly values: Readonly<Record<string, string>> }>>;
    readonly views: readonly string[];
    /** `waits`: an `async` one, which isn't called again for an entity while its last call there waits. */
    readonly staticViews?: readonly { readonly method: string; readonly components: readonly AskedComponent[]; readonly waits?: boolean }[];
    /** Its own `@view async` methods: each isn't called again for an object while its last call there waits. */
    readonly waits?: readonly string[];
    /** Its getters and setters that do what only the match can, which the build left out. */
    readonly hidden?: readonly { readonly name: string; readonly isStatic: boolean; readonly get: boolean; readonly set: boolean }[];
    /**
     * Its `@worker`s: the static method, the worker's name in the game, its values in the order they're passed, and
     * the priority of its calls where the mark says one that isn't normal.
     */
    readonly workers?: readonly {
        readonly method: string;
        readonly worker: string;
        readonly values: Readonly<Record<string, string>>;
        /** Those a call may leave out: `seed?: i32`, `seed: i32 = 2`. */
        readonly loose?: readonly string[];
        readonly priority?: "urgent" | "background";
    }[];
    /** Its `@on(...) @local` methods: the event's name in the game, and whether the method is static. */
    readonly heard: readonly HeardInfo[];
    /** Its `View(() => ...)`s: each one's event in the game, and the method the build made of it; and its `@viewCall`s. */
    readonly shown: readonly HeardInfo[];
}

/** @internal One method of the page's that hears an event of the game's. */
export interface HeardInfo {
    readonly components?: readonly AskedComponent[];
    readonly eventParam?: boolean;
    readonly event: string;
    readonly method: string;
    readonly isStatic: boolean;
    /** Heard once the server confirmed the tick (the verified record), not as predicted. */
    readonly verified: boolean;
    /** Present for `@onChanged(field) @local`: number of callback arguments (`0`, `1` for `(newValue)`, or `2` for `(oldValue, newValue)`). */
    readonly changedParams?: 0 | 1 | 2;
    /** Present for a `@viewCall` method among `shown`: the method is the class's own, handed this many values (a0 on). */
    readonly args?: number;
}

/** @internal What the build binds to an event class: its name in the game, and its fields'. */
export interface EventInfo {
    readonly name: string;
    readonly game: Game;
    readonly fields: Readonly<Record<string, string>>;
}

/** @internal What an object of a simulated class reads the match through: the running Simulation. */
export interface SimulatedHost {
    readonly game: Game;
    /** Incremented whenever the schema layout changes (hot reload), invalidating cached type numbers. */
    readonly schemaGen: number;
    matchesGame(game: Game): boolean;
    /** `component`'s field by its name in the game, for `fieldOf`: found once a schema (`schemaGen`). Throws for one the page isn't given. */
    fieldAt(component: Component, name: string): FieldAt | null;
    /** An entity's field as the last frame showed it, undefined where the entity hasn't the component or is gone. */
    fieldOf(entity: object, field: FieldAt | null): unknown;
    valuesByName(entity: object, componentName: string): Record<string, unknown> | undefined;
    /** One field of an entity's built-in component by its name in the game, or of what only this machine keeps of it (`local`). */
    componentField(entity: object, componentName: string, name: string): unknown;
    /** Every entity with a built-in component, by its name in the game. */
    entitiesOf(componentName: string): object[];
    singleValues(singleton: Singleton): Record<string, unknown> | undefined;
    singleValuesByName(singletonName: string): Record<string, unknown> | undefined;
    parentOf(entity: object): Entity | null;
    localPositionOf(entity: object): Vec3 | undefined;
    localRotationOf(entity: object): Quat | undefined;
    localScaleOf(entity: object): Vec3 | undefined;
    positionOf(entity: object): Vec3 | undefined;
    rotationOf(entity: object): Quat | undefined;
    ownerOf(entity: object): number;
    isOwner(entity: object): boolean;
    isAlive(entity: object): boolean;
    /** `entity`: none for a static one. */
    sendCommand(command: Command, values: Record<string, unknown>, entity?: object): void;
    /**
     * Starts the game's worker `worker` with `values`, by their names in the game, at `priority` (0 normal, 1 urgent,
     * 2 background); `asking` names the call in messages, and `written` each value as the method declares it, where
     * the game has another name for it. Throws where it can't start. `done` is called with what it
     * returned in the frame its result comes back, before that frame's views, or `failed` with why there is none.
     * Returns the work, for the two below.
     */
    startWork(worker: string, asking: string, values: Record<string, unknown>, written: Readonly<Record<string, string>>,
        priority: number, done: (value: unknown) => void, failed: (error: unknown) => void): object;
    /** Ends work that isn't done: one that waits never starts, one that runs stops soon, and neither `done` nor `failed` is called. */
    endWork(work: object): void;
    /** Changes the priority of work that still waits for a thread. */
    workPriority(work: object, priority: number): void;
    /** A value as the page reads it. Entities become objects of their simulated class. */
    pageValue(value: unknown): unknown;
    /** One of an entity's built-in components as the page reads it: `part` names the component that keeps one that is an entity of its own. */
    componentOf(entity: object, componentName: string, part?: string | null): object | undefined;
    /** The page's object for an entity and class. */
    simulatedFor<T extends Simulated>(type: abstract new (...args: never[]) => T, entity: object): T;
}

/** @internal Tag for built-in physics component instances used inside `defineEntity({ ... })`. */
export const PHYSICS_COMPONENT: unique symbol = Symbol("purr.physicsComponent");

/** A built-in component, like `new Physics3D.Body(...)`, used in `defineEntity`. */
export interface PhysicsComponent<O = object> {
    readonly [PHYSICS_COMPONENT]: string;
    /** @internal Carries the option type for `defineEntity(...).spawn(...)` overrides. */
    readonly __override?: O;
}

/** An entity handle: a spawned `defineEntity` instance, a joint or a `Simulated` object. */
export interface EntityHandle extends Entity {
    position: Vec3;
    rotation: Quat;
    readonly owner: PlayerID;
    readonly isOwner: boolean;
    /** False once the entity is destroyed. Simulated code needs a typed reference. The page can use any handle. */
    readonly alive: boolean;
    send<E extends MatchEvent>(event: abstract new () => E, values?: EventValues<E>): void;
    giveOwnership(player: PlayerID): void;
    removeOwnership(): void;
    /** Skips view smoothing for this tick, for teleports and respawns. Only in simulated code. */
    snap(): void;
    destroy(): void;
}

/** Anything that names an entity in simulated code, for joints, a query's `ignore` and `inside(sensor)`. */
export type EntityTarget = Simulated | EntityHandle | PhysicsComponent;

/** One component in `defineEntity({ ... })`: a `Simulated` class or a built-in component. */
export type EntitySlot = (abstract new (...args: never[]) => Simulated) | PhysicsComponent;

/** The named components of an entity in `defineEntity({ ... })`. */
export type EntityDefinition = Record<string, EntitySlot>;

/** A component's type on an entity instance. */
export type ResolvedSlot<S> = S extends abstract new (...args: never[]) => infer T ? T : S;

/** The fields `spawn` can set on one component. */
export type SlotOverride<S> =
    S extends abstract new (...args: never[]) => infer T ? Partial<FieldsOf<T>>
    : S extends PhysicsComponent<infer O> ? O
    : Record<string, unknown>;

/** What `EntityDef.spawn(...)` takes: fields for each component, plus position, rotation and owner. */
export type EntitySpawnValues<D extends EntityDefinition> = {
    readonly [K in keyof D]?: SlotOverride<D[K]>;
} & {
    readonly position?: Vec3 | Vec2;
    readonly rotation?: Quat;
    readonly parent?: Simulated | Entity | null;
    readonly localPosition?: Vec3;
    readonly localRotation?: Quat;
    readonly localScale?: Vec3;
    readonly angle?: f32;
    readonly owner?: PlayerID;
    readonly inChunk?: Chunk;
};

/** A live entity made from `defineEntity`. Simulated code gets one from `spawn`, the page from `sim.entities(Def)`. */
export type EntityInstance<D extends EntityDefinition = EntityDefinition> = EntityHandle & {
    readonly [K in keyof D]: ResolvedSlot<D[K]>;
};

/** An entity declared with `defineEntity({ ... })`. */
export interface DefinedEntity<D extends EntityDefinition = EntityDefinition> {
    readonly components: D;
    /** Spawns one at the end of the tick. Only in simulated code. */
    spawn(values?: EntitySpawnValues<D>): EntityInstance<D>;
    /** Every entity made from this. Only in simulated code. The page uses `sim.entities(Def)`. */
    findAll(): EntityInstance<D>[];
}

/** @internal One slot of a bound `defineEntity` bundle. */
export interface DefinedEntitySlotInfo {
    readonly key: string;
    readonly kind: "simulated" | "component";
    readonly simulated?: abstract new (...args: never[]) => Simulated;
    readonly componentName?: string;
    /** For a collider that is an entity of its own (a wheel, a second one of a kind): the component that keeps it, null where the game keeps none. */
    readonly part?: string | null;
}

/** @internal A component a page's method asks for: its name in the game, or for a collider that is an entity of its own, both. */
export type AskedComponent = string | { readonly part: string; readonly of: string };

/** @internal What `@purrnet/vite`'s build binds to a `defineEntity` bundle. */
export interface DefinedEntityInfo {
    readonly name: string;
    readonly game: Game;
    readonly component: Component;
    readonly slots: readonly DefinedEntitySlotInfo[];
    readonly views: readonly { readonly simulated: abstract new (...args: never[]) => Simulated; readonly names: readonly string[] }[];
}

/** @internal */
export const SIMULATED: unique symbol = Symbol("purr.simulated");
/** @internal */
export const DEFINED_ENTITY: unique symbol = Symbol("purr.definedEntity");
const IS_DEFINED_ENTITY: unique symbol = Symbol("purr.isDefinedEntity");
const EVENT: unique symbol = Symbol("purr.event");
const INPUT: unique symbol = Symbol("purr.input");
const ENTITY: unique symbol = Symbol("purr.entity");
const HOST: unique symbol = Symbol("purr.host");

let making = false;
let hosts: SimulatedHost[] = [];

/**
 * Base class for the match's entities. Its fields are match state: the same on every machine, rolled back and hashed.
 * `@simulate`, `@on(...)` and `@command` methods run in the match. `@view` methods and `@local` fields are only on this
 * machine. The page gets its objects from `sim.entities(Runner)`, with fields as of the last frame.
 */
export abstract class Simulated {
    /** @internal */
    declare readonly [ENTITY]: object;
    /** @internal */
    declare readonly [HOST]: SimulatedHost;

    constructor() {
        if (!making) {
            const name = new.target ? nameOf(new.target) : "simulated class";
            throw new PurrError("PWB0015", `The page can't make ${/^[AEIOU]/i.test(name) ? "an" : "a"} ${name}. Make it in a @simulate, @on or @command method.`);
        }
    }

    get parent(): Simulated | Entity | null { return this[HOST].parentOf(this[ENTITY]); }
    setParent(_parent: Simulated | Entity | null, _worldPositionStays = true): void {
        throw simulatedOnly("setParent(...)");
    }

    get localPosition(): Vec3 { return this[HOST].localPositionOf(this[ENTITY]) ?? Vec3.zero; }
    set localPosition(_: Vec3) { throw pageWrites(this, "localPosition"); }

    get localRotation(): Quat { return this[HOST].localRotationOf(this[ENTITY]) ?? Quat.identity; }
    set localRotation(_: Quat) { throw pageWrites(this, "localRotation"); }

    get localScale(): Vec3 { return this[HOST].localScaleOf(this[ENTITY]) ?? Vec3.one; }
    set localScale(_: Vec3) { throw pageWrites(this, "localScale"); }

    /** World position. Set it in simulated code (`this.position = ...`). The page reads the last frame's. */
    get position(): Vec3 { return this[HOST].positionOf(this[ENTITY]) ?? Vec3.zero; }
    set position(_: Vec3) { throw pageWrites(this, "position"); }

    /** World rotation. Set it in simulated code. */
    get rotation(): Quat { return this[HOST].rotationOf(this[ENTITY]) ?? Quat.identity; }
    set rotation(_: Quat) { throw pageWrites(this, "rotation"); }

    /** The player who owns it, or `noPlayer`. */
    get owner(): PlayerID { return this[HOST].ownerOf(this[ENTITY]) as PlayerID; }

    /** True if this machine's player owns it. */
    get isOwner(): boolean { return this[HOST].isOwner(this[ENTITY]); }

    /** False once it's destroyed. */
    get alive(): boolean { return this[HOST].isAlive(this[ENTITY]); }

    /** @internal Simulation's Entity: never a local entity. */
    get local(): boolean { return false; }

    /** Sends it `event`. Its class's `@on(...)` methods run at the end of the tick. Only in simulated code. */
    send<E extends MatchEvent>(_event: abstract new () => E, _values?: EventValues<E>): void {
        throw simulatedOnly(`${nameOf(this.constructor)}.send(...)`);
    }

    /**
     * Makes `player` the owner, and of its children too. The code that gives it reads the new owner at once, and the
     * rest of the match from the end of the tick. Only in simulated code.
     */
    giveOwnership(_player: PlayerID): void {
        throw simulatedOnly(`${nameOf(this.constructor)}.giveOwnership(...)`);
    }

    /** Removes its owner at the end of the tick, and its children's with it. Only in simulated code. */
    removeOwnership(): void {
        throw simulatedOnly(`${nameOf(this.constructor)}.removeOwnership()`);
    }

    /** Skips view smoothing for this tick, for teleports and respawns. Only in simulated code. */
    snap(): void {
        throw simulatedOnly(`${nameOf(this.constructor)}.snap()`);
    }

    /** Destroys it at the end of the tick. Only in simulated code. */
    destroy(): void { throw simulatedOnly(`${nameOf(this.constructor)}.destroy()`); }

    /** Spawns one at the end of the tick with these fields: the whole entity, where a `defineEntity` has the class. Only in simulated code. */
    static spawn<T extends Simulated>(this: abstract new (...args: never[]) => T, _values?: SpawnValues<T>): T {
        throw simulatedOnly(`${nameOf(this)}.spawn(...)`);
    }

    /** Every entity of this class. Only in simulated code. The page uses `sim.entities(Runner)`. */
    static findAll<T extends Simulated>(this: abstract new (...args: never[]) => T): T[] {
        throw simulatedOnly(`${nameOf(this)}.findAll()`, `On the page, use sim.entities(${nameOf(this)}).`);
    }
}

/**
 * A component of the project's .purr files, like `Duel.Player`. The page gets its objects from `sim.entities(Duel.Player)`,
 * with its fields as of the last frame. A command that takes the component is a method of it: `player.heal(20)`.
 */
export abstract class SharedComponent {
    /** @internal */
    declare readonly [ENTITY]: object;
    /** @internal */
    declare readonly [HOST]: SimulatedHost;

    constructor() {
        if (!making) {
            const name = new.target ? nameOf(new.target) : "A component";
            throw new PurrError("PWB0015", `${name} is a component of the match's, so it can't be made with new. The page gets them from sim.entities(${name}).`);
        }
    }

    /** The entity that has it: what `sim.on` gives as an event's target. */
    get entity(): Entity { return this[HOST].pageValue(this[ENTITY]) as Entity; }

    /** False once its entity is destroyed. */
    get alive(): boolean { return this[HOST].isAlive(this[ENTITY]); }

    /** The player who owns its entity, or `noPlayer`. */
    get owner(): PlayerID { return this[HOST].ownerOf(this[ENTITY]) as PlayerID; }

    /** True if this machine's player owns its entity. */
    get isOwner(): boolean { return this[HOST].isOwner(this[ENTITY]); }

    /** Its entity's world position, as of the last frame. */
    get position(): Vec3 { return this[HOST].positionOf(this[ENTITY]) ?? Vec3.zero; }

    /** Its entity's world rotation, as of the last frame. */
    get rotation(): Quat { return this[HOST].rotationOf(this[ENTITY]) ?? Quat.identity; }
}

/**
 * A simulated or event class's name as its source says it: what the build bound it to, which a minifier leaves alone
 * (`Ball`, where the built page's class is `Y`); an unbound class's own.
 */
function nameOf(type: Function): string {
    const bound = type as { [SIMULATED]?: SimulatedInfo; [EVENT]?: EventInfo };
    return bound[SIMULATED]?.name ?? bound[EVENT]?.name ?? type.name;
}

function simulatedOnly(what: string, fix = "Send a @command from the page instead."): PurrError {
    return onlySimulated(what, fix);
}

function pageWrites(object: Simulated | SharedComponent, field: string): PurrError {
    const name = nameOf(object.constructor);
    if (object instanceof SharedComponent) return new PurrError("PWB0015", `The page can't set ${name}'s ${field}. Change it in a command that the page sends.`);
    return new PurrError("PWB0015", `The page can't set ${name}'s ${field}. Change it in a @command method the page calls.` +
        (/osition|otation|Scale/.test(field) ? " To move only the model, move a child of it." : ""));
}

/** @internal The class's info, or a refusal that says why it has none. */
export function simulatedInfo(type: unknown, asking: string): SimulatedInfo | null {
    if (typeof type !== "function" || !(type.prototype instanceof Simulated || type.prototype instanceof SharedComponent)) return null;
    const info = (type as unknown as { [SIMULATED]?: SimulatedInfo })[SIMULATED];
    if (!info) {
        throw new PurrError("PWB0016", `${asking}: ${type.name} isn't part of the built game. Add purr() from @purrnet/vite to vite.config, ` +
            "and include its file in tsconfig.json.");
    }
    return info;
}

/** @internal What the build bound an event class to, or null for anything else. */
export function eventInfo(type: unknown, asking: string): EventInfo | null {
    if (typeof type !== "function" || !(type.prototype instanceof MatchEvent)) return null;
    const info = (type as unknown as { [EVENT]?: EventInfo })[EVENT];
    if (!info) {
        throw new PurrError("PWB0016", `${asking}: ${type.name} isn't part of the built game. Add purr() from @purrnet/vite to vite.config, ` +
            "include its file in tsconfig.json, and send it in simulated code.");
    }
    return info;
}

/** @internal A field of a simulated class, its own or a class's above it: the component that has it, and its name there. */
export interface ClassField { readonly component: Component; readonly purr: string }

/** @internal The fields a simulated class's objects have in the match, by their names in TypeScript: those of the classes above it first. */
export function fieldsOfClass(type: Function): ReadonlyMap<string, ClassField> {
    let fields = classFields.get(type);
    if (fields) return fields;
    const infos: SimulatedInfo[] = [];
    for (let at: unknown = type; typeof at === "function"; at = Object.getPrototypeOf(at)) {
        if (Object.hasOwn(at, SIMULATED)) infos.unshift((at as unknown as { [SIMULATED]: SimulatedInfo })[SIMULATED]);
    }
    fields = new Map(infos.flatMap(info =>
        Object.entries(info.fields).map(([field, purr]) => [field, { component: info.component, purr }] as const)));
    classFields.set(type, fields);
    return fields;
}
const classFields = new WeakMap<Function, ReadonlyMap<string, ClassField>>();

/** @internal Whether a simulated class's fields are its own component's, by the same names: no class above it, no name a Purr keyword. */
export function fieldsAreComponents(type: Function): boolean {
    let same = ownFields.get(type);
    if (same === undefined) {
        const { component } = (type as unknown as { [SIMULATED]: SimulatedInfo })[SIMULATED];
        same = [...fieldsOfClass(type)].every(([name, field]) => field.component === component && field.purr === name);
        ownFields.set(type, same);
    }
    return same;
}
const ownFields = new WeakMap<Function, boolean>();

/** @internal The object of `type` that stands for `entity` on `host`'s page: made once an entity. */
export function simulatedObject<T extends Simulated | SharedComponent>(type: abstract new (...args: never[]) => T, entity: object, host: SimulatedHost): T {
    making = true;
    try {
        const object = new (type as unknown as new () => T)();
        Object.defineProperty(object, ENTITY, { value: entity });
        Object.defineProperty(object, HOST, { value: host });
        return object;
    } finally {
        making = false;
    }
}

/** @internal The entity an object of a simulated class or defined entity stands for, or undefined for anything else. */
export function entityOfObject(value: unknown): object | undefined {
    if (value instanceof Simulated) return value[ENTITY];
    if (value && typeof value === "object" && ENTITY in value) return (value as { [ENTITY]: object })[ENTITY];
    return undefined;
}

/**
 * Declares an entity made of components: `Simulated` classes and physics components like `Physics3D.Body`. Declare it at
 * the top level of a module:
 *
 *   export const Crate = defineEntity({
 *       crate: CrateBehavior,
 *       body: new Physics3D.Body({ type: "dynamic" }),
 *       box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
 *   });
 *
 * `Crate.spawn({ ... })`, `new CrateBehavior()` and `CrateBehavior.spawn({ ... })` make one in simulated code. Where two or
 * more entities have the class, spawn the one you mean by its name.
 */
export function defineEntity<const D extends EntityDefinition>(components: D): DefinedEntity<D> {
    const def: DefinedEntity<D> & { [IS_DEFINED_ENTITY]: true } = {
        [IS_DEFINED_ENTITY]: true,
        components: Object.freeze({ ...components }) as D,
        spawn(_values?: EntitySpawnValues<D>): EntityInstance<D> {
            const info = (def as unknown as { [DEFINED_ENTITY]?: DefinedEntityInfo })[DEFINED_ENTITY];
            throw simulatedOnly(`${info?.name ?? "Entity"}.spawn(...)`);
        },
        findAll(): EntityInstance<D>[] {
            const info = (def as unknown as { [DEFINED_ENTITY]?: DefinedEntityInfo })[DEFINED_ENTITY];
            const name = info?.name ?? "Entity";
            throw simulatedOnly(`${name}.findAll()`, `On the page, use sim.entities(${name}).`);
        },
    };
    return def;
}

/** @internal The defined entities bound so far. */
export const boundEntities: { readonly def: DefinedEntity; readonly info: DefinedEntityInfo }[] = [];

/** @internal What `@purrnet/vite`'s build adds after a `defineEntity` declaration. */
export function bindEntity(def: DefinedEntity, info: DefinedEntityInfo): void {
    Object.defineProperty(def, DEFINED_ENTITY, { value: Object.freeze(info) });
    boundEntities.push({ def, info });
}

/** @internal The defined entity's info, or a refusal if it wasn't bound by `@purrnet/vite`. */
export function entityInfo(value: unknown, asking: string): DefinedEntityInfo | null {
    if (!value || typeof value !== "object" || !(IS_DEFINED_ENTITY in value)) return null;
    const info = (value as { [DEFINED_ENTITY]?: DefinedEntityInfo })[DEFINED_ENTITY];
    if (!info) {
        throw new PurrError("PWB0016", `${asking}: this defineEntity isn't part of the built game. Add purr() from @purrnet/vite to vite.config, ` +
            "and include its file in tsconfig.json.");
    }
    return info;
}

/** @internal The live object of a `defineEntity` bundle that stands for `entity` on `host`'s page. */
export function definedEntityObject<D extends EntityDefinition>(
    info: DefinedEntityInfo, entity: object, host: SimulatedHost,
): EntityInstance<D> {
    const object: Record<PropertyKey, unknown> = {
        [ENTITY]: entity,
        [HOST]: host,
        get parent(): Entity | null { return host.parentOf(entity); },
        setParent(): never { throw simulatedOnly("setParent(...)"); },
        get localPosition(): Vec3 { return host.localPositionOf(entity) ?? Vec3.zero; },
        get localRotation(): Quat { return host.localRotationOf(entity) ?? Quat.identity; },
        get localScale(): Vec3 { return host.localScaleOf(entity) ?? Vec3.one; },
        get position(): Vec3 { return host.positionOf(entity) ?? Vec3.zero; },
        get rotation(): Quat { return host.rotationOf(entity) ?? Quat.identity; },
        get owner(): PlayerID { return host.ownerOf(entity) as PlayerID; },
        get isOwner(): boolean { return host.isOwner(entity); },
        get alive(): boolean { return host.isAlive(entity); },
        get local(): boolean { return false; },
        send(): never { throw simulatedOnly(`${info.name}.send(...)`); },
        giveOwnership(): never { throw simulatedOnly(`${info.name}.giveOwnership(...)`); },
        removeOwnership(): never { throw simulatedOnly(`${info.name}.removeOwnership()`); },
        snap(): never { throw simulatedOnly(`${info.name}.snap()`); },
        destroy(): never { throw simulatedOnly(`${info.name}.destroy()`); },
    };
    for (const slot of info.slots) {
        if (slot.kind === "simulated" && slot.simulated) {
            const cls = slot.simulated;
            Object.defineProperty(object, slot.key, {
                enumerable: true,
                get: () => host.simulatedFor(cls, entity),
            });
        } else if (slot.kind === "component" && slot.componentName) {
            const { componentName, part, key } = slot;
            Object.defineProperty(object, key, part === null ? {
                get(): never {
                    throw new PurrError("PWB0016", `${info.name}.${key} is a collider of its own that no TypeScript of the game names, so the match ` +
                        "doesn't keep which it is. Add the file that reads it to tsconfig.json.");
                },
            } : { enumerable: true, get: () => host.componentOf(entity, componentName, part) });
        }
    }
    return object as unknown as EntityInstance<D>;
}

/** @internal The classes bound so far, which the page's simulation hears events for. */
export const boundClasses: { readonly type: abstract new (...args: never[]) => Simulated; readonly info: SimulatedInfo }[] = [];
/** @internal The event classes bound so far, by their name in the game. */
export const boundEvents = new Map<string, { readonly type: Function; readonly info: EventInfo }>();

/** @internal What @purrnet/vite's build adds after an event class: binds it to its name in the game. */
export function bindEvent(type: abstract new () => MatchEvent, info: EventInfo): void {
    Object.defineProperty(type, EVENT, { configurable: true, value: Object.freeze(info) });
    boundEvents.set(info.name, { type, info });
}

/** @internal What the build says of an input class: its name in the game, and its fields, TypeScript's name to the game's. */
export interface InputInfo {
    readonly name: string;
    readonly game: Game;
    readonly fields: Readonly<Record<string, string>>;
}

/** @internal What @purrnet/vite's build adds after an input class, whose objects the page gives `sim.setInput`. */
export function bindInput(type: abstract new () => Input, info: InputInfo): void {
    Object.defineProperty(type, INPUT, { value: Object.freeze(info) });
}

/** @internal What the build said of `input`'s class, or null for anything but an input's object. */
export function inputInfo(input: unknown): InputInfo | null {
    if (!(input instanceof Input)) return null;
    return (input.constructor as unknown as { [INPUT]?: InputInfo })[INPUT] ?? null;
}

/** @internal Makes the events of `type` the page's handlers are handed: objects of its class, whose constructor refuses the page's own `new`. */
export function eventMaker(type: Function): (fill: (event: Record<string, unknown>) => void) => MatchEvent {
    const Made = function () {} as unknown as { new(): Record<string, unknown>; prototype: unknown };
    Made.prototype = type.prototype;
    return fill => {
        const event = new Made();
        fill(event);
        return Object.freeze(event) as unknown as MatchEvent;
    };
}

/** @internal The running simulations, which a class's statics read. */
export function hostStarted(host: SimulatedHost): void { hosts.push(host); }
export function hostStopped(host: SimulatedHost): void { hosts = hosts.filter(h => h !== host); }

/** `field` of a simulated class's objects on the page: `purr` of the entity's `component`, as the last frame showed it. */
function bindField(proto: Record<string, unknown>, field: string, component: Component, purr: string): void {
    let of: SimulatedHost | undefined, schema = -1; // Whose `at` is, and by which of its schemas
    let at: FieldAt | null = null;
    Object.defineProperty(proto, field, {
        configurable: true,
        get(this: Simulated | SharedComponent) {
            const host = this[HOST];
            if (host !== of || host.schemaGen !== schema) {
                at = host.fieldAt(component, purr);
                of = host;
                schema = host.schemaGen;
            }
            return host.fieldOf(this[ENTITY], at);
        },
        set(this: Simulated | SharedComponent, _: unknown) { throw pageWrites(this, field); },
    });
}

/** A getter or a setter the page hasn't says so, where JavaScript would give undefined for it, or keep a value of the page's own. */
function hideAccessor(on: object, name: string, of: string, get: boolean, set: boolean): void {
    const has = Object.getOwnPropertyDescriptor(on, name);
    const reads = get ? () => { throw new PurrError("PWB0015", `The page can't read ${of}'s ${name}. Read a field instead.`); } : has?.get;
    const sets = set ? () => { throw new PurrError("PWB0015", `The page can't set ${of}'s ${name}. Change it in a @command method the page calls.`); } : has?.set;
    Object.defineProperty(on, name, { configurable: true, ...reads && { get: reads }, ...sets && { set: sets } });
}

/** What a call of a command as a method sends. `asking` names the method in messages, and `named` its values in the order they're passed. */
function sends(asking: string, command: Command, named: Readonly<Record<string, string>>, more = ""): (host: SimulatedHost, given: readonly unknown[], entity?: object) => void {
    const values = Object.keys(named), sentAs = Object.values(named);
    return (host, given, entity) => {
        if (given.length > values.length) {
            throw new PurrError("PWB0013", `${asking} takes ${values.length ? values.join(", ") : "nothing"}, not ${given.length} values.${more}`);
        }
        const sent: Record<string, unknown> = {};
        sentAs.forEach((value, i) => { if (given[i] !== undefined) sent[value] = given[i]; });
        host.sendCommand(command, sent, entity);
    };
}

/** @internal A command for no entity, called on its class or its namespace: `Score.add(5)`, `Duel.restart()`. It goes to the page's match. */
export function sendsToMatch(asking: string, command: Command, named: Readonly<Record<string, string>>, more?: string): (...given: unknown[]) => void {
    const send = sends(asking, command, named, more);
    return (...given) => {
        const running = hosts.filter(h => h.matchesGame(command.game));
        if (!running.length) throw new PurrError("PWB0013", `${asking} needs a running match. Call it once the match started, and before it's closed.`);
        if (running.length > 1) {
            throw new PurrError("PWB0013", `${asking} can't tell which of this page's ${running.length} matches to send to. ` +
                `Name it: sim.send(${command.name}, { ${Object.values(named).join(", ")} }).`);
        }
        send(running[0]!, given);
    };
}

/**
 * @internal What @purrnet/vite's build adds after a simulated class: binds it to its component, singleton and commands
 * in the game's module, so the page reads its fields from the match and its commands are sent. A .purr component's too.
 */
export function bindSimulated(type: abstract new (...args: never[]) => Simulated | SharedComponent, info: SimulatedInfo): void {
    Object.defineProperty(type, SIMULATED, { configurable: true, value: Object.freeze(info) });
    classFields.delete(type);
    ownFields.delete(type);
    const simulated = type.prototype instanceof Simulated;
    if (simulated) boundClasses.push({ type: type as abstract new (...args: never[]) => Simulated, info });
    const proto = type.prototype as unknown as Record<string, unknown>;
    for (const [field, purr] of Object.entries(info.fields)) bindField(proto, field, info.component, purr);
    for (const [field, purr] of Object.entries(info.staticFields)) {
        const fallback = (type as unknown as Record<string, unknown>)[field];
        Object.defineProperty(type, field, {
            configurable: true,
            get() {
                const host = hosts.find(h => h.matchesGame(info.game));
                const all = host && info.statics ? host.singleValues(info.statics) : undefined;
                return all && purr in all ? all[purr] : fallback;
            },
            set(_: unknown) {
                throw new PurrError("PWB0015", `The page can't set ${info.name}.${field}. Change it in a @command method the page calls.`);
            },
        });
    }
    for (const { name, isStatic, get, set } of info.hidden ?? []) hideAccessor(isStatic ? type : proto, name, info.name, get, set);
    const more = simulated ? " Pass entity references explicitly. Omit physics components, PurrAnimator and the final sender?: Sender. The match supplies them." : "";
    for (const [name, { command, values: named }] of Object.entries(info.commands)) {
        if (!command.perEntity) { // A static one, called on the class: Score.add(5)
            Object.defineProperty(type, name, { configurable: true, writable: true, value: sendsToMatch(`${info.name}.${name}`, command, named, more) });
            continue;
        }
        const send = sends(`${info.name}.${name}`, command, named, more);
        Object.defineProperty(proto, name, {
            configurable: true,
            writable: true,
            value(this: Simulated | SharedComponent, ...given: unknown[]) {
                if (!(this instanceof Simulated || this instanceof SharedComponent) || !this[HOST]) {
                    throw new PurrError("PWB0013", `${info.name}.${name} must be called on an entity from sim.entities(${info.name}), not ${described(this)}`);
                }
                send(this[HOST], given, this[ENTITY]);
            },
        });
    }
    if (info.workers?.length) bindWorkers(type, info, info.workerHost);
    // A `@view async` method: not called again for an object while its last call there waits (three calls it each frame)
    for (const name of info.waits ?? []) {
        const view = Object.getOwnPropertyDescriptor(proto, name)?.value as ((this: object, model?: unknown) => unknown) | undefined;
        if (typeof view !== "function") continue;
        const waits = new ViewWaits();
        const value = function (this: object, model?: unknown): void {
            if (waits.waiting(this)) return;
            const wait = waits.enter(this);
            let returned: unknown;
            try {
                returned = view.call(this, model);
            } finally {
                waits.leave(wait, returned);
            }
        };
        Object.defineProperty(value, "length", { value: view.length }); // Whether it takes the model (instances)
        Object.defineProperty(proto, name, { configurable: true, writable: true, value });
    }
}

/**
 * @internal Which objects a `@view async` method still waits for: it isn't called again for one until the Promise its
 * last call there returned is settled. What it rejects with is reported once, as an error nothing caught is.
 */
export class ViewWaits {
    private readonly states = new WeakMap<object, ViewWait>();

    waiting(of: object): boolean {
        return this.states.get(of)?.pending === true;
    }

    /**
     * `of`'s view is about to be called: its call is the one that runs until `leave`, so a worker's task awaited in
     * it is known to be this call's. One state an object, so a frame's call makes no closure.
     */
    enter(of: object): ViewWait {
        let wait = this.states.get(of);
        if (!wait) {
            const states = this.states;
            const made: ViewWait = {
                pending: false,
                serial: 0,
                before: null,
                // A task this call awaits was cancelled, so the call never goes on: the next frame calls the view again,
                // with a state of its own, and nothing this call still does is taken for that one
                forget: () => {
                    made.pending = false;
                    if (states.get(of) === made) states.delete(of);
                },
                done: () => { made.pending = false; },
                failed: (error: unknown) => {
                    made.pending = false;
                    reportViewError(error);
                },
            };
            this.states.set(of, wait = made);
        }
        wait.pending = true;
        wait.serial++;
        wait.before = running;
        running = wait;
        return wait;
    }

    /** The call `enter` began returned `returned` (nothing where it threw): a Promise is waited for. */
    leave(wait: ViewWait, returned: unknown): void {
        running = wait.before;
        wait.before = null;
        if (!returned || typeof (returned as PromiseLike<unknown>).then !== "function") {
            wait.pending = false;
            return;
        }
        (returned as PromiseLike<unknown>).then(wait.done, wait.failed);
    }
}

/** What a `@view async` method rejected with, said once: as the page hears an error nothing caught. */
function reportViewError(error: unknown): void {
    // The work went with its game (built again, or closed): where the view is called again, it starts it again
    // ...and a program that stopped says so from every frame() already
    if (error instanceof PurrError && (error.code === "PWB0019" || error.code === "PWB0005")) return;
    const report = (globalThis as { reportError?: (error: unknown) => void }).reportError;
    if (typeof report === "function") report(error);
    else setTimeout(() => { throw error; });
}

/**
 * @internal After a live hot reload changes a component or static singleton's layout, define getters on existing
 * bound classes for any fields added in the reloaded schema so page code can read them without a full page reload.
 */
export function refreshSimulatedBindings(
    host: SimulatedHost,
    schemaTypes: readonly { readonly name: string; readonly fields: readonly { readonly name: string }[] }[],
): void {
    for (const { type, info } of boundClasses) {
        if (!host.matchesGame(info.game)) continue;
        const compSchema = schemaTypes.find(t => t.name === info.component.name);
        if (compSchema) {
            const proto = type.prototype as Record<string, unknown>;
            for (const f of compSchema.fields) {
                if (f.name.startsWith("_")) continue;
                if (f.name in proto) continue;
                bindField(proto, f.name, info.component, f.name);
            }
        }
        const staticsName = info.statics?.name ?? `${info.name}Statics`;
        const staticsSchema = schemaTypes.find(t => t.name === staticsName);
        if (staticsSchema) {
            for (const f of staticsSchema.fields) {
                if (f.name.startsWith("_")) continue;
                if (f.name in type) continue;
                const purrName = f.name;
                Object.defineProperty(type, purrName, {
                    configurable: true,
                    get() {
                        const active = hosts.find(h => h.matchesGame(info.game));
                        return active ? active.singleValuesByName(staticsName)?.[purrName] : undefined;
                    },
                    set(_: unknown) {
                        throw new PurrError("PWB0015", `The page can't set ${info.name}.${purrName}. Change it in a @command method the page calls.`);
                    },
                });
            }
        }
    }
}
