// Lists a method makes with no type, parts of a list, a list as one text, and a text's characters
import { Events, on, Simulated, simulate, Vec3, type f32, type i32 } from "@purrnet/cheetah";

export class Bag extends Simulated {
    @on(Events.Started) static start() { Bag.spawn({}); }

    slots: i32[] = [3, 1, 2];
    names: string[] = [];
    weights: f32[] = [];
    at: i32 = 0;
    speed: f32 = 1.5;
    text = "bag";

    @on(Events.Spawned) filled() {
        const start = [0, 0, 0]; // Whole, whatever is put in it, so an i32's place takes them
        start[1] = this.at;
        start.push(this.slots.length);
        this.at = start[3]!;
        this.slots = [...start];
        const half = [this.speed, 1];
        this.weights = half;
        const free = [];
        for (let i = 0; i < 4; i++) free.push(i * 2);
        while (free.length > 0) this.slots.push(free.pop()!);
        const names = ["a", this.text], spots = [Vec3.zero, new Vec3(1, 0, 0)];
        this.names = [...names, `${spots.length}`];
    }

    @simulate shown() {
        this.slots = this.slots.slice(1);
        const last = this.names.slice(-2), some = this.slots.slice(0, this.at);
        this.text = last.join("/") + some.join();
        const first = this.text[0], next = this.text[this.at] ?? "-";
        if (first !== undefined) this.text = first + next;
        for (const letter of this.text) if (letter === "a") this.at += 1;
    }
}
