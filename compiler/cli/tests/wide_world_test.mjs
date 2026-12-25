// A world of hundreds of archetypes keeps each struct's list of members short enough for one CodeView record, which
// holds 64 KB. LLVM writes a longer list as records that name each other, and gets the name of
// one wrong where link-time optimization leaves two copies of the struct in a file: a release link on Windows then
// never ends as it writes the .pdb.
//
//   node wide_world_test.mjs <purrc>

import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const [purrc] = process.argv.slice(2);
const folder = mkdtempSync(join(tmpdir(), "purr-wide-world-"));
const kinds = 80, tags = 3;

const long = (name) => `${name}WithANameAsLongAsTheNamespacesOfAUnityGameMakeThem`;
const game = [
    ...Array.from({ length: kinds }, (_, i) => `component ${long("Kind" + i)} { int n; }`),
    ...Array.from({ length: tags }, (_, i) => `component ${long("Tag" + i)} { }`),
    "scene Main { }",
    `event(EarlySpawned) SetUp(with Main) { ${Array.from({ length: kinds }, (_, i) => `Spawn(${long("Kind" + i)});`).join(" ")} }`,
    ...Array.from({ length: kinds }, (_, i) => `system Mark${i}(mut ${long("Kind" + i)} kind) { kind.n += 1; `
        + Array.from({ length: tags }, (_, t) => `if (kind.n == ${t + 2}) this.Add(${long("Tag" + t)});`).join(" ") + " }"),
].join("\n") + "\n";

// The bytes a struct's members take in its record: each its kind, access, type, offset, name and padding
function members(header) {
    const found = new Map();
    for (const [, body, name] of header.matchAll(/typedef struct \w+ \{\n([\s\S]*?)\n\} (\w+);/g)) {
        const open = [0]; // The struct's bytes, and those of each struct written inside it
        for (const line of body.split("\n")) {
            const opens = /\{/.test(line), closes = /\}/.test(line);
            const member = /(\w+)(?:\[[^\]]*\])*;/.exec(line);
            if (closes && !opens) found.set(`${name}.${member?.[1] ?? found.size}`, open.pop());
            if (member) open[open.length - 1] += member[1].length + 20;
            if (opens && !closes) open.push(0);
        }
        found.set(name, open[0]);
    }
    return found;
}

try {
    const source = join(folder, "wide.purr");
    writeFileSync(source, game);
    const run = spawnSync(purrc, [source, "-o", folder, "--name", "game"], { encoding: "utf8" });
    assert.equal(run.status, 0, run.stderr);
    const header = readFileSync(join(folder, "game.h"), "utf8");
    const tables = new Set([...header.matchAll(/^ +purr_table (arch\d+_\w+);$/gm)].map((m) => m[1]));
    assert.ok(tables.size >= kinds * 2 ** tags, `the game has hundreds of archetypes (${tables.size})`);
    const sizes = members(header);
    assert.ok(sizes.has("purr_world"), "the header has the world");
    for (const [name, bytes] of sizes) {
        assert.ok(bytes < 60000, `${name}'s members take ${bytes} bytes of debug info, past what one record holds`);
    }
    console.log(`wide_world: passed (${tables.size} archetypes, the world's own members ${sizes.get("purr_world")} bytes)`);
} finally {
    rmSync(folder, { recursive: true, force: true });
}
