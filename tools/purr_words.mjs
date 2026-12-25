#!/usr/bin/env node
// The names that aren't free in Purr, for each front end that writes it, from purrc's own lists (`purrc --words`,
// compiler/src/lexer.c and check.c): a word is written `@name`, and a name the
// language has built in is refused, in the front end's words. No front end keeps a list by hand; Unreal's, which is in
// C, calls lex_is_word.
//
//   node tools/purr_words.mjs [--purrc <path>]            writes each front end's file
//   node tools/purr_words.mjs [--purrc <path>] --check    says which of them isn't purrc's

import { execFileSync, spawnSync } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const args = process.argv.slice(2);
const check = args.includes("--check");
const exe = process.platform === "win32" ? ".exe" : "";
const purrc = args.includes("--purrc") ? args[args.indexOf("--purrc") + 1] : join(root, "build/sanitize/bin/purrc" + exe);
if (!existsSync(purrc)) {
    console.error(`purr_words: ${purrc} isn't built. Build it, \`cmake --build --preset sanitize --target purrc\`, or name one with --purrc`);
    process.exit(1);
}
const names = JSON.parse(execFileSync(purrc, ["--words"], { encoding: "utf8" }));

// Each word the parser reads by its text is in purrc's list: one left out would be misread in a front end's Purr
const said = new Set([...names.words, ...names.leading]);
let bad = false;
for (const file of ["parser.c", "state_forms.inc"]) {
    const text = readFileSync(join(root, "compiler/src", file), "utf8");
    for (const [, word] of text.matchAll(/word_is\([^"\n]*"([a-z]+)"\)/g)) {
        if (said.has(word)) continue;
        said.add(word);
        bad = true;
        console.error(`purr_words: compiler/src/${file} reads the word '${word}', which leading_words in compiler/src/lexer.c doesn't have. Add it there`);
    }
}

// "engine" is what purrc refuses for a game's own, and nothing it takes: a name here that's free is one no front end lets a
// developer use
const work = mkdtempSync(join(tmpdir(), "purr-words-"));
for (const name of names.engine) {
    const refused = ["event", "struct"].some((kind) => {
        const file = join(work, "game.purr");
        writeFileSync(file, `scene Main { }\n${kind} ${name} { int n; }\n` + (kind === "event" ? `event(${name} heard) Hear() { Debug.Log($"{heard.n}"); }\n` : ""));
        return spawnSync(purrc, [file, "-o", join(work, "out")], { encoding: "utf8" }).stderr.includes(": error: ");
    });
    if (refused) continue;
    bad = true;
    console.error(`purr_words: purrc --words has '${name}' in "engine", but a game can declare its own. Leave it out in purr_words_print (compiler/src/csharp_api.c)`);
}
rmSync(work, { recursive: true, force: true });

const made = "tools/purr_words.mjs from purrc's lists; run it again after a change to them";
const lines = (list, before, quote, width) => {
    const out = [];
    let line = before;
    for (const name of list) {
        const next = `${quote}${name}${quote},`;
        if (line.length + next.length + 1 > width) { out.push(line.trimEnd()); line = before; }
        line += next + " ";
    }
    out.push(line.trimEnd());
    return out.join("\n");
};
const sets = [
    ["Words", names.words, "Purr's words: such a name is written `@name`, but after a `.`"],
    ["Leading", names.leading, "Words only before another name, so only a type or a function named so is written `@name`"],
    ["Builtin", names.builtin, "What the language has built in: no type, function or constant can be named so"],
    ["Generic", names.generic, "...and its generic types"],
    ["Engine", names.engine, "What every match declares: a game's own in the global namespace can't be named so"],
];
const files = {
    "compiler/csharp/Lowering/PurrWords.g.cs":
`// Written by ${made}.
using System;
using System.Collections.Generic;

namespace PurrNet.Cheetah.CSharp
{
    static class PurrWords
    {
${sets.map(([name, list, doc]) => `        // ${doc}
        public static readonly HashSet<string> ${name} = new HashSet<string>(StringComparer.Ordinal)
        {
${lines(list, "            ", '"', 120)}
        };
`).join("\n")}    }
}
`,
    "godot/addons/purr/build/purr_words.gd":
`# Written by ${made}.
extends RefCounted

${sets.map(([name, list, doc]) => `# ${doc}
const ${name.toUpperCase()} := {
${lines(list, "\t", '"', 110).replaceAll('",', '": true,')}
}
`).join("\n")}`,
    "web/packages/vite/src/lower/words.g.ts":
`// Written by ${made}.

${sets.map(([name, list, doc]) => `/** ${doc}. */
export const ${name.toUpperCase()}: ReadonlySet<string> = new Set([
${lines(list, "    ", '"', 120)}
]);
`).join("\n")}`,
};
for (const [file, text] of Object.entries(files)) {
    const path = join(root, file);
    const was = existsSync(path) ? readFileSync(path, "utf8").replaceAll("\r\n", "\n") : null;
    if (was === text) continue;
    if (check) {
        console.error(`purr_words: ${file} isn't what purrc says now. Write it again, \`node tools/purr_words.mjs\`, then commit it`);
        bad = true;
    } else {
        writeFileSync(path, text);
        console.log(`wrote ${file}`);
    }
}
if (check && !bad) console.log("purr_words: every front end's names are purrc's");
process.exit(bad ? 1 : 0);
