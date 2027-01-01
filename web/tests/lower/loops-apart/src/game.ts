// Loops with more than one variable or step, and loops with a name that one in them goes on with or leaves.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

const WALLS: i32[][] = [[0, 1, 0], [1, 1, 1], [0, 0, 1]];

export class Maze extends Simulated {
    path: i32[] = [1, 2, 3, 4];
    open: i32 = 0;
    at: i32 = 0;

    @on(Events.Started) static start(): void { Maze.spawn({}); }

    @on(Events.Spawned) walk() {
        for (let i = 0, j = this.path.length - 1; i < j; i++, j--) {
            const first = this.path[i]!;
            this.path[i] = this.path[j]!;
            this.path[j] = first;
        }
        for (let i: i32 = 0, n: i32 = this.path.length; i < n; i++, this.at += 2) {
            if (this.path[i] === 2) continue;
            this.open += i;
        }
        for (this.at = 0; this.at < 3; this.at++) this.open += 1;
        rows: for (const row of WALLS) {
            for (const wall of row) {
                if (wall === 0) continue rows;
                if (this.open > 90) break rows;
            }
            this.open += 10;
        }
    }
}
