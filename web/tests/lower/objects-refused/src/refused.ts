// Objects with no named type that the match can't have, each with what to write instead.
import { Simulated, simulate, type i32 } from "@purrnet/cheetah";

interface Cell { x: i32; y: i32 }
type Side = "left" | "right";

export class Game extends Simulated {
    n: i32 = 0; name = "a"; cells: Cell[] = []; list: i32[] = [];
    byName: { [name: string]: i32 } = {}; // expect: PTS0001 includes: The match can't have [name: string] in an object. Use a Map.
    bySide: { [side in Side]: i32 } = { left: 0, right: 0 }; // expect: PTS0001 includes: The match can't have [side in Side] in an object. Use a Map.
    acts: { run(): void }[] = []; // expect: PTS0001 includes: The match can't keep the function run in an object. Call a method instead.

    @simulate made() {
        const none = { at: null, n: 1 }; // expect: PTS0001 includes: The match can't tell the type of at. Give the object one: const spot: Spot = { ... }.
        const empty = { list: [], n: 1 }; // expect: PTS0001 includes: The match can't tell the type of list. Give the object one: const spot: Spot = { ... }.
        const nothing = {}; // expect: PTS0001 includes: {} has no fields. Use a Map.
        const acts = { n: 1, run: () => { this.n = 1; } }; // expect: PTS0001 includes: The match can't keep the function run in an object. Call a method instead.
        const method = { n: 1, run() { return 1; } }; // expect: PTS0001 includes: The match can't keep the function run in an object. Call a method instead.
        const read = { get n() { return 1; } }; // expect: PTS0001 includes: An object can't have get n here. Write n: value.
        const named = { [this.name]: 1 }; // expect: PTS0001 includes: The match can't tell which field [this.name] is. Use a Map.
        const gears = { "0": 1, "1": 5 }; // expect: PTS0001 includes: The match can't have "0" as a field. Write the object outside the class, as a const.
        const all = { ...this }; // expect: PTS0001 includes: The match can't spread this here. Write each field as field: value.
    }

    // Given to a type that has something else
    @simulate given() {
        const half = { x: this.n / 2, y: 1 }; // expect: PTS0005 includes: this.n / 2 may be a fraction, and an i32 is needed.
        this.cells.push(half);
    }
}
