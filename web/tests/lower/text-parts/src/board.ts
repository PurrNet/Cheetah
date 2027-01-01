// What a text is cut into and made of: split, repeat, padStart and padEnd
import { Events, on, Simulated, simulate, type i32 } from "@purrnet/cheetah";

export class Board extends Simulated {
    names: string[] = [];
    row = "a,b,,c";
    line = "";
    score: i32 = 7;

    @on(Events.Started) static open() {
        Board.spawn({});
    }

    @on(Events.Spawned) start() {
        this.names = this.row.split(",");
        for (const letter of this.row.split("")) this.line += letter.repeat(2);
    }

    @simulate tick() {
        const [first] = this.row.split(this.line), words = this.names.map(n => n.padEnd(this.score, "."));
        this.line = `${String(this.score).padStart(4, "0")} ${first ?? ""} ${words.join(" ")} ${this.line.padStart(8)}`.split(" ")[1] ?? "none";
        this.score = this.line.split("o").length;
    }
}
