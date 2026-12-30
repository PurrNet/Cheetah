// A game whose lines the lowering loses once it's broken on purpose (web/tests/lost_lines.mjs), which the comments name
import { simulate, Simulated, type f32, type i32 } from "@purrnet/cheetah";

export class Gate extends Simulated {
    open: i32 = 0;
    shots: i32 = 0;
    speed: f32 = 0;

    @simulate tick() {
        let left: i32 = 3;
        while (left > 0) { // lost: early
            left -= 1; // lost: early
        }
        if (this.open > 2) {
            this.open = 0; // lost: skips
            this.shots = 1;
        } else {
            this.open += 1; // lost: half
        }
        this.fire(2); // lost: refused
        this.speed = Math.abs(this.speed); // wrong: misnames
        if (this.open > 3 && this.bump(1) || this.open > 4 && this.bump(2)) { // lost: one_side:30, one_side:63
            this.shots = 0;
        }
    }

    fire(by: i32) {
        this.shots += by;
    }

    bump(by: i32): boolean {
        this.open += by;
        return this.open > 5;
    }
}
