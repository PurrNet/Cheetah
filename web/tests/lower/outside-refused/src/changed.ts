// Every way the page has to change a constant: the match would keep the old value, so each is found and said where the match reads it.
import { Simulated, View, simulate, view, type i32 } from "@purrnet/cheetah";

interface Rules { lives: i32; gaps: number[]; best?: Rules }
type Row = number[];

const FIELD: Row = [1], KEY: Rules = { lives: 3, gaps: [] }, KEPT: Row = [1], GIVEN: Row = [1], OWN: Row = [1], HIDDEN: Row = [1];
class Panel {
    list = FIELD;
    rules = KEY;
    #hidden = HIDDEN;
    kept: Row = [];
    given: Row;
    constructor(given: Row, private readonly own: Row) { this.given = given; }
    add() { this.list.push(4); }
    ease() { this.rules["lives"] = 9; }
    keep(list: Row) { this.kept = list; }
    cut() { this.kept.length = 0; this.given.pop(); this.own[0] = 3; this.#hidden.fill(0); }
}
export const panel = new Panel(GIVEN, OWN);
panel.keep(KEPT);

const NESTED: Row = [1], PUSHED: Row = [1], EACH: Row = [1], REFLECT: Row = [1], ASSIGN: Rules = { lives: 3, gaps: [] }, MERGED: Row = [1];
const MAPPED: Row = [1], IN_SET: Row = [1], LATER: Rules = { lives: 3, gaps: [1] }, SPREAD: Rules = { lives: 3, gaps: [1] }, KEYED: Row = [1];
const all: Row[] = [NESTED], rows: Row[] = [], byName = new Map<string, Row>(), some = new Set<Row>(), late: { rules: Rules } = { rules: LATER };
export function change() {
    all[0]!.length = 0;
    rows.push(PUSHED);
    for (const row of rows) row.sort();
    [EACH].forEach(l => l.reverse());
    Reflect.set(REFLECT, 0, 5);
    Object.assign(ASSIGN, { lives: 4 });
    const merged = Object.assign({ gaps: [0] }, { gaps: MERGED });
    merged.gaps.push(1);
    byName.set("a", MAPPED);
    byName.get("a")!.push(2);
    some.add(IN_SET);
    some.forEach(row => row.push(3));
    late.rules.lives -= 1;
    const copy = { ...SPREAD };
    copy.gaps.push(1);
    const keyed: Record<string, Row> = {};
    keyed["a"] = KEYED;
    keyed["a"].push(1);
}

const RESULT: Row = [1], GOT: Row = [1], TAKEN: Row = [1], PART: Rules = { lives: 3, gaps: [1] }, CHAINED: Row = [1], EITHER: Row = [1], REST: Row = [1], LOOPED: Row = [1];
const result = () => RESULT, store = { get list() { return GOT; }, taken: TAKEN };
function pushAll(...lists: Row[]) { for (const list of lists) list.push(0); }
export function changeMore(last: Row) {
    result().push(3);
    store.list.push(4);
    const { taken } = store, { gaps: [first] } = PART;
    taken.push(first!);
    PART.gaps.sort().reverse();
    let list = last;
    list = CHAINED;
    list.push(1);
    (last.length ? last : EITHER).push(2);
    pushAll(last, REST);
    for (const row of [LOOPED, last]) row.push(3);
}

interface Shows { show(list: Row): void }
class Board implements Shows { show(list: Row) { list.shift(); } }
const SHOWN: Row = [1], VIEWED: Row = [1], LOCAL: Row = [1], TYPED: { deep: { row: Row } } = { deep: { row: [1] } };
const board: Shows = new Board();
board.show(SHOWN);
export function deep(use: (o: { row: Row }) => void) { use(TYPED.deep); }
export function onDeep(o: { row: Row }) { o.row = []; }

export class Changed extends Simulated {
    sum = 0; at: i32 = 0;
    @view show() { const list = VIEWED; list.push(1); View(() => { panel.keep(LOCAL); }); }
    @simulate fields() {
        this.sum = FIELD[this.at]!; // expect: PTS0003 includes: FIELD changes while the game runs. Make it a static field of a simulated class.
        this.sum = KEY.lives; // expect: PTS0003 includes: KEY changes while the game runs.
        this.sum = KEPT[this.at]!; // expect: PTS0003 includes: KEPT changes while the game runs.
        this.sum = GIVEN[this.at]!; // expect: PTS0003 includes: GIVEN changes while the game runs.
        this.sum = OWN[this.at]!; // expect: PTS0003 includes: OWN changes while the game runs.
        this.sum = HIDDEN[this.at]!; // expect: PTS0003 includes: HIDDEN changes while the game runs.
    }
    @simulate places() {
        this.sum = NESTED[this.at]!; // expect: PTS0003 includes: NESTED changes while the game runs.
        this.sum = PUSHED[this.at]!; // expect: PTS0003 includes: PUSHED changes while the game runs.
        this.sum = EACH[this.at]!; // expect: PTS0003 includes: EACH changes while the game runs.
        this.sum = REFLECT[this.at]!; // expect: PTS0003 includes: REFLECT changes while the game runs.
        this.sum = ASSIGN.lives; // expect: PTS0003 includes: ASSIGN changes while the game runs.
        this.sum = MERGED[this.at]!; // expect: PTS0003 includes: MERGED changes while the game runs.
        this.sum = MAPPED[this.at]!; // expect: PTS0003 includes: MAPPED changes while the game runs.
        this.sum = IN_SET[this.at]!; // expect: PTS0003 includes: IN_SET changes while the game runs.
        this.sum = LATER.lives; // expect: PTS0003 includes: LATER changes while the game runs.
        this.sum = SPREAD.lives; // expect: PTS0003 includes: SPREAD changes while the game runs.
        this.sum = KEYED[this.at]!; // expect: PTS0003 includes: KEYED changes while the game runs.
    }
    @simulate results() {
        this.sum = RESULT[this.at]!; // expect: PTS0003 includes: RESULT changes while the game runs.
        this.sum = GOT[this.at]!; // expect: PTS0003 includes: GOT changes while the game runs.
        this.sum = TAKEN[this.at]!; // expect: PTS0003 includes: TAKEN changes while the game runs.
        this.sum = PART.lives; // expect: PTS0003 includes: PART changes while the game runs.
        this.sum = CHAINED[this.at]!; // expect: PTS0003 includes: CHAINED changes while the game runs.
        this.sum = EITHER[this.at]!; // expect: PTS0003 includes: EITHER changes while the game runs.
        this.sum = REST[this.at]!; // expect: PTS0003 includes: REST changes while the game runs.
        this.sum = LOOPED[this.at]!; // expect: PTS0003 includes: LOOPED changes while the game runs.
    }
    @simulate others() {
        this.sum = SHOWN[this.at]!; // expect: PTS0003 includes: SHOWN changes while the game runs.
        this.sum = VIEWED[this.at]!; // expect: PTS0003 includes: VIEWED changes while the game runs.
        this.sum = LOCAL[this.at]!; // expect: PTS0003 includes: LOCAL changes while the game runs.
        this.sum = TYPED.deep.row[this.at]!; // expect: PTS0003 includes: TYPED changes while the game runs.
    }
}

interface HasList { readonly list: Row; other?: Row }
interface Source { readonly named: string; get(): Row }
const BY_FACE: Row = [1], BY_GETTER: Row = [1], BY_ABOVE: Row = [1], BY_SOURCE: Row = [1], NOT_THIS: Row = [1], BY_PARAM: Row = [1];
class FaceField implements HasList { list = BY_FACE; }
class FaceGetter implements HasList { get list() { return BY_GETTER; } }
abstract class Above { abstract get rows(): Row; add() { this.rows.push(1); } }
class Below extends Above { get rows() { return BY_ABOVE; } }
class Sourced implements Source { named = "a"; get() { return BY_SOURCE; } }
class Unrelated { private readonly own = 1; get() { return NOT_THIS; } size(o: { get(at: number): number }) { return o.get(this.own); } }
class Kept { constructor(readonly list: Row) {} }
export function grow(p: HasList, from: Source) { p.list.push(1); const { list } = p; from.get().push(2); return list; }
export const made = [new FaceField(), new FaceGetter(), new Below(), new Sourced(), new Unrelated(), new Kept(BY_PARAM)];

export class Faces extends Simulated {
    sum = 0; at: i32 = 0;
    @simulate read() {
        this.sum = BY_FACE[this.at]!; // expect: PTS0003 includes: BY_FACE changes while the game runs.
        this.sum = BY_GETTER[this.at]!; // expect: PTS0003 includes: BY_GETTER changes while the game runs.
        this.sum = BY_ABOVE[this.at]!; // expect: PTS0003 includes: BY_ABOVE changes while the game runs.
        this.sum = BY_SOURCE[this.at]!; // expect: PTS0003 includes: BY_SOURCE changes while the game runs.
        this.sum = BY_PARAM[this.at]!; // expect: PTS0003 includes: BY_PARAM changes while the game runs.
        this.sum = NOT_THIS[this.at]!; // (Its class has a `get` of its own)
    }
}
