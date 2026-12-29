import {
    command, Events, Input, MatchEvent, noPlayer, on, Quat, simulate, Simulated, Vec2, Vec3, View, viewCall,
    type Devices, type f32, type i32, type Sender,
} from "@purrnet/cheetah";
import { Kind, type Cell, type Piece as BoardPiece, type Region } from "./types.js";

/** Declared beside the class that uses it. */
type Score = { points: i32; streak: i32 };

/** An event carries structs as it carries values. */
export class Moved extends MatchEvent {
    from: Cell = { x: 0, y: 0 };
    path: Cell[] = [];
}

/** An input holds a struct of numbers. */
export class Aim extends Input {
    at: Cell = { x: 0, y: 0 };
    move: Vec2 = Vec2.zero;

    sample(devices: Devices) {
        this.at.x = devices.keyboard.space.down ? 1 : 0;
        this.at = { x: this.at.x, y: 2 };
    }
}

export class Board extends Simulated {
    static best: Score = { points: 0, streak: 0 };
    static regions: Region[] = [];

    // A field's starting value is a constant: what isn't said is the field's zero
    home: Cell = { x: 3, y: 4 };
    origin: Cell = { x: 0, y: 0 };
    piece: BoardPiece = { at: { x: 1, y: 0 }, kind: Kind.Rock, weight: 2.5, owner: noPlayer, name: "rook", facing: Quat.identity, nudge: new Vec2(1, 2) };
    cells: Cell[] = [{ x: 1, y: 1 }, { x: 0, y: 2 }];
    pieces: BoardPiece[] = [];
    byId: Map<i32, Cell> = new Map();
    byName = new Map<string, BoardPiece>();
    score: Score = { points: 0, streak: 0 };
    total: i32 = 0;

    @on(Events.Started)
    static start() {
        Board.spawn({ home: { x: 5, y: 6 }, cells: [{ x: 7, y: 8 }] });
        Board.best = { points: 1, streak: 0 };
        const all: Region = { name: "all", cells: [], costs: new Map(), seen: new Set(), parts: [], center: Vec3.zero };
        all.parts.push({ name: "north", cells: [{ x: 0, y: 1 }], costs: new Map(), seen: new Set(), parts: [], center: Vec3.up });
        all.costs.set(1, 2.5);
        all.seen.add(3);
        Board.regions.push({ ...all });
    }

    @simulate tick(aim: Aim) {
        // A local, a copy, a field of a field
        const next: Cell = { x: this.home.x + aim.at.x, y: this.home.y };
        const before: Cell = { ...this.home };
        this.home = next.x > before.x ? { ...next } : { x: 0, y: 0 };
        this.home.x += 1;
        this.piece.at.y = this.home.y;
        this.piece.at = { ...next };
        this.piece.name = `${this.piece.name}!`;

        // A list of structs: its elements read, a plain field of one set, one replaced
        this.cells.push({ x: next.x, y: next.y });
        this.cells.push({ ...next });
        this.cells[0]!.x = this.cells[1]!.y + 1;
        this.cells[1] = { x: 9, y: 9 };
        this.cells.splice(0, 0, Board.mirrored(next));
        if (this.cells.length > 64) this.cells = Board.line(2);
        this.cells.sort((a, b) => a.x - b.x);
        for (const cell of this.cells) this.total += cell.x + cell.y;
        const first: Cell = this.cells.length > 0 ? { ...this.cells[0]! } : { x: -1, y: -1 };
        this.total += first.x;

        // A Map of structs: read, set whole, a value changed by copying it
        this.byId.set(next.x, { ...next });
        const found: Cell = this.byId.get(3) ?? { x: 0, y: 0 };
        const held: Cell = { ...this.byId.get(next.x)! };
        held.y += found.y;
        this.byId.set(next.x, { ...held });
        for (const [id, cell] of this.byId) this.total += id + cell.y;
        this.total += this.byId.get(next.x)!.x;
        // A variable names a Map's value to read it, and one that may not be there is asked for as an object is
        const kept: Cell = this.byId.get(next.x)!;
        const maybe = this.byId.get(7);
        if (maybe) this.total += maybe.x + kept.y;
        if (!maybe) this.total -= 1;
        if (maybe !== undefined && maybe.y > 0) this.home = { ...maybe };

        // An element with text in it is changed by copying it
        if (this.pieces.length > 0) {
            const moved: BoardPiece = { ...this.pieces[0]! };
            moved.name = "moved";
            moved.at.x += 1;
            this.pieces[0] = { ...moved };
            this.pieces[0]!.weight = this.pieces[0]!.weight * 2;
            this.pieces[0]!.at.x = 4;
            this.pieces[0]!.at = { ...next };
        }
        // A struct in a struct is the same one in the copy, until that is given its own
        const king: BoardPiece = { ...this.piece };
        king.at = { ...king.at };
        this.byName.set("king", { ...king });

        // Statics, and a struct through helper methods
        Board.best.points = Math.max(Board.best.points, this.total);
        this.score = this.bumped(this.score, 2);
        if (Board.near(this.home, next)) this.send(Moved, { from: { ...before }, path: [{ ...next }, { x: 0, y: 0 }] });
        if (Board.regions.length > 0) this.total += Board.regions[0]!.parts.length + Board.regions[0]!.cells.length;
    }

    /** The page's own method, handed a struct and a list of them as plain objects. */
    @viewCall mark(at: Cell, path: Cell[]) {
        console.log(at.x, path.length);
    }

    @simulate shows() {
        // A View copies the fields it reads of a struct, or the struct where it reads it whole
        const here: Cell = { ...this.home };
        View(() => { console.log(here.x, this.piece.at.y, this.piece.name.length, Board.best.points, here); });
        this.mark(this.home, this.cells);
    }

    /** A list a method made is returned as it is. */
    static line(length: i32): Cell[] {
        const out: Cell[] = [];
        for (let x: i32 = 0; x < length; x++) out.push({ x, y: 0 });
        return out;
    }

    /** A struct in and a struct back: what it returns is new. */
    bumped(score: Score, by: i32): Score {
        const out: Score = { ...score };
        out.points += by;
        out.streak = score.streak + 1;
        return out;
    }

    static mirrored(cell: Cell): Cell {
        return { x: cell.y, y: cell.x };
    }

    static near(a: Cell, b: Cell): boolean {
        return Math.abs(a.x - b.x) + Math.abs(a.y - b.y) <= 1;
    }

    @on(Moved) moved(e: Moved) {
        this.origin = { ...e.from };
        for (const step of e.path) this.total += step.x;
    }

    /** The page sends a struct, and a list of structs of values. */
    @command place(at: Cell, more: Cell[], piece: BoardPiece, sender?: Sender) {
        if (sender !== this.owner) return;
        this.home = { ...at };
        for (const cell of more) this.cells.push({ ...cell });
        this.pieces.push({ ...piece });
        this.send(Moved, { from: { x: at.x, y: at.y }, path: [] });
    }
}
