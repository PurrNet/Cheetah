import { simulate, Simulated, type i32 } from "@purrnet/cheetah";

enum Unsupported {
    Label = "red", // expect: PTS0001
    Fraction = 0.5, // expect: PTS0001
    TooLarge = 2147483648, // expect: PTS0001
    Random = Math.random(), // expect: PTS0001
}

const enum CellKind { Mirror = 1 }

export class BadValues extends Simulated {
    value: Unsupported = Unsupported.Label;
    caption = "";
    kind: i32 = CellKind.Mirror; // expect: PTS0001
    cells: i32[] = [CellKind.Mirror]; // expect: PTS0001

    @simulate step() {
        this.kind = CellKind.Mirror; // expect: PTS0001
        this.caption = `Player ${this.owner}`; // expect: PTS0002
    }
}
