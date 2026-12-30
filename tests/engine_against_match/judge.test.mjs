// The judge itself, with no engine: what counts as the same, what as a difference, and that the list of known ones is held
// to be true.
import assert from "node:assert/strict";
import { test } from "node:test";
import { compare, judge, readKnown, show } from "./judge.mjs";

const ticks = 40;
const scenario = (kind, allow, more) => ({ name: "2d/a", says: "It goes.", ticks, watch: { v: kind }, allow: { [kind]: allow }, unit: "m", ...more });
const over = make => ({ v: Array.from({ length: ticks }, (_, i) => make(i + 1)) });
const runs = (...traces) => ({ runs: traces.map((trace, i) => ({ by: `engine ${i + 1}`, trace })) });
const why = (s, known, engine, match) => judge(s, known && readKnown(`${s.name}: ${known}`, "known.txt").get(s.name), engine, match).why;
const first = (s, e, m) => compare(s, e, m)[0].first?.tick;

test("a place may be as far off as the scenario allows, and no further", () => {
    const s = scenario("place", { within: 0.1 });
    const goes = over(t => [t, 0, 0]);
    assert.equal(first(s, goes, over(t => [t, 0.09, 0])), undefined);
    assert.equal(first(s, goes, over(t => [t, t < 7 ? 0 : 0.11, 0])), 7);
});

test("a tick sooner or later is the same where the scenario allows a tick", () => {
    const goes = over(t => [t, 0, 0]), later = over(t => [t - 1, 0, 0]), between = over(t => [t - 0.4, 0, 0]);
    const allows = ticks => scenario("place", { within: 0.1, ticks }, { from: 3 });
    assert.equal(first(allows(0), goes, later), 3);
    assert.equal(first(allows(1), goes, later), undefined);
    assert.equal(first(allows(1), goes, between), undefined);
    assert.equal(first(allows(1), goes, over(t => [t - 1.5, 0, 0])), 3);
});

test("what flickers in one of the two is a difference, whichever it is", () => {
    const s = scenario("flag", { ticks: 2 });
    const steady = over(() => true), flickers = over(t => t % 3 === 0), late = over(t => t > 12), sooner = over(t => t > 10);
    assert.equal(first(s, late, sooner), undefined);
    assert.equal(first(s, steady, flickers), 1);
    assert.equal(first(s, flickers, steady), 1);
});

test("a turn is the short way round, in degrees or as a quaternion of either sign", () => {
    const s = scenario("turn", { within: 2 });
    assert.equal(first(s, over(() => 179.5), over(() => -179.5)), undefined);
    assert.equal(first(s, over(() => 179.5), over(() => -177)), 1);
    const about = degrees => [0, Math.sin(degrees * Math.PI / 360), 0, Math.cos(degrees * Math.PI / 360)];
    assert.equal(first(s, over(() => about(30)), over(() => about(31.9).map(x => -x))), undefined);
    assert.equal(first(s, over(() => about(30)), over(() => about(33))), 1);
});

test("it is compared from the tick the scenario says, and not where the later of the two is still to come", () => {
    const s = scenario("number", { within: 0.1, ticks: 2 }, { from: 10 });
    assert.equal(first(s, over(() => 1), over(t => (t < 7 ? 5 : 1))), undefined);
    assert.equal(first(s, over(() => 1), over(t => (t > ticks - 2 ? 5 : 1))), undefined);
    assert.equal(first(s, over(() => 1), over(t => (t > 20 ? 5 : 1))), 21);
});

test("the match is held to the nearest of an engine's own physics engines", () => {
    const s = scenario("place", { within: 0.1 });
    const [one, other] = [over(t => [t, 0, 0]), over(t => [t, 1, 0])];
    assert.equal(why(s, null, runs(one, other), { trace: over(t => [t, 1.05, 0]) }), null);
    const apart = judge(s, null, runs(one, other), { trace: over(t => [t, 1.5, 0]) });
    assert.match(apart.why, /parts from the engine at tick 1/);
    assert.equal(apart.run.by, "engine 2");
});

test("a known difference passes, and fails once it's gone", () => {
    const s = scenario("place", { within: 0.1 });
    const [goes, stands] = [over(t => [t, 0, 0]), over(() => [0, 0, 0])];
    assert.match(why(s, null, runs(goes), { trace: stands }), /at tick 1/);
    assert.equal(why(s, "differs: #7", runs(goes), { trace: stands }), null);
    const gone = judge(s, readKnown("# of places\n\n2d/a: differs: #7\n", "cases/known.txt").get("2d/a"), runs(goes), { trace: goes });
    assert.match(gone.why, /Take this line out of known.txt: cases\/known.txt:3$/);
    assert.equal(gone.gone, true);
});

