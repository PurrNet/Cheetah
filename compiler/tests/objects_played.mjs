// The programs that sharing_fuzz.mjs and sharing_kinds.mjs make for the proof, as games to play: each says what it has, and
// the game counts those that say what the language they're from does (e2e/objects_played_test.c). They are built with an
// object for each place the proof finds, and with every place in a store.
//
//   node compiler/tests/objects_played.mjs <folder> <purrc> <compiler/src> <seed>
//
// Writes <folder>/random/game.purr and <folder>/kinds/game.purr.
import { spawnSync } from "node:child_process";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const [, , out, purrc, src, seedText = "1"] = process.argv, here = dirname(fileURLToPath(import.meta.url)), seed = Number(seedText);
if (!out || !purrc || !src || !(seed > 0)) throw Error("needs a folder, purrc, compiler/src and a seed: see the top of this file");
mkdirSync(out, { recursive: true });

function programs(script, name, args) {
    const file = join(out, name + ".json");
    const made = spawnSync(process.execPath, [join(here, script), "--purrc", purrc, "--work", join(out, name + "_proof"), "--games", file, ...args], { encoding: "utf8" });
    if (made.status) throw Error(`${script} failed:\n${made.stdout}${made.stderr}`);
    return JSON.parse(readFileSync(file, "utf8"));
}

// One game of them all. What a program writes to the log, `@<its number> <text>`, goes to Said, one after another
function write(name, list) {
    const text = value => JSON.stringify(value).replace(/([{}])/g, "$1");
    const lines = ["scene Main { }", "event(EarlySpawned) Setup(with Main)", "{", ...list.map(p => `    Spawn(${p.spawn});`), "}"];
    for (const p of list) lines.push(p.text.replaceAll(`Debug.Log($"@${p.id} `, `SaysOne(${p.id}, $"`));
    lines.push("singleton AllSaid { Map<int, string> texts; int right; int wrong; }",
        "void SaysOne(int program, string text) given (mut AllSaid all)", "{",
        "    if (all.texts.TryGet(program, out var before)) all.texts[program] = before + \"|\" + text;", "    else all.texts[program] = text;", "}",
        "void HasToSay(int program, string text) given (mut AllSaid all)", "{", "    mut string said = \"nothing\";",
        "    if (all.texts.TryGet(program, out var found)) said = found;", "    if (said == text) { all.right++; return; }", "    all.wrong++;",
        "    Debug.Log($\"program {program} says {said}, not {text}\");", "}");
    // (In parts: a function of thousands of lines is slow to compile)
    const parts = [];
    for (let i = 0; i < list.length; i += 50) {
        parts.push(`Checks${parts.length}();`);
        lines.push(`void ${parts.at(-1).slice(0, -3)}() given (mut AllSaid all)`, "{", ...list.slice(i, i + 50).map(p => `    HasToSay(${p.id}, ${text(p.expected)});`), "}");
    }
    lines.push("[Tick] system Checks(mut AllSaid all, Time time)", "{", "    if (time.tick != 8) return;", ...parts.map(p => "    " + p), "}");
    lines.push(`const int PROGRAMS = ${list.length};`, "// plain values: " + list.map(p => "Pack_" + p.id).join(","));
    mkdirSync(join(out, name), { recursive: true });
    writeFileSync(join(out, name, "game.purr"), lines.join("\n") + "\n");
}

const small = programs("sharing_fuzz.mjs", "small", ["--small", "--from", String(seed), "--count", "200"]);
const large = programs("sharing_fuzz.mjs", "large", ["--from", String(seed + 1000000), "--count", "150"]);
write("random", [...small, ...large]);

// What isn't the same: C# throws where a name for nothing is used, and here that does nothing; and what is an error that
// says so (a grid in two places, an object in an input)
const left = p => p.alone || / \/ (nothing|failed) \/ itself \//.test(p.of) || /: Grid \/ field \/ itself \//.test(p.of) || p.of.includes("an input's");
const kinds = programs("sharing_kinds.mjs", "kinds", ["--src", src]).filter(p => !left(p));
write("kinds", kinds.filter((p, i) => i % 24 === seed % 24));
