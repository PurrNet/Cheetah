// A list or a struct made of itself, line after line: what each may share is found in as many steps as there are lines
import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

type Move = { from: i32; to: i32 };
type Board = { cells: i32[]; turn: i32 };

export class Game extends Simulated {
    n: i32 = 0;

    @on(Events.Started) static start() { Game.spawn(); }

    static add(list: Move[], from: i32): Move[] {
        const more = [...list];
        more.push({ from, to: 0 });
        return more;
    }

    static step(b: Board, by: i32): Board { return { cells: [...b.cells, by], turn: b.turn + 1 }; }

    static moves(): Move[] {
        let out: Move[] = [];
        out = Game.add(out, 0);
        out = Game.add(out, 1);
        out = Game.add(out, 2);
        out = Game.add(out, 3);
        out = Game.add(out, 4);
        out = Game.add(out, 5);
        out = [...out, { from: 6, to: 0 }];
        out = [...out, { from: 7, to: 0 }];
        out = out.filter(m => m.from !== 2);
        out = out.filter(m => m.from !== 3);
        return out;
    }

    static board(): Board {
        let b: Board = { cells: [], turn: 0 };
        b = Game.step(b, 1);
        b = Game.step(b, 2);
        b = Game.step(b, 3);
        b = Game.step(b, 4);
        b = Game.step(b, 5);
        b = Game.step(b, 6);
        return b;
    }

    @simulate play() {
        const b = Game.board();
        this.n = Game.moves().length * 100 + b.cells.length * 10 + b.turn;
    }
}
