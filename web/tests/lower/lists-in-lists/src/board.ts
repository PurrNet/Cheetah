// Lists in lists: a grid read and changed through its field, made by literals, `map` and `Array.from`, and a place in it
// that is worked out once, before what comes after it.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

const LEVEL = [[1, 0, 1], [0, 2, 0]];
type Piece = { kind: i32; hp: i32 };

export class Board extends Simulated {
    cells: i32[][] = LEVEL.map(row => [...row]);
    seen: boolean[][] = Array.from({ length: 2 }, () => new Array<boolean>(3).fill(false));
    hands: Piece[][] = [[], []];
    heights: number[][] = [[1, 2], [3]];
    turn: i32 = 0;
    said = "";

    next(): i32 { this.turn += 1; return this.turn % 2; }

    at(x: number, y: number): i32 { return this.cells[Math.floor(y)]?.[Math.floor(x)] ?? -1; }

    @on(Events.Started) static start(): void { Board.spawn({}); }

    @on(Events.Spawned) play() {
        this.cells[1]![2] = 3;
        this.cells[0]![0]! += 4;
        this.cells[1]!.push(7);
        this.cells.push([5, 6]);
        this.hands[0]!.push({ kind: 1, hp: 3 });
        this.hands[0]![0]!.hp -= 1;
        this.heights[1]!.push(0.5);

        const row = this.cells[2]!;
        row.push(8);
        for (const cells of this.cells) for (const cell of cells) this.turn += cell;
        for (const [first, second] of this.cells) this.turn += first! * (second ?? 1);

        // Found once, and before what is worked out after it
        this.cells[this.next()]!.pop();
        this.cells[this.next()]!.push(this.next());
        let i = 1;
        const was = this.cells[i]![--i]!;
        const width = this.cells[this.next() + 5]?.length ?? 0;
        this.said = `${was} ${width} ${this.at(1.5, 0.5)} ${this.cells.flat().join()} ${this.seen.map(r => r.length).join()}`;

        const next = this.cells.map(r => r.map(v => v + 1));
        this.cells = next;
        this.cells.sort((a, b) => a.length - b.length);
    }
}
