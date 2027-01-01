import { command, Input, onChanged, simulate, Simulated, View, type Devices, type i32, type Sender } from "@purrnet/cheetah";
import type {
    Acts, Both, Box, Cell, Crowd, Derived, Egg, Either, Hen, Holder as HolderData, Holds, Indexed, Keyed, Link, Mode as ModeData, Named, Nothing, Piece,
    Optional, Point, Tagged, Transform as Place, Tree, Twice, Words, component,
} from "./types.js";

export enum Mode { Idle, Busy }

export class Holder extends Simulated {
    mode = Mode.Idle;
}

export class Keys extends Input {
    at: Cell = { x: 0, y: 0 };
    named: Named = { name: "", at: { x: 0, y: 0 } }; // expect: PTS0001

    sample(devices: Devices) {
        this.at.x = devices.keyboard.space.down ? 1 : 0;
    }
}

export class Uses extends Simulated {
    // Each names a struct that is refused where it is declared
    optional: Optional = { x: 0 } as Optional;
    acts: Acts = { hp: 0 } as Acts;
    indexed: Indexed = {};
    holds: Holds = {} as Holds;
    words: Words = { fine: 0 } as Words;
    place: Place = { x: 0 };
    part: component = { x: 0 };
    nothing: Nothing = {};
    derived: Derived = { id: 0, hp: 0 };
    twice: Twice = { a: 0, b: 0 };
    link: Link = { value: 0 } as Link;
    hen: Hen = {} as Hen;
    egg: Egg = {} as Egg;
    tree: Tree = { value: 0, kids: [] };
    holder: HolderData = { x: 0 };
    moded: ModeData = { x: 0 };

    // What isn't one struct is said where it is named
    either: Either = { x: 0, y: 0 }; // expect: PTS0001
    mixed: string | number = "idle"; // expect: PTS0001 includes: The match can't hold string | number. Pick one type.
    size: "auto" | 3 = 3; // expect: PTS0001 includes: The match can't hold "auto" | 3. Pick one type.
    both: Both = { x: 0, y: 0 };
    boxed: Box<i32> = { value: 0 }; // expect: PTS0001
    inline: { x: i32; on(): void } | null = null; // expect: PTS0001 includes: The match can't keep the function on in an object. Call a method instead.
    untyped = { x: 0, y: null }; // expect: PTS0001 includes: The match can't tell the type of y. Give the object one: const spot: Spot = { ... }.
    keyed: Map<Cell, i32> = new Map(); // expect: PTS0001

    // A static field's starting value is a constant with every field
    static computed: Cell = { x: Uses.one(), y: 0 }; // expect: PTS0002
    static copied: Cell = Uses.origin(); // expect: PTS0002

    home: Cell = { x: 0, y: 0 }; piece: Piece = {};
    spot: Point = { x: 0, y: 0 };
    cells: Cell[] = [];
    names: Named[] = [];
    tagged: Tagged[] = [];
    byId: Map<i32, Cell> = new Map();
    total: i32 = 0;

    static one(): i32 { return 1; }
    static origin(): Cell { return { x: 0, y: 0 }; }

    @onChanged("home") // expect: PTS0004
    homeChanged() {}

    @simulate literals() {
        const untyped = { x: 1, y: [] }; // expect: PTS0001 includes: The match can't tell the type of y. Give the object one: const spot: Spot = { ... }.
        const short = { x: 1 } as Cell; // expect: PTS0002
        const long = { x: 1, y: 2, z: 3 } as Cell; // expect: PTS0002
        const from: Cell = { x: 1, y: 2 };
        const more: Cell = { ...from, ...this.piece }; // expect: PTS0002 includes: this.piece.y may be missing. Write y: this.piece.y ?? ... after it.
        const far: Cell = { ...this.position, x: 1 }; // expect: PTS0002 includes: The match can't spread a Vec3 here. Write each field as field: value.
        const fraction: Cell = { x: 0.5, y: 0 }; // expect: PTS0005
        const text = `${from}`; // expect: PTS0002
    }

