// What happened in the engine and what happened in the match, compared tick by tick. No engine is named here: a host
// (hosts/<engine>.mjs) says what its scenarios are and gives the two traces of each.
//
// A scenario is what a host's cases make, as plain data:
//   { name, says, ticks, from, watch: { "<value>": "<kind>" }, allow: { "<kind>": { within, ticks } }, unit }
//   from    The first tick that's compared, where what it begins with isn't what it's about (1)
//   says    What happens in it, a sentence a reader of the list can see it from
//   watch   Each value of the trace and what kind it is of (KINDS)
//   allow   How far apart two values of a kind may be and still be the same thing: `within` in the kind's own unit, and
//           `ticks`, how much sooner or later one of the two may have it. The solvers differ, and bits aren't the aim
//   unit    What a length is said in ("m", "px")
//
// A trace is the named values of each tick: { "<value>": [after tick 1, after tick 2, ...] }. An engine may have more than
// one physics engine of its own, and gives a trace of each: what is the same as either of them is the same.
//
// known.txt, beside a host's cases, is every scenario that isn't the same in both, a line each:
//   <scenario>: differs: <why>     It differs, and the line is wrong once it doesn't. <why> is the issue ("#238"), the
//                                  code of the warning the build gives of it, or what's different in a few words
//   <scenario>: refused: <code>    The match doesn't have it, and the build says so by that code
//   <scenario>: broken: <why>      The game doesn't build or stops, and the front end says nothing of it
// The line of a scenario that's the same in both by now is to be taken out, and judge says which it is
import assert from "node:assert/strict";

const length = v => Math.hypot(...v);
const minus = (a, b) => a.map((x, i) => x - b[i]);
const list = v => (Array.isArray(v) ? v : [v]);
const digits = (v, n = 3) => (Number.isFinite(v) ? (Math.abs(v) < 0.5 * 10 ** -n ? 0 : v).toFixed(n) : String(v));

// How far `p` is from the line through `points`, one of which it may be between: a value a quarter of a tick late is no
// difference
function fromLine(p, points) {
    let least = Infinity;
    points.forEach((a, i) => {
        least = Math.min(least, length(minus(p, a)));
        const b = points[i + 1];
        if (!b) return;
        const along = minus(b, a), all = along.reduce((s, x) => s + x * x, 0);
        if (all === 0) return;
        const t = Math.max(0, Math.min(1, minus(p, a).reduce((s, x, k) => s + x * along[k], 0) / all));
        least = Math.min(least, length(minus(p, a.map((x, k) => x + along[k] * t))));
    });
    return least;
}

const vector = {
    off: (value, near) => fromLine(list(value), near.map(list)),
    say: value => list(value).map(x => digits(x)).join(", "),
};
const same = { exact: true, off: (value, near) => (near.includes(value) ? 0 : 1), say: value => (value === true ? "yes" : value === false ? "no" : String(value)) };
// A turn is a number of degrees or a quaternion [x, y, z, w], which with every sign the other way round is the same one
const circle = v => (Array.isArray(v) ? v : [Math.cos(v * Math.PI / 180), Math.sin(v * Math.PI / 180)]);
const turn = {
    off(value, near) {
        const v = circle(value), share = Array.isArray(value) ? 2 : 1;
        const round = near.map(circle).map(n => (share === 2 && n.reduce((s, x, i) => s + x * v[i], 0) < 0 ? n.map(x => -x) : n));
        return 2 * Math.asin(Math.min(1, fromLine(v, round) / 2)) * 180 / Math.PI * share;
    },
    say: value => (Array.isArray(value) ? value.map(x => digits(x)).join(", ") : digits(value, 1)),
};
export const KINDS = {
    place: vector, // where something is
    size: vector, // how large it's shown
    number: vector, // any other number or vector: a speed, a distance
    turn, // which way it's turned, in degrees
    flag: same, // yes or no: on the floor, hit
    count: same,
    word: same, // the name of a state
};

