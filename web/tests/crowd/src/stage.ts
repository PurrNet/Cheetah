// What of the crowd's page is a renderer's: main.ts plays and times it the same with each (three.ts, babylon.ts).
import type { Simulation } from "@purrnet/cheetah";
import type { Member } from "./crowd.js";

/** A thing the page moves by itself (`by=hand`). */
export interface Thing {
    place(x: number, y: number, z: number): void;
    turn(x: number, y: number, z: number, w: number): void;
    resize(x: number, y: number, z: number): void;
    show(shown: boolean): void;
    remove(): void;
}

export interface Stage {
    /** Loads the match, to be shown by this renderer's package. */
    load(): Promise<Simulation>;
    /** Has the match's entities of a kind shown, each by a mesh of its own or all by one. */
    show(sim: Simulation, kind: new () => Member, instanced: boolean): void;
    /** A mesh as `show` gives each, in the scene. */
    add(): Thing;
    /** The renderer's own work on what stands where, which a draw does. */
    matrices(): void;
    /** Draws the scene, or null on a page that draws nothing. */
    readonly draw: (() => void) | null;
    /** What is on the page, as one number: every object's place, turn, size and world matrix. */
    hash(): string;
}

/** Adds numbers up to one, by their bits. */
export function hashing(): { add(x: number): void; said(): string } {
    let hash = 0x811c9dc5;
    const value = new Float32Array(1), bits = new Uint32Array(value.buffer);
    return {
        add(x) {
            value[0] = x;
            hash = Math.imul(hash ^ bits[0]!, 16777619);
        },
        said: () => (hash >>> 0).toString(16),
    };
}
