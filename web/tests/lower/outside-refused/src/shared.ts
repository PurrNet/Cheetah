// A constant's object that is put in a second place is one with it in JavaScript and a copy in the match, so nothing may change either.
import { Simulated, simulate, type i32 } from "@purrnet/cheetah";

interface Sub { hp: i32 }
interface Unit { n: i32; subs: Sub[]; one: Sub }

const BASE1: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share1 extends Simulated {
    near: Share1 | null = null;
    unit: Unit = { ...BASE1 }; // expect: PTS0002
    @simulate change() { this.unit.subs.push({ hp: 3 }); }
}

const BASE2: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share2 extends Simulated {
    near: Share2 | null = null;
    unit: Unit = { ...BASE2, n: 3 }; // expect: PTS0002
    @simulate change() { this.unit.subs[0]!.hp = 3; }
}

const BASE3: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share3 extends Simulated {
    near: Share3 | null = null;
    unit: Unit = { ...BASE3, n: 3 }; // expect: PTS0002
    @simulate change() { this.unit.one.hp = 3; }
}

const BASE4: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share4 extends Simulated {
    near: Share4 | null = null;
    unit: Unit = { n: 1, subs: [...BASE4.subs], one: { ...BASE4.one } }; // expect: PTS0002
    @simulate change() { this.unit.subs[0]!.hp = 1; }
}

const BASE5: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share5 extends Simulated {
    near: Share5 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    units: Sub[] = [...BASE5.subs]; // expect: PTS0002
    @simulate change() { this.units[0]!.hp = 1; }
}

const BASE6: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share6 extends Simulated {
    near: Share6 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    units: Sub[] = BASE6.subs.filter(s => s.hp > 0); // expect: PTS0002
    @simulate change() { this.units[0]!.hp = 1; }
}

const BASE7: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share7 extends Simulated {
    near: Share7 | null = null;
    unit = BASE7; // expect: PTS0002
    @simulate change() { this.near!.unit.n = 2; }
}

const BASE8: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share8 extends Simulated {
    near: Share8 | null = null;
    unit = BASE8; // expect: PTS0002
    @simulate change() { this.near!.unit.subs.pop(); }
}

const STEPS9 = [1, 2];
export class Share9 extends Simulated {
    near: Share9 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    steps = STEPS9; // expect: PTS0002
    @simulate change() { this.steps.push(1); }
}

const BASE10: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share10 extends Simulated {
    near: Share10 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    constructor() {
        super();
        this.unit = { ...BASE10 }; // expect: PTS0002
    }
    @simulate change() { this.unit.subs.push({ hp: 3 }); }
}

const BASE11: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share11 extends Simulated {
    near: Share11 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    constructor() {
        super();
        this.unit = BASE11; // expect: PTS0002
    }
    @simulate change() { this.take(); }
    take() { this.unit.n -= 1; }
}

const BASE12: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share12 extends Simulated {
    near: Share12 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    @simulate set() {
        this.unit = { ...BASE12, n: 3 }; // expect: PTS0002
    }
    @simulate change() { this.unit.subs[0]!.hp = 3; }
}

const BASE13: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share13 extends Simulated {
    near: Share13 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    @simulate set() {
        this.unit = { ...BASE13, n: 3 }; // expect: PTS0002
    }
    @simulate change() { this.unit.one.hp = 3; }
}

const BASE14: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share14 extends Simulated {
    near: Share14 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    units: Sub[] = [];
    @simulate set() {
        this.units.push(BASE14.one); // expect: PTS0002
    }
    @simulate change() { this.units[0]!.hp = 3; }
}

const BASE15: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share15 extends Simulated {
    near: Share15 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    @simulate set() {
        this.near!.unit = BASE15; // expect: PTS0002
    }
    @simulate change() { this.unit.n = 3; }
}

const BASE16: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share16 extends Simulated {
    near: Share16 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    units: Sub[] = [];
    @simulate set() {
        this.units = [BASE16.one, ...BASE16.subs]; // expect: PTS0002
    }
    @simulate change() { for (const u of this.units) u.hp = 3; }
}

const BASE17: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share17 extends Simulated {
    near: Share17 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    @simulate set() {
        this.keep({ ...BASE17 }); // expect: PTS0002
    }
    @simulate change() { this.unit.subs.pop(); }
    keep(unit: Unit) { this.unit = unit; }
}

const BASE18: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Share18 extends Simulated {
    near: Share18 | null = null;
    unit: Unit = { n: 0, subs: [], one: { hp: 0 } };
    @simulate set() {
        this.keep(BASE18); // expect: PTS0002
    }
    @simulate change() { this.unit.n = 3; }
    keep(unit: Unit) { this.unit = unit; }
}

const BASE20: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Base extends Simulated {
    unit = BASE20; // expect: PTS0002
}
export class Above extends Base {
    @simulate change() { this.unit.n = 4; }
}

const BASE21: Unit = { n: 1, subs: [{ hp: 1 }], one: { hp: 2 } };
export class Same extends Simulated {
    unit = BASE21;
    near: Same | null = null;
    @simulate same() {
        if (this.unit === BASE21) this.near = null; // expect: PTS0002 includes: Compare the fields that matter
        if (this.near && this.near.unit !== this.unit) this.near = null; // expect: PTS0002 includes: Compare the fields that matter
    }
}