function checkScenario(s) {
    const wrong = what => `${s.name}: ${what}`;
    assert(/^[\w/]+$/.test(s.name ?? ""), `"${s.name}" is no scenario's name: letters, digits, _ and /`);
    assert(s.ticks - (s.from ?? 1) > 4, wrong(`it is compared from tick ${s.from ?? 1} to ${s.ticks}, which says little`));
    assert(Object.keys(s.watch ?? {}).length, wrong("it watches nothing"));
    for (const [value, kind] of Object.entries(s.watch)) {
        assert(KINDS[kind], wrong(`"${value}" is of the kind "${kind}", and the kinds are ${Object.keys(KINDS).join(", ")}`));
        const allowed = s.allow?.[kind];
        assert(allowed, wrong(`it doesn't say what is allowed of a ${kind} (allow.${kind})`));
        assert(KINDS[kind].exact || allowed.within > 0, wrong(`allow.${kind}.within is how far apart two of them may be, and is ${allowed.within}`));
    }
}

function checkTrace(s, trace, whose) {
    for (const value of Object.keys(s.watch)) {
        const got = trace[value];
        assert(Array.isArray(got), `${s.name}: ${whose}'s trace has no "${value}"`);
        assert(got.length === s.ticks, `${s.name}: ${whose}'s trace has ${got.length} ticks of "${value}", and the scenario ${s.ticks}`);
        const odd = got.findIndex(v => v === null || v === undefined || (KINDS[s.watch[value]].exact ? false : list(v).some(x => !Number.isFinite(x))));
        assert(odd < 0, `${s.name}: ${whose}'s trace has ${JSON.stringify(got[odd])} for "${value}" after tick ${odd + 1}`);
    }
}

// Each value of a scenario: { value, kind, share, first, worst }, `share` the most it was apart as a share of what's
// allowed, `first` and `worst` { tick, engine, match, off } where it's more than that, or null. In both directions: a value
// that flickers in one of the two alone isn't the other's, whichever it is
export function compare(s, engine, match) {
    checkScenario(s);
    checkTrace(s, engine, "the engine");
    checkTrace(s, match, "the match");
    return Object.entries(s.watch).map(([value, kind]) => {
        const { off, exact } = KINDS[kind], within = exact ? 0.5 : s.allow[kind].within, slack = s.allow[kind].ticks ?? 0;
        const [e, m] = [engine[value], match[value]];
        const at = { value, kind, share: 0, first: null, worst: null };
        // Of the last ticks, what the later of the two comes to isn't there yet
        for (let t = (s.from ?? 1) - 1; t < s.ticks - slack; t++) {
            const near = of => of.slice(Math.max(0, t - slack), t + slack + 1);
            const far = Math.max(off(m[t], near(e)), off(e[t], near(m)));
            at.share = Math.max(at.share, exact ? (far ? Infinity : 0) : far / within);
            if (far <= within) continue;
            const here = { tick: t + 1, engine: e[t], match: m[t], off: far };
            at.first ??= here;
            if (!at.worst || far > at.worst.off) at.worst = here;
        }
        return at;
    });
}

