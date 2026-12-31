// A method may give a constant's object where nothing changes it. Each of these is changed after, by another road, so the match's copy isn't as good.
import { Simulated, View, simulate, type i32 } from "@purrnet/cheetah";

interface Cfg { hp: i32; gaps: number[] }
interface Slot { cfg: Cfg; n: i32 }
class Hud { shown: Cfg | null = null; list: number[] = []; hide() { this.shown!.hp = 0; } drop() { this.list.pop(); } }
const hud = new Hud();

const A: Cfg[] = [{ hp: 1, gaps: [] }], B: Cfg[] = [{ hp: 1, gaps: [] }], C: Cfg[] = [{ hp: 1, gaps: [] }], D: Cfg[] = [{ hp: 1, gaps: [] }];
const E: Cfg[] = [{ hp: 1, gaps: [] }], F: Cfg[] = [{ hp: 1, gaps: [] }], G: Cfg[] = [{ hp: 1, gaps: [] }], H: Cfg[] = [{ hp: 1, gaps: [] }];
const STEPS = [1, 2], ROWS = [[1], [2]], SEEN: Cfg = { hp: 1, gaps: [] }, SHOWN = [1, 2], FINE: Cfg[] = [{ hp: 1, gaps: [] }], FIRST: Cfg = { hp: 1, gaps: [] };

export class Returned extends Simulated {
    at: i32 = 0; cfg: Cfg = { hp: 0, gaps: [] }; other: Cfg = { hp: 0, gaps: [] }; third: Cfg = { hp: 0, gaps: [] };
    list: Cfg[] = []; slots: Slot[] = []; by = new Map<string, Cfg>(); nums: number[] = []; near: Returned | null = null;

    a(): Cfg { return A[this.at]!; } // expect: PTS0002 includes: Simulated code can't share a Cfg
    b(): Cfg { return this.at > 0 ? B[this.at]! : FINE[0]!; } // expect: PTS0002 includes: Say the copy with { ...B[this.at] }
    c(): Cfg | undefined { return C.find(c => c.hp > 0); } // expect: PTS0002
    get d(): Cfg { return D[this.at]!; } // expect: PTS0002
    e(): Cfg | null { for (const e of E) if (e.hp > 0) return e; return null; } // expect: PTS0002
    f(): Cfg { const f = F[this.at]!; return f; }
    g(): Cfg { return G[0]!; } // expect: PTS0002
    h(): Cfg { return H[0]!; } // expect: PTS0002
    steps(): number[] { return STEPS; } // expect: PTS0002 includes: Simulated code can't share a list
    row(): number[] { return ROWS[this.at]!; }
    seen(): Cfg { return SEEN; }
    fine(): Cfg { return this.at > 0 ? FINE[this.at]! : FIRST; } // expect: PTS0002 includes: Say the copy with { ...FINE[this.at] }

    @simulate change() {
        this.cfg = this.a(); // expect: PTS0002
        this.cfg.hp -= 1;
        this.list.push(this.b()); // expect: PTS0002
        this.by.set("a", this.c()!); // expect: PTS0002
        this.slots.push({ cfg: this.d, n: 1 }); // expect: PTS0002
        this.keep(this.e()!); // expect: PTS0002
        const f = this.f(); // expect: PTS0007 includes: Simulated code can't call f: F changes while the game runs. Make it a static field of a simulated class.
        f.hp = 3;
        this.near!.third = this.g(); // expect: PTS0002
        this.nums = this.steps(); // expect: PTS0002
        this.nums.push(1);
        const row = this.row(); // expect: PTS0007 includes: ROWS changes while the game runs.
        row.push(1);
        this.at = this.fine().hp;
        this.other = { ...this.h(), hp: 3 }; // expect: PTS0002
        View(() => { hud.shown = this.seen(); hud.list = SHOWN; });
        this.at = this.seen().hp; // expect: PTS0007 includes: SEEN changes while the game runs.
    }
    @simulate after() {
        for (const cfg of this.list) cfg.gaps.push(1);
        this.by.get("a")!.hp += 1;
        const slot = this.slots[0]!;
        slot.cfg.hp = 9;
        this.third.gaps[0] = 1;
        this.other.gaps.push(4);
        this.at = SHOWN.length; // expect: PTS0003 includes: SHOWN changes while the game runs.
    }
    keep(cfg: Cfg) { this.list[0] = cfg; }
}
