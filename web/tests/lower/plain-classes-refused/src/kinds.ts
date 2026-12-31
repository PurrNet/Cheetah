import { Match, type f32, type i32 } from "@purrnet/cheetah";
import type { Fox } from "./fox.js";

export class Mind {
    state: i32 = 0;
    private at: f32 = 0;
    go(next: i32): boolean { this.at = Match.time; if (this.state === next) return false; this.state = next; return true; }
    since(): f32 { return Match.time - this.at; }
    is(state: i32): boolean { return this.state === state; }
    async later(): Promise<void> { await Match.wait(1); }
    twice(): Mind {
        this.state *= 2;
        return this; // expect: PTS0002
    }
    /** Changes the list the one it runs on is in, and looks at that one again. */
    jump(self: Fox): i32 { self.minds[0]!.go(1); return this.state; }
    say(): void { document.title = "mind"; } // expect: PTS0003
}

export class Deep extends Mind { depth: i32 = 0; }
export abstract class Shape { size: i32 = 0; } // expect: PTS0001
export class Of<T> { value: T | null = null; } // expect: PTS0001, PTS0001
export class Empty { go(): void {} } // expect: PTS0001
export class Odd {
    #hidden: i32 = 0; // (Kept as _hidden, and size's setter as a method)
    unset: i32; // expect: PTS0001, PTS0010
    then = (): void => {}; // expect: PTS0001
    set size(to: i32) { this.#hidden = to; }
}
/** The page's own, which a field without @local names. */
export class Hud {
    open = false;
    root: HTMLElement | null = null; // expect: PTS0001
}
export class Busy {
    total: i32 = 0;
    constructor(upTo: i32) { for (let i = 0; i < upTo; i++) this.total += i; }
}
