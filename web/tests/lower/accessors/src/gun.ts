import type { i32 } from "@purrnet/cheetah";

export class Gun {
    #left: i32 = 3;
    get left(): i32 { return this.#left; }
    set left(to: i32) { this.#left = Math.max(0, to); }
    get empty(): boolean { return this.#left === 0; }
}

/** One whose classes each have a setter for its field. */
export interface Switch { on: boolean; turned(): i32 }

export class Lever implements Switch {
    private turns: i32 = 0;
    get on(): boolean { return this.turns % 2 === 1; }
    set on(to: boolean) { if (to !== this.on) this.turns++; }
    turned(): i32 { return this.turns; }
}

export class Button implements Switch {
    private held: boolean = false;
    get on(): boolean { return this.held; }
    set on(to: boolean) { this.held = to; }
    turned(): i32 { return this.held ? 1 : 0; }
}
