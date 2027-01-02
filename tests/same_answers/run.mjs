// What simulated code means, held to the language it's written in: the same source is run by that language (.NET, Godot,
// Node, a C++ compiler) and as the match it is lowered to, and both must say the same. Code a front end can't have means
// an error of the front end's own; an answer that differs is always a bug, and so is an error of purrc's about the Purr
// that was written.
//
//   node tests/same_answers/run.mjs --host <csharp|godot-csharp|gdscript|typescript|unreal> --purr <installed purr>
//        --work <folder> [--seed <n>] [--count <programs>] [--only <name or start*>,...] [--least no] [what the host needs: its own --help]
//
// Two kinds of programs:
//   cases/<host>/*.txt   Written by hand: what once went wrong, and what a language has that no other does. A section
//                        each, `### <name>` and its source, which the host's adapter puts into a class. A name with
//                        `: refused <code>` after it must be refused by that code of the front end's, and one with
//                        `: differs, <page>` is a difference the docs' page tells of (both sides run, and must differ).
//                        `: wrong, <where>` is a fault that is still there: the match gives another answer and nobody
//                        is told, or purrc refuses the Purr. The test fails once that is over, for the mark to go.
//                        With `--shared yes` it has to be right, but for one marked `: wrong in both, <where>`.
//   generate.mjs         Made from a seed: the same trees for every host, each written by its adapter.
//                        A host can make more of its own (`also`): hosts/csharp/handed.mjs hands one object about under
//                        several names, and named.mjs puts plain objects in several places, which the match can't always
//                        follow: a program that is refused is right there, and one that answers wrong is not.
//   effects.mjs          A call with an effect in every place an expression can stand in, by the table of places in
//                        hosts/<host>/effects.mjs. None may be lost, done twice, or done too early.
//
// `--shared yes`, for C#: all of them in the form where two names are one object, as in the language, which purr-cs
// writes with its hidden --say-copies. The marks are of today's form. There a case marked refused can be accepted, and is
// then held to the language like any other.
//
// A generated program that goes wrong is made smaller while it still does (not with `--least no`), and said with its
// source and both answers.
//
// hosts/<host>.mjs exports a function (options) => adapter:
//   traits            What its programs may have (generate.mjs: wraps, ordered, shifts, hides)
//   source(body)      A generated program as this language's source, in the form its cases are written in
//   async host(list)  [{name, source}] => Map name -> [line, ...], or {error} where the language doesn't take it
//                     Every run of them, here and in match, is limited.mjs's: {over: what} where one takes too much
//   async match(list) ...the same as the match: name -> [line, ...], {refused: [{code, message, at}]}, {leak: message,
//                     leaks: [{message, at}]} for purrc's errors, or {crash: message}. `at` is the text of the line an
//                     error is at. One that is refused must not take the others with it.
//   also              Optional: more kinds of programs, a list, each { made: (seed, count) => [{name, seed, body}, ...],
//                     source: body => text, smaller: body => [body, ...], refusable: how many of 1 may be refused }
//   effects           Its places, as effects.mjs makes them
//   lacks             Optional: what its language has no word for (Grid2 in Godot's C#). A written case with it is left out
//   covers(list)      Optional: a line about how much ran
import { mkdirSync, readFileSync, readdirSync, existsSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { generate, smaller } from "./generate.mjs";

const here = dirname(fileURLToPath(import.meta.url));
// How many of the generated programs a front end may refuse: more, and the test holds too little
const MOST_REFUSED = 0.1;

export function readCases(text, file) {
    const cases = [];
    for (const part of text.replace(/\r/g, "").split(/^### /m).slice(1)) {
        const end = part.indexOf("\n");
        const head = /^(\w+)(?:: (refused) (P\w+)|: (differs), (\S+)|: (wrong(?: in both)?), (.+))?\s*$/.exec(part.slice(0, end));
        if (!head) throw Error(`${file}: "### ${part.slice(0, end)}" is no "### <name>", "### <name>: refused <code>", "### <name>: differs, <page>" "### <name>: wrong, <where>" or "### <name>: wrong in both, <where>"`);
        cases.push({ name: head[1], source: part.slice(end + 1).trimEnd() + "\n", refused: head[3], differs: head[5], wrong: head[7], both: head[6] === "wrong in both", file });
    }
    return cases;
}

// A program as `--shared yes` holds it
export const inShared = c => ({ ...c, shared: true, refused: undefined, mayRefuse: c.refused !== undefined || !!c.body?.refused, wrong: c.both ? c.wrong : undefined });

// What is wrong with a program, or null. `want` is what the case says of itself
export function judge(want, host, match) {
    if (want.mixed && (host?.error || host?.over)) return null; // No program of the language, or one that never ends in it
    if (host?.over) return `run by its own language it goes over ${host.over}`;
    if (match === undefined) return "the match says nothing of it";
    if (match.over) return `the match goes over ${match.over}`;
    if (want.mixed && host && !(host.length > 0)) return null; // One that stops there before it says anything
    if (match.crash) return `the front end stopped: ${match.crash}`;
    if (match.leak) return want.wrong ? null : `purrc refuses the Purr that was written, and the front end said nothing: ${match.leak}`;
    if (want.generated && !want.every && host?.some?.(line => line.startsWith("throws "))) return null; // ...with an exception, where the match goes on
    if (want.refused) {
        if (!match.refused) return `it should be refused by ${want.refused}, and it is accepted`;
        return match.refused.some(e => e.code === want.refused) ? null : `it should be refused by ${want.refused}, and is by ${said(match.refused)}`;
    }
    if (want.mayRefuse && match.refused && !host?.error) return null;
    if (host === undefined) return "the language says nothing of it";
    if (host.error) return `the language doesn't take it: ${host.error}`;
    if (want.body?.refused && !want.shared) return match.refused ? null : "it is marked as refused with a ?, and is accepted: leave the mark out";
    if (match.refused && want.wrong) return `it is refused now, by ${said(match.refused)}: say so in place of its \`: wrong\``;
    if (match.refused) return want.generated && !want.every ? null : `it is refused: ${said(match.refused)}`;
    const same = host.length === match.length && host.every((line, i) => line === match[i]);
    if (want.wrong) return same ? "it is right now: take its `: wrong` away" : null;
    if (want.differs) return same ? `it differs no longer, and ${want.differs} says it does` : null;
    if (!host.length) return "neither says anything";
    return same ? null : "the match gives another answer";
}
const said = errors => errors.map(e => `${e.code}: ${e.message}`).join("; ");

function show(name, source, host, match) {
    const lines = v => (Array.isArray(v) ? v.map(l => "      " + l).join("\n") || "      (nothing)" : "      " + JSON.stringify(v));
    console.log(source.trimEnd().split("\n").map(l => "    " + l).join("\n"));
    if (Array.isArray(host) && Array.isArray(match) && host.length === match.length) {
        host.forEach((line, i) => { if (line !== match[i]) console.log(`      ${line}   in the language\n      ${match[i]}   in the match`); });
    } else console.log(`    in the language:\n${lines(host)}\n    in the match:\n${lines(match)}`);
}

async function both(adapter, list) {
    const [host, match] = [await adapter.host(list), await adapter.match(list)];
    return list.map(c => ({ ...c, answers: host.get(c.name), plays: match.get(c.name) }));
}

// `both`, of programs of several kinds: some are run in a way of their own
async function judged(adapter, list) {
    const results = [];
    for (const way of new Set(list.map(c => c.by?.both ?? both))) results.push(...await way(adapter, list.filter(c => (c.by?.both ?? both) === way)));
    return results.map(c => ({ ...c, why: judge(c, c.answers, c.plays) }));
}

// The least of a program that still goes wrong in the same way. Many candidates a round, all in one run of each side
async function least(adapter, found) {
    let best = found;
    const kind = why => why.split(":")[0];
    for (let round = 0; round < 12; round++) {
        const seen = new Set([best.source]), list = [];
        for (const body of found.by.smaller(best.body)) {
            const source = found.by.source(body);
            if (seen.has(source)) continue;
            seen.add(source);
            list.push({ name: "S" + list.length, body, source, by: found.by, generated: true });
            if (list.length === 60) break;
        }
        if (!list.length) break;
        const wrong = (await judged(adapter, list)).filter(c => c.why && kind(c.why) === kind(best.why));
        if (!wrong.length) break;
        best = wrong.reduce((a, b) => (b.source.length < a.source.length ? b : a));
    }
    return best;
}

function options(argv) {
    const out = {};
    for (let i = 0; i < argv.length; i += 2) {
        if (!argv[i].startsWith("--") || argv[i + 1] === undefined) throw Error(`"${argv[i]}" is no "--<name> <value>" (the top of tests/same_answers/run.mjs)`);
        out[argv[i].slice(2)] = argv[i + 1];
    }
    return out;
}

async function main() {
    const opts = options(process.argv.slice(2));
    const known = readdirSync(join(here, "hosts")).filter(f => f.endsWith(".mjs")).map(f => f.slice(0, -4));
    if (!known.includes(opts.host)) throw Error(`--host is one of ${known.join(", ")}`);
    for (const need of ["purr", "work"]) if (!opts[need]) throw Error(`--${need} is missing (the top of tests/same_answers/run.mjs)`);
    opts.work = resolve(opts.work);
    mkdirSync(opts.work, { recursive: true });
    const adapter = await (await import(`./hosts/${opts.host}.mjs`)).default(opts);
    const only = opts.only?.split(",");
    const seed = Number(opts.seed ?? 104729), count = Number(opts.count ?? 200);

    const folder = join(here, "cases", adapter.cases ?? opts.host);
    const written = !existsSync(folder) ? [] : readdirSync(folder).filter(f => f.endsWith(".txt")).sort()
        .flatMap(f => readCases(readFileSync(join(folder, f), "utf8"), f))
        .filter(c => !adapter.lacks?.test(c.source));
    const twice = written.find((c, i) => written.findIndex(o => o.name === c.name) !== i);
    if (twice) throw Error(`${twice.file}: "${twice.name}" is the name of two cases`);
    const kinds = [{ made: (from, many) => generate(from, many, adapter.traits), source: adapter.source, smaller }, ...(adapter.also ?? []), ...(adapter.effects ? [adapter.effects] : [])];
    const made = kinds.flatMap(by => by.made(seed, count).map(c => ({ ...c, by, source: by.source(c.body), generated: true })));
    const list = [...written, ...made].map(c => (opts.shared ? inShared(c) : c))
        .filter(c => !only || only.some(o => (o.endsWith("*") ? c.name.startsWith(o.slice(0, -1)) : c.name === o)));
    if (!list.length) throw Error("no program has that name");

    const results = await judged(adapter, list);
    const wrong = results.filter(c => c.why);
    for (const c of wrong.filter(c => !c.generated)) {
        console.log(`FAIL ${c.file} ${c.name}: ${c.why}`);
        show(c.name, c.source, c.answers, c.plays);
    }
    // The first few of the generated, each made small. The rest are likely the same faults again
    const bad = wrong.filter(c => c.generated);
    for (const c of bad.slice(0, 3)) {
        const small = opts.least === "no" || c.answers?.over || c.plays?.over ? c : await least(adapter, c); // (each try of one that never ends takes all the time there is)
        console.log(`FAIL ${c.name} of seed ${seed}: ${small.why}`);
        show(c.name, small.source, small.answers, small.plays);
    }
    if (bad.length > 3) console.log(`...and ${bad.length - 3} more generated:\n${bad.slice(3).map(c => `    ${c.name}: ${c.why}`).join("\n")}`);
    const ran = results.filter(c => c.generated), refused = ran.filter(c => c.plays?.refused);
    for (const by of kinds) {
        const free = ran.filter(c => c.by === by && !c.every && !c.either), no = free.filter(c => c.plays?.refused || !(c.answers?.length > 0)), most = by.refusable ?? MOST_REFUSED;
        if (free.length < 50 || no.length <= free.length * most) continue;
        console.log(`FAIL ${no.length} of ${free.length} generated programs are refused or not the language, more than ${most * 100} in a hundred: the test holds too little. The first, ${no[0].name}: ${no[0].plays?.refused ? said(no[0].plays.refused) : no[0].answers?.error ?? "it says nothing"}`);
        wrong.push(no[0]);
    }
    const still = opts.shared ? results.filter(c => !c.generated && c.plays?.refused).map(c => `${c.name} (${c.plays.refused[0].code})`) : [];
    if (still.length) console.log(`refused where two names are one object: ${still.length} of the written ones: ${still.join(", ")}`);
    if (opts.shared && refused.length) console.log(`refused of the made ones: ${refused.map(c => `${c.name}, ${said(c.plays.refused.slice(0, 1))}`).join("; ")}`);
    console.log(`${opts.host}: ${results.length} programs (${results.length - ran.length} written, ${ran.length} made of seed ${seed}, ${refused.length} of those refused), ${wrong.length} wrong`);
    process.exitCode = wrong.length ? 1 : 0;
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url))
    await main().catch(e => { console.error("same_answers: " + (e.stack ?? e)); process.exitCode = 1; });
