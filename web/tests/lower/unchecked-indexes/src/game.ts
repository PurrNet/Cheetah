// A project with noUncheckedIndexedAccess, where TypeScript has each `list[i]` be undefined past the end: `list[i]!` is
// the one that is there, whatever is asked of it
import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

class Room {
    constructor(public shop = false, public exits: i32[] = []) {}
}

export class Run extends Simulated {
    rooms: Room[] = [];
    steps: i32[] = [4, 5];
    names: string[] = ["cave"];
    at: i32 = 0;
    sum: i32 = 0;
    said = "";

    @on(Events.Started)
    static begin(): void {
        const run = Run.spawn({});
        run.rooms.push(new Room(true, [7, 8]));
    }

    @simulate
    walk(): void {
        this.sum = this.rooms[this.at]!.exits.length;
        const { shop } = this.rooms[this.at]!;
        if (shop) this.sum += this.steps[this.at + 1]!;
        const room: Room = { ...this.rooms[this.at]! };
        this.sum += room.exits[this.at]! * 10;
        this.said = this.names[this.at]! + this.rooms[this.at]!.exits[this.at + 1]!;
        this.rooms[this.at]!.exits.push(this.steps[this.at] ?? 1);
    }
}
