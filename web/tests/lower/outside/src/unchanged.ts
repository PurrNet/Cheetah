// What the page does with a constant that changes nothing of it: a copy, another list beside it, a place that is given another object.
import { Events, Simulated, Vec3, on, simulate, view, type i32 } from "@purrnet/cheetah";
import { Kind, type Rules } from "./rules";

const ROW = [1, 2], ASIDE = [3, 4], HELD = [5, 6], SHOWN = [7, 8], GIVEN = [9, 1], READ = [2, 3], KEPT = [4, 5];
const BASE: Rules = { speed: 1, lives: 2, at: Vec3.zero, gaps: [1], kind: Kind.Rat, title: "a" };
const MORE: Rules = { speed: 2, lives: 3, at: Vec3.zero, gaps: [2], kind: Kind.Orc, title: "b" };

export function copies() {
    const row = ROW.slice(), rules = { ...BASE, gaps: [...BASE.gaps] }, { gaps, ...rest } = BASE;
    row.push(3);
    [...ROW].sort().reverse();
    ROW.concat(row).push(1);
    ROW.map(n => n * 2).pop();
    structuredClone(ROW).push(4);
    rules.lives = 4;
    rules.gaps.push(gaps.length);
    rest.lives = 5;
    const own = Object.assign({}, BASE), other = { lives: 1 };
    own.lives = 6;
    Object.assign(other, BASE).lives = 7;
    return [row, rules, rest, own];
}

const store = { row: ASIDE, counts: [0], rules: MORE }, byName = new Map<string, number[]>([["a", HELD]]), rows = [ASIDE, HELD];
export function beside(ui: { set(key: string, value: unknown): void }) {
    store.counts.push(store.row.length);
    store.row = [1];
    byName.delete("a");
    rows.push([1]);
    rows[0] = [2];
    rows.length = 1;
    rows.sort((a, b) => a.length - b.length);
    const said: number[] = [];
    HELD.forEach(n => said.push(n));
    for (const n of rows[1]!) said.push(n);
    for (const [key, value] of Object.entries(MORE)) ui.set(key, value);
    return said;
}

class List {
    items: number[] = [];
    constructor(readonly shown: readonly number[]) {}
    keep(items: number[]) { this.items = [...items, ...this.shown]; this.items.push(0); }
}
class Pile { items: number[] = []; keep(items: number[]) { this.items = items; this.items.push(1); } }
export const list = new List(SHOWN), pile = new Pile();
list.keep(GIVEN);
pile.keep([1]);
const longest = (a: number[], b: number[]) => a.length > b.length ? a : b;
export const top = [...longest(READ, [1, 2, 3])].reverse(), size = longest(READ, KEPT).length;

export class Kept extends Simulated {
    at: i32 = 0;
    sum = 0;
    @view show() { const row = [...ROW]; row.push(this.sum); }
    @on(Events.Started) static start() { Kept.spawn(); }
    @simulate tick() {
        this.sum = ROW[this.at]! + ASIDE[this.at]! + HELD[this.at]! + SHOWN[this.at]! + GIVEN[this.at]! + READ[this.at]! + KEPT[this.at]!;
        this.sum += BASE.lives + MORE.lives + BASE.gaps[this.at]! + MORE.gaps[this.at]!;
    }
}
