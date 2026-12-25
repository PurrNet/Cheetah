// Whole numbers kept whole, which an i32's place takes with no Math.trunc: a `let` counted up from 0, a loop's counter,
// and a cell worked out with Math.floor.
import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class Receiver extends Simulated {
    slot: i32 = 1;
}

export class Grid extends Simulated {
    cells: i32[] = [0, 0, 0, 0, 0, 0, 0, 0];
    x = 2.5;
    last: i32 = 0;

    @on(Events.Started) static start() { Grid.spawn({}); Receiver.spawn({}); }

    @simulate tick() {
        let lap = 0;
        lap += 1;
        lap++;
        this.last = 4 + lap;
        for (let i = 0; i < 3; i++) this.cells[i] = 4 + i;
        let cell = Math.floor(this.x);
        if (cell > 7) cell = 7;
        this.cells[cell] = cell * 2;
        const half = Math.round(this.x) - 1;
        this.last = half;
        this.last = this.x > 0 ? Math.ceil(this.x) : 0;
        const kind = this.x > 0 ? 0 : 1;
        this.last = kind;
        const count = this.x < 0 ? this.last : this.x > 0 ? Math.round(this.x) : 0;
        this.last = count;
        const bar: i32 = Math.floor((this.last - 1) / 4);
        this.last = (this.last + bar) % 3;
        let cup = -1;
        for (const receiver of Receiver.findAll()) cup = receiver.slot;
        this.last = cup;
    }
}
