// Verification test for the playable Three.js 3D Arena demo (web/demos/arena):
//   1. Lowers web/demos/arena via @purrnet/vite's Frontend and asserts 0 problems.
//   2. Compiles the generated Purr with purrc --schedule --packages packages (if purrc exists)
//      and asserts 0 errors and 0 warnings.
//   3. Runs `tsc --noEmit -p web/demos/arena/tsconfig.json` and asserts 0 TypeScript errors.
//
//   node web/tests/arena_demo_check.mjs

import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, rmSync, writeFileSync } from "node:fs";
import { join, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { Frontend } from "../packages/vite/dist/lower/index.js";

const web = resolve(fileURLToPath(new URL("..", import.meta.url)));
const repo = resolve(web, "..");
const demo = join(web, "demos", "arena");
const outDir = join(web, "tests", ".out", "arena_demo_check");

process.env.PURR_HIDDEN = "1";
process.env.PURR_EXTERNAL_DIRS = "";

let failed = 0;
function fail(what, detail = "") {
    failed += 1;
    console.error(`FAILED: ${what}${detail ? `\n${detail}` : ""}`);
}

// 1. Lower web/demos/arena via Frontend
const frontend = new Frontend(demo);
const lowered = frontend.lower({ title: "PurrNet 3D Arena", maxPlayers: 8 });
if (lowered.problems.length > 0) {
    const lines = lowered.problems.map(
        (p) => `  ${relative(demo, p.file).replace(/\\/g, "/")}:${p.line}:${p.column}: ${p.code} ${p.message}`,
    );
    fail("Frontend.lower(web/demos/arena) produced 0 problems", lines.join("\n"));
} else if (lowered.empty) {
    fail("Frontend.lower(web/demos/arena) found simulated classes/entities", "lowered.empty === true");
} else {
    console.log("ok: Frontend.lower(web/demos/arena) produced 0 problems");
}

// Write generated Purr for purrc inspection/compilation
mkdirSync(outDir, { recursive: true });
const purrPath = join(outDir, "arena.purr");
writeFileSync(purrPath, lowered.purr, "utf8");

// 2. Run purrc --schedule --packages packages (when built): the match names Box3D
const exe = process.platform === "win32" ? "purrc.exe" : "purrc";
const purrcCandidates = [
    join(repo, "build", "release", "bin", exe),
    join(repo, "build", "sanitize", "bin", exe),
    join(repo, "build", "debug", "bin", exe),
];
const purrc = purrcCandidates.find((p) => existsSync(p)) ?? null;

if (purrc && lowered.problems.length === 0) {
    const res = spawnSync(
        purrc,
        ["--schedule", purrPath, "--packages", join(repo, "packages")],
        { cwd: repo, encoding: "utf8" },
    );
    const output = (res.stdout ?? "") + (res.stderr ?? "");
    const hasDiagnostic = /\b(error|warning)\b:/i.test(output) || /: (error|warning)\b/i.test(output);
    if (res.status !== 0 || hasDiagnostic) {
        fail("purrc --schedule compiled generated arena.purr with 0 errors and 0 warnings", output.trim());
    } else {
        console.log(`ok: purrc --schedule compiled generated arena.purr with 0 errors and 0 warnings (${relative(repo, purrc).replace(/\\/g, "/")})`);
    }
} else if (!purrc) {
    console.log("skipped: purrc binary not found in build/{release,sanitize,debug}/bin");
}

// 3. Run tsc --noEmit -p web/demos/arena/tsconfig.json
// On a fresh checkout (before `vite build` / `vite dev` runs), src/game/game.d.ts does not exist yet;
// create a minimal temporary ambient declaration matching purr web's generated game.d.ts and clean it up in finally.
const tsc = join(web, "node_modules", "typescript", "bin", "tsc");
const gameDir = join(demo, "src", "game");
const gameDts = join(gameDir, "game.d.ts");
const createdGameDir = !existsSync(gameDir);
const createdGameDts = !existsSync(gameDts);

try {
    if (createdGameDts) {
        mkdirSync(gameDir, { recursive: true });
        writeFileSync(
            gameDts,
            'import type { Game } from "@purrnet/cheetah";\nexport declare const game: Game;\n',
            "utf8",
        );
    }
    const res = spawnSync(
        process.execPath,
        [tsc, "--noEmit", "-p", join(demo, "tsconfig.json")],
        { cwd: web, encoding: "utf8" },
    );
    const output = ((res.stdout ?? "") + (res.stderr ?? "")).trim();
    if (res.status !== 0) {
        fail("tsc --noEmit -p web/demos/arena/tsconfig.json produced 0 errors", output);
    } else {
        console.log("ok: tsc --noEmit -p web/demos/arena/tsconfig.json produced 0 errors");
    }
} finally {
    if (createdGameDts && existsSync(gameDts)) {
        rmSync(gameDts, { force: true });
    }
    if (createdGameDir && existsSync(gameDir)) {
        rmSync(gameDir, { recursive: true, force: true });
    }
}

if (failed > 0) {
    console.error(`${failed} check(s) failed`);
    process.exit(1);
}
console.log("passed: web/demos/arena check");
