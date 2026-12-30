// A number, a text or an enum's value put in a struct of a list is that struct's own, wherever it's read from
import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

export enum Dir { Up, Down }

type Cycle = { x: number; hp: i32; dir: Dir; name: string };

export class Tron extends Simulated {
    static most: i32 = 9;

    cycles: Cycle[] = [];
    full: i32 = 10;
    dir = Dir.Up;
    title = "one";

    @on(Events.Started) static start() { Tron.spawn(); }

    @on(Events.Spawned) deal() {
        this.cycles.push({ x: this.position.x, hp: this.full, dir: this.dir, name: this.title });
        this.cycles.push({ x: 0, hp: Tron.most, dir: Dir.Down, name: "two" });
        this.cycles.push({ x: this.cycles[0]!.x, hp: this.full + 1, dir: this.cycles[0]!.dir, name: this.title + "!" });
    }

    @simulate step() {
        for (const c of this.cycles) {
            c.hp -= 1;
            c.x += 1;
            c.dir = Dir.Up;
            c.name += ".";
        }
    }
}