test("a line that says the wrong thing of a scenario that still isn't the same is told to change, not to go", () => {
    const s = scenario("place", { within: 0.1 }), engine = runs(over(t => [t, 0, 0])), stands = { trace: over(() => [0, 0, 0]) };
    for (const [line, match, now] of [["refused: ABC0002", stands, "differs"], ["broken: #7", stands, "differs"], ["broken: #7", { refused: [{ code: "ABC0002", message: "It isn't there." }] }, "refused"], ["differs: #7", { broken: "a bad line" }, "broken"]]) {
        const its = judge(s, readKnown(`2d/a: ${line}`, "known.txt").get("2d/a"), engine, match);
        assert.deepEqual([its.now, its.gone], [now, false]);
        assert.ok(its.why.includes(`known.txt:1 has it as "${line}"`), its.why);
    }
});

test("a known difference the build warns of is warned of", () => {
    const s = scenario("place", { within: 0.1 }), engine = runs(over(t => [t, 0, 0])), trace = over(() => [0, 0, 0]);
    assert.equal(why(s, "differs: ABC0001", engine, { trace, warned: [{ code: "ABC0001", message: "It stands." }] }), null);
    assert.match(why(s, "differs: ABC0001", engine, { trace, warned: [] }), /no ABC0001/);
});

test("a scenario the build refuses is said to be, by its code", () => {
    const s = scenario("place", { within: 0.1 }), engine = runs(over(() => [0, 0, 0])), refused = [{ code: "ABC0002", message: "It isn't there." }];
    assert.match(why(s, null, engine, { refused }), /ABC0002: It isn't there/);
    assert.equal(why(s, "refused: ABC0002", engine, { refused }), null);
    assert.match(why(s, "refused: ABC0003", engine, { refused }), /ABC0002.*known.txt:1 has it as "refused: ABC0003"/);
    assert.match(why(s, "refused: ABC0002", engine, { trace: over(() => [0, 0, 0]) }), /same in both now.*known.txt:1$/);
    assert.match(why(s, "differs: #7", engine, { refused }), /refuses/);
});

test("a game that breaks is told apart from one that's refused", () => {
    const s = scenario("place", { within: 0.1 }), engine = runs(over(() => [0, 0, 0]));
    assert.match(why(s, null, engine, { broken: "a bad line" }), /a bad line/);
    assert.equal(why(s, "broken: #7", engine, { broken: "a bad line" }), null);
    assert.match(why(s, "broken: #7", engine, { trace: over(() => [0, 0, 0]) }), /same in both now.*known.txt:1$/);
    assert.match(why(s, null, engine, undefined), /match says nothing/);
    assert.match(why(s, null, { error: "it fell over" }, { trace: over(() => [0, 0, 0]) }), /it fell over/);
});

test("a trace that isn't whole is the test's own fault, and is said", () => {
    const s = scenario("place", { within: 0.1 }), goes = over(t => [t, 0, 0]);
    assert.throws(() => compare(s, goes, {}), /match's trace has no "v"/);
    assert.throws(() => compare(s, goes, { v: goes.v.slice(1) }), /39 ticks/);
    assert.throws(() => compare(s, over(t => [t === 3 ? NaN : t]), goes), /engine's trace has \[null\] for "v" after tick 3/);
    assert.throws(() => compare(scenario("place", undefined), goes, goes), /doesn't say what is allowed of a place/);
    assert.throws(() => compare({ ...s, watch: { v: "smell" } }, goes, goes), /"smell"/);
});

test("the list says what is wrong with itself", () => {
    const known = readKnown("# of slopes\n\n3d/a: differs: #1\n3d/b: refused: ABC0001\n", "known.txt");
    assert.deepEqual([...known], [["3d/a", { kind: "differs", why: "#1", at: "known.txt:3" }], ["3d/b", { kind: "refused", why: "ABC0001", at: "known.txt:4" }]]);
    assert.throws(() => readKnown("3d/a: differs", "known.txt"), /known.txt:1/);
    assert.throws(() => readKnown("3d/a: differs: #1\n3d/a: differs: #2", "known.txt"), /known.txt:2.*known.txt:1/);
    assert.throws(() => readKnown("3d/a: refused: it isn't there", "known.txt"), /no code/);
});

test("a difference is shown with where it begins, both values, and how it goes on", () => {
    const s = scenario("place", { within: 0.1, ticks: 1 });
    const engine = runs(over(t => [t, 0, 0])), trace = over(t => [Math.min(t, 20), 0, 0]);
    const shown = show(s, judge(s, null, engine, { trace }), trace).split("\n").map(l => l.trim().split(/\s{2,}/));
    assert.deepEqual(shown[0], ["value", "allowed", "from tick", "engine 1", "the match", "off", "worst at", "off"]);
    assert.deepEqual(shown[1], ["v", "0.1 m, 1 tick", "21", "21.000, 0.000, 0.000", "20.000, 0.000, 0.000", "1.000", "tick 39", "19.000"]);
    assert.deepEqual(shown.at(-1), ["tick 40", "40.000, 0.000, 0.000", "20.000, 0.000, 0.000"]);
});
