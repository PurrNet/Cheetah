// What the module purr web writes (game.js, game.d.ts) is typed by: the game, its components and singletons, and the
// values their fields hold.

/** A file of the game's build. */
export interface GameFile {
    readonly url: string;
    readonly size: number;
}

/** The built game: `import { game } from "./game/game.js"`. */
export interface Game {
    readonly name: string;
    /** Identifies the build. game.js and the game program must match. */
    readonly typesHash: string;
    /** @internal What a Consensus room's project knows the build by, and the most players it takes. */
    readonly simulation?: string;
    /** @internal */
    readonly players?: number;
    /** purr.js, which runs the game in the page. */
    readonly runtime: string;
    readonly program: GameFile;
    readonly pack: GameFile | null;
    /** Names of flags enums, whose values are numbers. Other enums use their members' names. */
    readonly flags: readonly string[];
}

/** One of the game's components: `import { Runner } from "./game/game.js"`. */
export interface Component<Value = unknown> {
    readonly kind: "component";
    /** Its name in the game, with its package's (`Box3D.Body`). */
    readonly name: string;
    readonly game: Game;
    /** Never set. Holds its value type for TypeScript. */
    readonly __value?: Value;
}

/** One of the game's singletons. */
export interface Singleton<Value = unknown> {
    readonly kind: "singleton";
    readonly name: string;
    readonly game: Game;
    /** Never set. Holds its value type for TypeScript. */
    readonly __value?: Value;
}

/** One of the game's commands, sent with `sim.send(Mark, { at })`. It runs on every machine. */
export interface Command<Values = unknown> {
    readonly kind: "command";
    readonly name: string;
    readonly game: Game;
    /** True if it runs on an entity, so `sim.send` needs one. */
    readonly perEntity: boolean;
    /** Defaults for text values left out of a send. */
    readonly texts?: Readonly<Record<string, string>>;
    /** Never set. Holds its value type for TypeScript. */
    readonly __values?: Values;
}

/** One of the game's events, heard with `sim.on(Hit, (hit, target) => ...)`. */
export interface GameEvent<Values = unknown> {
    readonly kind: "event";
    readonly name: string;
    readonly game: Game;
    /** Never set. Holds its value type for TypeScript. */
    readonly __values?: Values;
}

/** A float2 or int2. Reads as a Vec2. Send anything with x and y. */
export interface Vector2<T = number> {
    readonly x: T;
    readonly y: T;
}

/** A float3 or int3. Reads as a Vec3. Send anything with x, y and z, like a THREE.Vector3. */
export interface Vector3<T = number> {
    readonly x: T;
    readonly y: T;
    readonly z: T;
}

export interface Vector4<T = number> {
    readonly x: T;
    readonly y: T;
    readonly z: T;
    readonly w: T;
}

/** A quaternion. Reads as a Quat. Send anything with x, y, z and w. */
export interface Rotation {
    readonly x: number;
    readonly y: number;
    readonly z: number;
    readonly w: number;
}

/** An entity of the match, or a `local` one that only this machine has. */
export interface Entity {
    readonly parent: Entity | null;
    localPosition: import("./math.js").Vec3;
    localRotation: import("./math.js").Quat;
    localScale: import("./math.js").Vec3;
    /** Changes the parent at the end of the tick. Pass false to keep the local transform. */
    setParent(parent: Entity | null, worldPositionStays?: boolean): void;
    /** True if this machine's player owns it. */
    readonly isOwner: boolean;
    /** True if only this machine has it. Never sent, rolled back or hashed. */
    readonly local: boolean;
    /** False once it's destroyed. */
    readonly alive: boolean;
}
