// What a struct can't be: each said where it is declared, once, however many places name it.
import type { f32, Geometry, i32, Vec3 } from "@purrnet/cheetah";

export type Cell = { x: i32; y: i32 };
export type Point = { x: i32; y: i32 };
export type Named = { name: string; at: Cell };
export type Tagged = { tags: i32[]; at: Cell };
export type Keyed = { byId: Map<i32, f32> };
export type Crowd = { all: Named[] };

export type Optional = {
    x: i32;
    y?: Date; // expect: PTS0001
};

export type Acts = {
    hp: i32;
    heal(by: i32): void; // expect: PTS0001
    onHit: (damage: i32) => void; // expect: PTS0001
};

export type Indexed = {
    [key: string]: i32; // expect: PTS0001
};

export type Holds = {
    when: Date; // expect: PTS0001
    mesh: Geometry.Mesh; // expect: PTS0001
    spot: { x: i32 }; // expect: PTS0001
    maybe: Date | null; // expect: PTS0001
    cells: Set<Cell>; // expect: PTS0001
    "two words": i32; // expect: PTS0001
};

export type Words = {
    default: i32;
    offset: Vec3;
    constructor: i32; // expect: PTS0006
    __proto__: i32; // expect: PTS0006
    fine: i32;
};

export type Transform = { x: f32 }; // expect: PTS0006
export type component = { x: f32 }; // expect: PTS0006
export type Nothing = {}; // expect: PTS0001

export interface Base { id: i32 }
export interface Derived extends Pick<Base, "id"> { hp: i32 } // expect: PTS0001 includes: Derived can't be made from Pick<Base, "id">. Write its fields in Derived.
export interface Twice { a: i32 } // expect: PTS0001
export interface Twice { b: i32 }

export type Link = {
    value: i32;
    next: Link; // expect: PTS0001
};
export type Hen = { egg: Egg }; // expect: PTS0001
export type Egg = { hen: Hen }; // expect: PTS0001
/** Through a list, a struct of itself has an end. */
export type Tree = { value: i32; kids: Tree[] };

// Named as a simulated class and as an enum of the game's
export type Holder = { x: i32 }; // expect: PTS0008
export type Mode = { x: i32 }; // expect: PTS0008

export type Either = Cell | Point;
export type Stance = "idle" | "wall-run";
export type Size = 1 | 2;
export type Both = Cell & { x: f32 }; // expect: PTS0001 includes: Both has two types for x. Give it one.
export type Piece = { y?: i32 };
export type Box<T> = { value: T };
export type Seed = i32;
