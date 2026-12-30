import type { i32 } from "@purrnet/cheetah";

export class Slot {
    item = "";
    count: i32 = 1;
    #opened = 0;
    open(): number { return ++this.#opened; }
}

export class Ping {
    constructor(readonly x: i32, readonly y: i32) {}
    next: Ping | null = null;
    sum(): number { return this.x + this.y; }
}

export class Whole {
    constructor(public size: i32) {}
}
