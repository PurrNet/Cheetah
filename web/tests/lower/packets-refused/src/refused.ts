import { MatchPacket, Session, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { hidden } from "./hidden.js";

class Slot { item = ""; }
abstract class Shape { size: i32 = 0; }
interface Tool { use(): void }

export class Holds extends MatchPacket {
    done: () => void = () => {}; // expect: PTS0001 includes: done is a function, which a packet can't hold. Use numbers
    element: HTMLElement | null = null; // expect: PTS0001 includes: element is an HTMLElement, which
    shape: Shape | null = null; // expect: PTS0001 includes: shape is a Shape, an abstract class
    either: Slot | i32 = 0; // expect: PTS0001 includes: either may be a Slot or something else
    list = []; // expect: PTS0001 includes: list needs the type of what's in it: list: i32[] = []
    map = new Map(); // (Map<any, any>: each says its own kind)
    tool: Tool | null = null; // expect: PTS0001 includes: tool has a method, use()
    rest: [i32, ...i32[]] = [0]; // expect: PTS0001 includes: whose length isn't one number
    inner = { at: Vec3.zero, call: () => {} }; // expect: PTS0001 includes: inner.call is a function
    from = hidden; // expect: PTS0001 includes: Export Hidden from its file
}

export class Asks extends MatchPacket {
    #kept = 0;
    constructor(readonly size: i32) { super(); } // expect: PTS0001 includes: Asks's constructor needs size
    kept(): number { return this.#kept; }
}

export const list = [class extends MatchPacket { a: i32 = 0; }]; // expect: PTS0001 includes: needs a name

export class Twice extends MatchPacket { a: i32 = 0; }

{
    class Twice extends MatchPacket { a: i32 = 0; } // expect: PTS0001 includes: This file has a packet called Twice too
    void Twice;
}

export class Sends extends Simulated {
    @simulate tick(): void {
        Session.sendPacket(new Twice()); // expect: PTS0003 includes: Session.sendPacket(...) can't be used in simulated code
    }

    @simulate listens(): void {
        Session.onPacket(Twice, () => {}); // expect: PTS0003 includes: Session.onPacket(...) can't be used in simulated code
    }
}
