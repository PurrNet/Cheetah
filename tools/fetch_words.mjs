#!/usr/bin/env node
// How each engine's package fetches its own purr: one table (frontends/purr-fetch.json) of its numbers and of what it
// says, which every fetch is written from. Godot's and Unreal's is one, in C (platform/editor/get_purr.c); Unity's and
// the web's are their own, as neither has native code on the machine by then.
//
//   node tools/fetch_words.mjs            writes each language's copy from the table
//   node tools/fetch_words.mjs --check    says which of them isn't the table's

import { existsSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const TABLE = "frontends/purr-fetch.json";
const ENGINE = ["file", "product", "retry", "setting"]; // What an engine's own sentence takes from its row
const NUMBERS = new Set(["status", "start", "bytes", "got", "seconds", "times"]);
const HOLE = /\{(\w+)\}/g;

const written = (mark) => `${mark} Written by tools/fetch_words.mjs from ${TABLE}: change the table, and run it.`;
const camel = (name) => name.replace(/_(\w)/g, (_, c) => c.toUpperCase());
const pascal = (name) => name.replace(/^\w/, (c) => c.toUpperCase()).replace(/_(\w)/g, (_, c) => c.toUpperCase());
const holes = (text) => [...new Set([...text.matchAll(HOLE)].map((m) => m[1]))];

export function loadTable(from = root) {
    const table = JSON.parse(readFileSync(join(from, TABLE), "utf8"));
    for (const [name, text] of Object.entries({ ...table.says, ...table.engine_says })) {
        if (/["\\%]/.test(text)) throw new Error(`${TABLE}: ${name} has a quote, a backslash or a percent sign, which a copy would have to escape`);
    }
    for (const [name, row] of Object.entries(table.engines)) {
        for (const key of ENGINE) if (!row[key]) throw new Error(`${TABLE}: the engine ${name} has no ${key}`);
    }
    return table;
}

function c({ rules, engines, says, engine_says }) {
    const sentence = ([name, text], engine) => {
        const own = engine ? ENGINE : [];
        const args = holes(text).filter((h) => !own.includes(h));
        const values = [...text.matchAll(HOLE)].map(([, h]) => own.includes(h) ? `e->${h}` : NUMBERS.has(h) ? `(unsigned long long)${h}` : h);
        const params = [...(engine ? ["const fetch_engine *e"] : []), ...args.map((a) => (NUMBERS.has(a) ? `const uint64_t ${a}` : `const char *${a}`))];
        return `static inline void says_${name}(char *out, const size_t size, ${params.join(", ")})
{
    snprintf(out, size, "${text.replace(HOLE, (_, h) => (!own.includes(h) && NUMBERS.has(h) ? "%llu" : "%s"))}",
             ${values.join(", ")});
}`;
    };
    return `${written("//")}
enum {
    FETCH_ATTEMPTS = ${rules.attempts},
    FETCH_SILENCE_SECONDS = ${rules.silence_seconds},
    FETCH_REDIRECTS = ${rules.redirects},
    FETCH_RENAMES = ${rules.renames},
    FETCH_RENAME_WAIT_MS = ${rules.rename_wait_ms},
    FETCH_LOCK_WAIT_MS = ${rules.lock_wait_ms},
    FETCH_LOCK_TRIES = ${rules.lock_tries},
    FETCH_WAITS = ${rules.wait_seconds.length},
};
static const uint32_t fetch_wait_seconds[FETCH_WAITS] = {${rules.wait_seconds.join(", ")}};

typedef struct fetch_engine {
    const char *name, *file, *product, *retry, *setting;
} fetch_engine;

static const fetch_engine fetch_engines[] = {
${Object.entries(engines).map(([name, row]) => `    {"${name}", ${ENGINE.map((k) => `"${row[k]}"`).join(", ")}},`).join("\n")}
};

${Object.entries(engine_says).map((s) => sentence(s, true)).join("\n\n")}

${Object.entries(says).map((s) => sentence(s, false)).join("\n\n")}
`;
}

function csharp({ rules, engines, says, engine_says }) {
    const row = engines.unity;
    const sentence = ([name, text]) => {
        const own = text.replace(HOLE, (hole, h) => (ENGINE.includes(h) ? row[h] : hole));
        const args = holes(own).map((a) => `${NUMBERS.has(a) ? "long" : "string"} ${a}`);
        return `        internal static string ${pascal(name)}(${args.join(", ")}) =>\n            $"${own}";`;
    };
    return `${written("//")}
namespace PurrNet.Cheetah.Editor
{
    // What the fetch of the package's own purr counts by, and what it says: the one table every engine's has
    static class PurrFetchWords
    {
        internal const int Attempts = ${rules.attempts};
        internal const int SilenceMs = ${rules.silence_seconds * 1000};
        internal const int Redirects = ${rules.redirects};
        internal const int Renames = ${rules.renames};
        internal const int RenameWaitMs = ${rules.rename_wait_ms};
        internal const int LockWaitMs = ${rules.lock_wait_ms};
        internal const int LockTries = ${rules.lock_tries};
        internal static readonly int[] WaitsMs = { ${rules.wait_seconds.map((s) => s * 1000).join(", ")} };

${[...Object.entries(engine_says), ...Object.entries(says)].map(sentence).join("\n\n")}
    }
}
`;
}

function typescript({ rules, engines, says, engine_says }) {
    const row = engines.web;
    const sentence = ([name, text]) => {
        const own = text.replace(HOLE, (hole, h) => (ENGINE.includes(h) ? row[h] : hole));
        const args = holes(own).map((a) => `${a}: ${NUMBERS.has(a) ? "number" : "string"}`);
        return `    ${camel(name)}: (${args.join(", ")}): string =>\n        \`${own.replace(HOLE, "${$1}")}\`,`;
    };
    return `${written("//")}

/** What the fetch of the package's own purr counts by: the one table every engine's has. */
export const rules = {
    attempts: ${rules.attempts},
    silenceMs: ${rules.silence_seconds * 1000},
    redirects: ${rules.redirects},
    renames: ${rules.renames},
    renameWaitMs: ${rules.rename_wait_ms},
    lockWaitMs: ${rules.lock_wait_ms},
    lockTries: ${rules.lock_tries},
    waitsMs: [${rules.wait_seconds.map((s) => s * 1000).join(", ")}],
} as const;

/** What it says. */
export const says = {
${[...Object.entries(engine_says), ...Object.entries(says)].map(sentence).join("\n")}
};
`;
}

/** Each file the table is written into: [path, its text as it should be] */
export const copies = (table) => [
    ["platform/editor/get_purr_words.inc", c(table)],
    ["unity/dev.purrnet.cheetah/Editor/PurrFetchWords.g.cs", csharp(table)],
    ["web/packages/vite/src/fetch-words.ts", typescript(table)],
];

/** Which copies aren't the table's: sentences, none where all are */
export const problems = (from = root) => copies(loadTable(from)).filter(([path, want]) => {
    const full = join(from, path);
    return !existsSync(full) || readFileSync(full, "utf8").replace(/\r\n/g, "\n") !== want;
}).map(([path]) => `${path} isn't what ${TABLE} says: run node tools/fetch_words.mjs`);

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
    const args = process.argv.slice(2);
    if (args.some((a) => a !== "--check")) {
        console.error("usage: node tools/fetch_words.mjs [--check]");
        process.exit(2);
    }
    if (!args.length) for (const [path, text] of copies(loadTable())) writeFileSync(join(root, path), text);
    const found = problems();
    for (const problem of found) console.error(`fetch_words: ${problem}`);
    if (!found.length) console.log(`fetch_words: ${copies(loadTable()).length} copies are the table's`);
    process.exit(found.length ? 1 : 0);
}
