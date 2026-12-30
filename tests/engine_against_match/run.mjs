// What a scene does in the engine it is made in, and what the same scene does in the match: physics, characters, joints,
// layers, animation. Each scenario is an ordinary scene of the engine's with ordinary simulated scripts. It is played by
// the engine alone, as a game without Cheetah plays it, and built and played as a match, and the two are held to each
// other tick by tick (judge.mjs). Nobody writes what should come out: that's the engine's own run.
// tests/same_answers does the same for what plain code means.
//
//   node tests/engine_against_match/run.mjs --engine <godot|unity|unreal> --work <folder> [--only <scenario or a part with *>,...]
//        [--show known] [--traces <folder>] [what the engine needs: the top of its hosts/<engine>.mjs]
//
//   --only     These scenarios, the others not built. Their lines of known.txt alone are held to be true
//   --show     `known`: the table of each known difference too. `brief`: no tables, a line for each that is wrong
//   --traces   Every scenario's two traces, written there as JSON
//
// A scenario that differs fails unless cases/<engine>/known.txt has a line of it, and a line whose scenario differs no
// longer fails too, so the list is what differs, and all of it.
//
// A new engine is hosts/<engine>.mjs, cases/<engine>/ and its known.txt. The host exports (options) => adapter:
//   async play(only)     The scenarios asked for: an array of names, where a * is any letters, or null for all. Returns
//                        { scenarios, engine, match }: the scenarios as judge.mjs has them, and Maps of name =>
//                        { runs: [{ by: "Godot", trace }] } or { error }, and of name => { trace, warned }, { refused }
//                        or { broken }. One the build refuses must not take the others along
import { mkdirSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { judge, readKnown, show } from "./judge.mjs";

const here = dirname(fileURLToPath(import.meta.url));

function options(argv) {
    const out = {};
    for (let i = 0; i < argv.length; i += 2) {
        if (!argv[i].startsWith("--") || argv[i + 1] === undefined) throw Error(`"${argv[i]}" is no "--<name> <value>" (the top of tests/engine_against_match/run.mjs)`);
        out[argv[i].slice(2)] = argv[i + 1];
    }
    return out;
}

async function main() {
    const began = Date.now();
    const opts = options(process.argv.slice(2));
    const engines = readdirSync(join(here, "hosts")).filter(f => f.endsWith(".mjs")).map(f => f.slice(0, -4));
    if (!engines.includes(opts.engine)) throw Error(`--engine is one of ${engines.join(", ")}`);
    if (!opts.work) throw Error("--work is missing: a folder this test may empty");
    opts.work = resolve(opts.work);
    mkdirSync(opts.work, { recursive: true });
    const only = opts.only?.split(",").map(p => p.trim()).filter(Boolean) ?? null;

    const listed = join(here, "cases", opts.engine, "known.txt");
    const known = readKnown(readFileSync(listed, "utf8"), "known.txt");
    const adapter = await (await import(`./hosts/${opts.engine}.mjs`)).default(opts);
    const { scenarios, engine, match } = await adapter.play(only);
    if (!scenarios.length) throw Error(`no scenario is named ${opts.only}`);
    const names = new Set(scenarios.map(s => s.name));
    if (names.size !== scenarios.length) throw Error("two scenarios have one name: " + scenarios.map(s => s.name).filter((n, i, all) => all.indexOf(n) !== i).join(", "));

    if (opts.traces) {
        for (const s of scenarios) {
            const file = join(resolve(opts.traces), s.name + ".json");
            mkdirSync(dirname(file), { recursive: true });
            writeFileSync(file, JSON.stringify({ scenario: s, engine: engine.get(s.name), match: match.get(s.name) }));
        }
    }

    let wrong = 0, agree = 0;
    const differ = [], close = [];
    for (const s of scenarios) {
        const its = known.get(s.name), [e, m] = [engine.get(s.name), match.get(s.name)];
        const judged = judge(s, its, e, m), { why, apart, values } = judged;
        if (why) wrong++;
        else if (its) differ.push([s, its]);
        else agree++;
        for (const v of values) if (v.share > 0.6 && v.share < 1.6) close.push([v.share, `${s.name} ${v.value}`]);
        if (!why && !(its && opts.show === "known")) continue;
        if (opts.show === "brief") {
            console.log(`${s.name}: ${why}${apart.length ? `: ${apart.map(v => `${v.value}${v.worst.off === 1 ? "" : " by " + v.worst.off.toFixed(3)}`).join(", ")}` : ""}`);
            continue;
        }
        console.log(`${why ? "FAIL" : "known"} ${s.name}: ${why ?? `${its.kind}: ${its.why}`}\n    ${s.says}`);
        if (apart.length) console.log("\n" + show(s, judged, m.trace) + "\n");
        if (why && !its && (apart.length || m?.refused || m?.broken))
            console.log(`    If that is so, its line for cases/${opts.engine}/known.txt is \`${s.name}: ${m.refused ? `refused: ${m.refused[0].code}` : m.broken ? "broken: <issue>" : "differs: <issue>"}\`\n`);
        if (m?.warned?.length && its && !its.why.startsWith(m.warned[0].code)) console.log(`    The build says of it: ${m.warned.map(w => `${w.code}: ${w.message}`).join("; ")}\n`);
    }
    if (!only) {
        for (const [name, its] of known) {
            if (names.has(name)) continue;
            console.log(`FAIL known.txt:${its.line}: no scenario is named ${name}. Take the line out, or name the scenario it was`);
            wrong++;
        }
    }
    if (close.length) {
        close.sort((a, b) => Math.abs(1 - a[0]) - Math.abs(1 - b[0]));
        console.log(`Nearest to what is allowed, as a share of it: ${close.slice(0, 8).map(([share, value]) => `${value} ${share.toFixed(2)}`).join(", ")}`);
    }
    const count = kind => differ.filter(([, its]) => its.kind === kind).length;
    console.log(`${opts.engine}: ${scenarios.length} scenarios, ${agree} the same in the match, ${count("differs")} known to differ, `
        + `${count("refused")} refused as said, ${count("broken")} known to be broken, ${wrong} wrong, in ${Math.round((Date.now() - began) / 1000)} s`);
    process.exitCode = wrong ? 1 : 0;
}

await main().catch(e => { console.error("engine_against_match: " + (e.stack ?? e)); process.exitCode = 1; });
