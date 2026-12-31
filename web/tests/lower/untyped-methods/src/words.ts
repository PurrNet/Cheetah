// Methods and functions that say they always give one, where a line asks if they did: they are read as `string | undefined`.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

interface Holder { pick(i: i32): string }

class Bag implements Holder {
    words: string[] = ["a"];

    pick(i: i32): string { return this.words[i]!; }
}

function at(list: i32[], i: i32): i32 { return list[i]!; }

export class Words extends Simulated {
    bag = new Bag();
    list: i32[] = [7];
    said = "";
    sum: i32 = 0;

    @on(Events.Started) static start(): void { Words.spawn({}); }

    first(i: i32): string { return this.bag.words[i]!; }
    sure(i: i32): i32 { return this.list[i]!; } // (No line asks for this one)
    get last(): i32 { return this.list[this.list.length - 1]!; }
    say(word = "-") { this.said += word; }

    @on(Events.Spawned) fill() {
        const holder: Holder = this.bag;
        this.said = this.first(3) ?? "none";
        this.said += this.first(0) + (holder.pick(1) ?? "no");
        this.say(this.first(1));
        if (this.last === undefined) this.sum = 1;
        this.sum += this.sure(0) + this.last + (at(this.list, 4) ?? 3) + at(this.list, 0);
        const near = (i: i32) => this.list[i];
        if (near(3) === undefined) this.sum += 1;
    }
}