    @simulate shares() {
        const a: Cell = { x: 1, y: 2 };
        const b: Cell = a;
        this.home = a;
        this.cells.push(a); // expect: PTS0002
        this.cells.splice(0, 0, a); // expect: PTS0002
        this.cells = [a]; // expect: PTS0002
        this.byId.set(1, a); // expect: PTS0002
        this.names.push({ name: "a", at: a }); // expect: PTS0002
        const first: Cell = this.cells[0]!;
        const picked: Cell = this.total > 0 ? { ...a } : this.home;
        const found: Cell = this.byId.get(1) ?? this.home;
        this.total += b.x + first.x + picked.x + found.x;
    }

    static same(a: Cell): Cell {
        return a; // expect: PTS0002
    }

    static moved(at: Cell, cells: Cell[]): i32 {
        at.x = 1; // expect: PTS0002
        for (const cell of cells) { // expect: PTS0002
            cell.y = 2;
        }
        return at.x;
    }

    @simulate calls() {
        this.total += Uses.same(this.home).x + Uses.moved(this.home, this.cells) + Uses.pick(this).x;
    }

    @simulate compares() {
        const a: Cell = { x: 1, y: 2 };
        if (a === this.home) this.total++; // expect: PTS0002
        if (this.home !== a) this.total++; // expect: PTS0002
        if (this.cells.includes(a)) this.total++; // expect: PTS0002
        this.total += this.cells.indexOf(a); // expect: PTS0002
        this.total += a.z; // expect: PTS0010 PTS0002
    }

    @simulate elements() {
        // An element and a Map's value are changed where they are
        this.names[0]!.name = "x";
        this.names[0]!.at.x = 1;
        this.tagged[0]!.tags.push(1);
        this.tagged[0]!.tags[0] = 2;
        this.tagged[0]!.tags = [3];
        this.tagged[0]!.at = { x: 1, y: 2 };
        this.byId.get(1)!.x = 2;
        Uses.origin().x = 3; // expect: PTS0002
    }

    @simulate mapValues() {
        // A variable may name a Map's value, to read it and to change it, and nothing else may have it too
        const held: Cell = this.byId.get(1)!;
        held.x = 2;
        this.total += this.byId.get(1).x; // expect: PTS0010 PTS0002
        const maybe = this.byId.get(2);
        if (maybe) maybe.y = 3;
        const either: Cell = this.byId.get(3) ?? { x: 0, y: 0 }; // expect: PTS0002 includes: or give either one of its own: { ...(this.byId.get(3) ?? { x: 0, y: 0 }) }
        either.x += 1;
        this.home = this.byId.get(1)!; // expect: PTS0002 includes: this.home gets a copy of this.byId.get(1) here, where TypeScript has one Cell in both
        this.home = this.byId.get(1) ?? { x: 0, y: 0 }; // expect: PTS0002
        this.cells.push(this.byId.get(1)!); // expect: PTS0002
        this.byId.set(4, held); // expect: PTS0002 includes: Keep its key and use this.byId.get(key)!
        this.total += held.x + either.y; // expect: PTS0002 includes: held is the Cell in this.byId itself in TypeScript, and line 144 may move it or take it out
    }

    @simulate shown() {
        // A View reads what it copied of a struct, and changes nothing of it
        const here: Cell = { ...this.home };
        View(() => { here.x = 2; }); // expect: PTS0009
        View(() => { this.home.y++; }); // expect: PTS0009
        View(() => { console.log(here.x + this.home.y); });
    }

    static pick(uses: Uses): Cell {
        const held: Cell = uses.byId.get(1)!;
        return held; // expect: PTS0002
    }

    // A command's structs hold values, strings and lists of values
    @command keyedBy(keyed: Keyed, sender?: Sender) {} // expect: PTS0001
    @command crowded(crowd: Crowd, sender?: Sender) {} // expect: PTS0001
    @command named(names: Named[], sender?: Sender) {} // expect: PTS0001
    @command fine(named: Named, tagged: Tagged, cells: Cell[], sender?: Sender) {}
}

export class Pad extends Input {
    act: "jump" | "duck" = "jump"; // expect: PTS0001 includes: An input can't hold a string. Use enum Act { Jump, Duck }.
    way = "left"; // expect: PTS0001
    sample(devices: Devices) {}
}
