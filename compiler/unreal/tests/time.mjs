// What `purr unreal` takes on the arena (unreal/Demo), and on a game of many arenas side by side, each with classes and
// events of its own names: a measurement, printed as [measured] lines and held to no number. Run it alone.
//   node compiler/unreal/tests/time.mjs --purr <an optimized purr> --work <folder> [--copies 100] [--runs 15] [--against <purr>]
// With --against, the two take turns and have to write the same game.
import { spawnSync } from "node:child_process";
import { mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const args = process.argv.slice(2);
const given = (name, otherwise) => (args.includes(name) ? args[args.indexOf(name) + 1] : otherwise);
const root = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");
const work = resolve(given("--work")), copies = Number(given("--copies", "100")), runs = Number(given("--runs", "15"));
const programs = [["", given("--purr")], ["against: ", given("--against")]].filter(([, file]) => file).map(([name, file]) => [name, resolve(file)]);
const demo = join(root, "unreal", "Demo", "Source", "PurrArena"), library = join(root, "unreal", "Purr", "Source", "Purr", "Simulated");
const files = readdirSync(demo).filter((name) => /\.(h|cpp)$/.test(name)).map((name) => ({ name, text: readFileSync(join(demo, name), "utf8") }));
const own = [...new Set(files.flatMap(({ text }) => [...text.matchAll(/^(?:class PURRARENA_API|struct) (\w+) :/gm)].map((found) => found[1])))];
const named = new RegExp(`\\b(${own.join("|")}|(?<=ON\\()(?:${own.map((name) => name.slice(1)).join("|")}))\\b`, "g"); // ON(Damaged) is FDamaged

rmSync(work, { recursive: true, force: true });
for (let i = 0; i < copies; i++) {
    const folder = join(work, "many", `Arena${i}`);
    mkdirSync(folder, { recursive: true });
    for (const { name, text } of files) writeFileSync(join(folder, name), text.replaceAll(named, `$1${i}`));
}
const lines = files.reduce((all, { text }) => all + text.split("\n").length - 1, 0);
for (const [title, source, count] of [["the arena", demo, lines], [`${copies} arenas`, join(work, "many"), lines * copies]]) {
    const took = programs.map(() => []), wrote = [];
    for (let run = -1; run < runs; run++)
        for (const [at, [, program]] of programs.entries()) {
            const out = join(work, `out${at}`), from = performance.now();
            rmSync(out, { recursive: true, force: true });
            const said = spawnSync(program, ["unreal", source, "-o", out, "--title", "Arena", "--library", library], { encoding: "utf8", windowsHide: true, timeout: 300000 });
            if (said.status !== 0) throw new Error(`${program} ended with ${said.status}:\n${said.stderr.slice(0, 2000)}`);
            if (run >= 0) took[at].push(performance.now() - from);
            wrote[at] = ["game.purr", "game.fields"].map((file) => readFileSync(join(out, file), "utf8")).join("\n");
        }
    if (wrote.some((text) => text !== wrote[0])) throw new Error(`the two write ${title} differently`);
    for (const [at, [name]] of programs.entries()) {
        const all = took[at].sort((a, b) => a - b);
        console.log(`[measured] ${name}${title}, ${count} lines: ${all[all.length >> 1].toFixed(1)} ms (least ${all[0].toFixed(1)}, most ${all.at(-1).toFixed(1)})`);
    }
}
