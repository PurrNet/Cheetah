// Functions outside the classes that the match can't have, and what to write
import { simulate, Simulated, view, type i32 } from "@purrnet/cheetah";
import * as Page from "./page.js";

let made = 0;
function next(): i32 { return ++made; }
class Ids { static last = 0; static next(): i32 { return ++Ids.last; } }
function first<T>(list: T[]): T | undefined { return list[0]; } // expect: PTS0002 includes: Remove the type parameters from first.
function heal(m: Hero) { m.hp += 1; }
const one = (n: i32) => n + 1, two = (n: i32) => n + 2;
function shout(n: i32) { return Page.title(n); }
function parsed(text: string): number { return parseFloat(text); } // expect: PTS0003 includes: parseFloat is part of JavaScript

export class Hero extends Simulated {
    hp: i32 = 1;
    list: i32[] = [1];

    @simulate counts() { this.hp = next(); } // expect: PTS0003 includes: next uses made, which the match doesn't have. Make it a static field of a Simulated class.
    @simulate countsToo() { this.hp = Ids.next(); } // expect: PTS0003 includes: Ids.next uses last, which the match doesn't have. Make it a static field of a Simulated class.
    @simulate shows() { this.hp = Page.title(2); } // expect: PTS0003 includes: Page.title uses document, which belongs to the page. Call it in View(() => ...).
    @simulate through() { this.hp = shout(2); } // expect: PTS0003 includes: shout uses document, which belongs to the page. Call it in View(() => ...).
    @simulate beside() { this.hp = one(2); } // expect: PTS0003 includes: one has a line with others. Give it one of its own.
    @simulate generic() { this.hp = first(this.list) ?? 0; }
    @simulate parses() { this.hp = Math.trunc(parsed("2")); }
    @view draw() { heal(this); } // expect: PTS0007 includes: draw, which runs on the page, can't call heal: it changes hp (game.ts:9), which only the match can.
    @simulate heals() { heal(this); }
    @simulate mistyped() { this.hp = Math.trunc(Page.wrong(2)); }
}

heal(new Hero()); // expect: PTS0007 includes: The page can't call heal: it changes hp (game.ts:9)
