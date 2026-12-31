// Families the match can't keep, said where they're declared
import { Simulated, simulate, type f32, type i32 } from "@purrnet/cheetah";

/** One name, two types. */
export abstract class Mood { abstract go(): void; }
export class Calm extends Mood { depth: i32 = 1; go(): void {} }
export class Angry extends Mood { depth: f32 = 0.5; go(): void {} } // expect: PTS0001 includes: Angry.depth is a number and Calm.depth is an i32
export class Hopeful extends Mood { left?: i32; go(): void {} }
export class Sad extends Mood { left: i32 | null = null; go(): void {} } // expect: PTS0001 includes: Sad.left is an i32 or null and Hopeful.left is an i32 or undefined

/** One that no class is of. */
export abstract class Never { size: i32 = 0; abstract go(): void; } // expect: PTS0001 includes: Write one: class Idle extends Never { ... }
export interface Unused { go(): void } // expect: PTS0001

/** A method in one and a getter in another. */
export abstract class Tool { abstract use: () => i32; } // expect: PTS0001
export class Rod extends Tool { get use(): () => i32 { return () => 1; } }

/** Two apart. */
export class Left { a: i32 = 0; go(): void { this.a++; } }
export class Right { b: i32 = 0; go(): void { this.b++; } }

/** Above it is the page's. */
export class Page { root: HTMLElement | null = null; open(): void {} } // expect: PTS0001
export class Menu extends Page { items: i32 = 0; }

/** Above it is one of the library's. */
export class Wrong extends Error { code: i32 = 0; } // expect: PTS0001

export abstract class Of<T> { value: i32 = 0; abstract get(): T; } // expect: PTS0001
export class OfNumber extends Of<i32> { get(): i32 { return this.value; } }

/** One that keeps one of its own. */
export abstract class Chain { next: Chain | null = null; abstract go(): void; } // expect: PTS0001
export class Link extends Chain { go(): void { this.next?.go(); } }

/** Its overrides give something else. */
export abstract class Shape { abstract size(by: i32): number; }
export class Dot extends Shape { size(_by: i32): i32 { return 1; } } // expect: PTS0002 includes: give both the same type
export class Square extends Shape { side: f32 = 1; size(by: number): number { return this.side * by; } }

export class Zoo extends Simulated {
    mood: Mood = new Calm();
    never: Never | null = null;
    unused: Unused | null = null;
    tool: Tool = new Rod();
    either: Left | Right = new Left(); // expect: PTS0001 includes: Declare one with what they share
    menu: Menu | null = null;
    wrong: Wrong | null = null;
    of: Of<i32> = new OfNumber();
    chain: Chain = new Link();
    shape: Shape = new Dot();
    total: number = 0;

    @simulate go() {
        this.total += this.shape.size(1);
    }
}
