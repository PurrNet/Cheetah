import { Events, on, Simulated, type f32, type i32 } from "@purrnet/cheetah";

interface Shape { area: f32; readonly corners: i32[] }
class Square implements Shape {
    side: f32 = 1;
    get area(): f32 { return this.side * this.side; }
    get corners(): i32[] { return [1, 2, 3, 4]; }
}
class Blob implements Shape { area: f32 = 3; corners: i32[] = []; }
interface Sized { size: f32; deep: i32; name: string | undefined }
class Hole implements Sized {
    r: i32 = 2;
    get size() { return JSON.parse("2"); } // expect: PTS0002 includes: size has no type in Hole. Write get size(): number.
    get deep(): f32 { return this.r; } // expect: PTS0002 includes: deep is a number in Hole and an i32 in Step. Give both the same type.
    get name(): string | undefined { return "hole"; } // expect: PTS0002 includes: name is a string or undefined in Hole and a string in Step. Give both the same type.
}
class Step implements Sized { size: f32 = 3; deep: i32 = 1; name = "step"; }
interface Pair { at: Spot; n: i32 }
interface Spot { x: i32 }

class Table extends Simulated {
    shapes: Shape[] = [];
    holes: Sized[] = [new Hole(), new Step()];
    wide: f32 = 0;
    #scores: i32[] = [];
    pair: Pair = { at: { x: 1 }, n: 2 };
    n: i32 = 0;

    get even(): i32[] { return this.#scores.filter(s => s % 2 === 0); }

    @on(Events.Started) static start(): void { Table.spawn(); }

    @on(Events.Spawned) fill(): void {
        this.shapes.push(new Square(), new Blob());
        this.shapes[1]!.area = 4; // expect: PTS0002 includes: area has no setter. Add set area(v).
        [this.shapes[1]!.area] = [4]; // expect: PTS0002 includes: area has no setter. Add set area(v).
        this.n = this.shapes[0]!.corners.length; // expect: PTS0002 includes: corners is a getter in some classes of Shape and a field in others. Make it a getter in each, or a field in each.
        for (const hole of this.holes) this.wide += hole.size;
        for (const hole of this.holes) this.wide += hole.deep;
        for (const hole of this.holes) if (hole.name === "step") this.n += 1;
        this.even.push(2); // expect: PTS0002 includes: this.even is a getter, which gives the match a copy. Change the field itself.
        ({ at: { x: this.n } } = this.pair); // expect: PTS0002 includes: This sets too much at once. Set each on a line of its own, like this.speed = other.speed.
    }
}
