// Constants outside the classes that the match can't have, each with what to write instead.
import { Simulated, simulate, type i32 } from "@purrnet/cheetah";

interface Stat { hp: i32; name: string }
const STATS: Stat[] = [{ hp: 3, name: "rat" }];
const LIMITS = { low: 1, high: 4, none: null };
const ROWS = [{ low: 1 }, { low: 2, top: 3 }];
const PAIR = ["a", 3] as const;
type Key = "low" | "high";
const MIXED = { low: 1, high: "two" };
const LOOSE = { low: { hp: 1 }, high: { hp: 2, armor: 3 } };
const DEEP: Partial<Record<Key, Partial<Record<Key, number>>>> = { low: { high: 2 } };
const RATIO = window.devicePixelRatio;
const ENDLESS = NaN;
const canvas = document.createElement("canvas");
const TUNED = { speed: 3 };
let score = 0;
export function onSlide(to: number) { TUNED.speed = to; score += 1; }

export class Game extends Simulated {
    most: i32 = Infinity; // expect: PTS0002 includes: An i32 has no Infinity. Use 2147483647.
    level: i32 = 0; sum = 0; name = ""; stat: Stat = { hp: 1, name: "" }; key: Key = "low";
    next(): Key { this.level += 1; return "high"; }

    @simulate types() {
        const limits = LIMITS; // expect: PTS0003 includes: LIMITS has no type of its own. Write one: const LIMITS: Limits = { ... }.
        this.sum = ROWS[this.level]!.low; // expect: PTS0003 includes: ROWS has no type of its own. Write one: const ROWS: Row[] = [ ... ].
        this.name = `${PAIR[this.level as 0 | 1]}`; // expect: PTS0003 includes: PAIR holds values of different types. Write it as an object, with a name for each.
        this.name = `${MIXED[this.key]}`; // expect: PTS0002 includes: MIXED can't be read by a key that changes. Use a switch.
        const stat = LOOSE[this.key]; // expect: PTS0003 includes: LOOSE has no type of its own. Write one: const LOOSE: Record<Key, Loose> = { ... }.
        this.sum = DEEP[this.key]?.[this.next()] ?? 0; // expect: PTS0002 includes: this.next() may not run here. Put what it gives in a variable first.
    }
    @simulate page() {
        this.sum = RATIO; // expect: PTS0003 includes: RATIO is worked out on the page. Write its value out.
        this.sum = ENDLESS; // expect: PTS0002 includes: ENDLESS is NaN, which the match has no number for. Use a finite number.
        const least: i32 = -Infinity; // expect: PTS0002 includes: An i32 has no Infinity. Use -2147483648.
        this.sum = canvas.width; // expect: PTS0003 includes: canvas belongs to the page. Use it in View(() => ...).
    }
    @simulate changed() {
        this.sum = TUNED.speed; // expect: PTS0003 includes: TUNED changes while the game runs. Make it a static field of a simulated class.
        this.sum = score; // expect: PTS0003 includes: score changes while the game runs. Make it a static field of a simulated class.
    }
    @simulate shared() {
        this.stat = STATS[this.level]!; // expect: PTS0002 includes: this.stat
        this.stat.hp -= 1;
    }
}
