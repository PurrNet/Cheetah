// What turns a list round, puts in and takes out several at once, and makes one of a length.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

export class Turned extends Simulated {
    marks: i32[] = new Array(4).fill(0);
    squares: i32[] = Array.from({ length: 4 }, (_, i) => i * i);
    said = "";

    @on(Events.Started) static start(): void { Turned.spawn({}); }

    @on(Events.Spawned) turn() {
        this.marks.reverse();
        this.marks.unshift(3);
        this.marks.unshift(1, 2);
        this.marks.splice(1, 2, 7, 8, 9);
        this.marks.splice(4);
        this.marks.unshift(...this.squares, 5);
        this.marks.splice(1, 1, ...this.marks);
        this.squares.fill(1, 2);
        const last = [...this.squares].reverse();
        this.said = this.marks.join() + last.join();
    }
}
