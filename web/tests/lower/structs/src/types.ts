// Structs declared in a file with no simulated class: the game's code names them, so the game declares them.
import type { f32, i32, PlayerID, Quat, Vec2, Vec3 } from "@purrnet/cheetah";

export enum Kind { Grass, Rock, Water }

/** A place on the board. */
export type Cell = { x: i32; y: i32 };

/** An interface of the same shape is a struct too. */
export interface Piece {
    /** Where it stands. */
    at: Cell;
    kind: Kind;
    weight: f32;
    owner: PlayerID;
    name: string;
    facing: Quat;
    nudge: Vec2;
}

/** Lists, a Map and a Set in a struct, and a list of itself. */
export type Region = {
    name: string;
    cells: Cell[];
    costs: Map<i32, f32>;
    seen: Set<i32>;
    parts: Region[];
    center: Vec3;
};