// known.txt: scenario => { kind: "differs", "refused" or "broken", why, at }, `at` the line's file and number
export function readKnown(text, file) {
    const known = new Map();
    text.replace(/\r/g, "").split("\n").forEach((line, i) => {
        if (/^\s*(#|$)/.test(line)) return;
        const m = /^([\w/]+): (differs|refused|broken): (\S.*)$/.exec(line.trimEnd());
        const at = `${file}:${i + 1}`;
        if (!m) throw Error(`${at}: "${line}" is no "<scenario>: differs: <why>", "<scenario>: refused: <code>" or "<scenario>: broken: <why>"`);
        if (known.has(m[1])) throw Error(`${at}: ${m[1]} is there twice, the first time at ${known.get(m[1]).at}`);
        if (m[2] === "refused" && !isCode(m[3])) throw Error(`${at}: "${m[3]}" is no code of an error`);
        known.set(m[1], { kind: m[2], why: m[3], at });
    });
    return known;
}
const isCode = why => /^[A-Z]{3}\d{4}$/.test(why);
const said = errors => errors.map(e => `${e.code}: ${e.message}`).join("; ");

// What is wrong with a scenario: { why, now, gone, apart, values, run }: `why` null where nothing is, `now` the kind of line it
// is by this run ("differs", "refused", "broken", or null where it's the same in both), `gone` where its line of known.txt is
// all that's wrong. `run` is the engine's run that the match is nearest to, `values` how far each is from it and `apart` those
// that are too far. `engine` is { runs: [{ by, trace }] }, or { error }. `match` is { trace, warned: [{ code, message }] },
// { refused: [{ code, message }] } where the build doesn't take it, or { broken: message } where it stopped with no word of
// the front end's own
export function judge(s, known, engine, match) {
    let run = null, values = [], apart = [], now = null, what = null;
    const is = (why, gone = false) => ({ why, now, gone, apart, values, run });
    if (!engine) return is("the engine says nothing of it");
    if (engine.error) return is(`the engine's own run failed: ${engine.error}`);
    if (!match) return is("the match says nothing of it");
    if (match.broken !== undefined) [now, what] = ["broken", `the game doesn't build or play, and the front end said nothing of it: ${match.broken}`];
    else if (match.refused) [now, what] = ["refused", `the build refuses it by ${said(match.refused)}`];
    else {
        const far = list => [list.filter(v => v.first).length, Math.max(...list.map(v => Math.min(v.share, 1e6)))];
        for (const one of engine.runs) {
            const its = compare(s, one.trace, match.trace), [n, most] = far(its), [least, share] = run ? far(values) : [Infinity, 0];
            if (n < least || (n === least && most < share)) [run, values] = [one, its];
        }
        apart = values.filter(v => v.first);
        if (apart.length) [now, what] = ["differs", `the match parts from the engine at tick ${Math.min(...apart.map(v => v.first.tick))}`];
    }
    if (!known) return is(what);
    if (!now) return is(`it's the same in both now. Take this line out of known.txt: ${known.at}`, true);
    const listed = `${known.at} has it as "${known.kind}: ${known.why}"`;
    if (known.kind !== now || (now === "refused" && !match.refused.some(e => e.code === known.why))) return is(`${what}, and ${listed}`);
    if (now === "differs" && isCode(known.why) && !match.warned?.some(w => w.code === known.why))
        return is(`it differs, and the build says no ${known.why} of it, but ${listed}`);
    return is(null);
}

const table = rows => {
    const wide = rows[0].map((_, i) => Math.max(...rows.map(r => r[i].length)));
    return rows.map(r => "    " + r.map((cell, i) => cell.padEnd(wide[i])).join("  ").trimEnd()).join("\n");
};

// One scenario's differences as a table, and the value that is furthest off over the whole run
export function show(s, { apart, run }, match) {
    if (!apart.length) return "";
    const allowed = kind => {
        const { within, ticks = 0 } = s.allow[kind], unit = kind === "turn" ? "°" : kind === "place" ? " " + s.unit : "";
        return [KINDS[kind].exact ? "" : `${within}${unit}`, ticks ? `${ticks} tick${ticks > 1 ? "s" : ""}` : ""].filter(Boolean).join(", ") || "none";
    };
    const off = v => (KINDS[v.kind].exact ? "" : digits(v.first.off));
    const rows = [["value", "allowed", "from tick", run.by, "the match", "off", "worst at", "off"]];
    for (const v of apart) {
        const { say, exact } = KINDS[v.kind];
        rows.push([v.value, allowed(v.kind), String(v.first.tick), say(v.first.engine), say(v.first.match), off(v), exact ? "" : `tick ${v.worst.tick}`, exact ? "" : digits(v.worst.off)]);
    }
    const share = v => (KINDS[v.kind].exact ? 0 : v.share);
    const most = apart.reduce((a, b) => (share(b) > share(a) ? b : a));
    const { say } = KINDS[most.kind], ticks = [];
    for (let i = 1; i <= 8; i++) ticks.push(Math.round(s.ticks * i / 8));
    const at = [...new Set([most.first.tick, ...ticks])].sort((a, b) => a - b);
    const all = [[most.value, run.by, "the match"], ...at.map(t => [`tick ${t}`, say(run.trace[most.value][t - 1]), say(match[most.value][t - 1])])];
    return `${table(rows)}\n\n${table(all)}`;
}
