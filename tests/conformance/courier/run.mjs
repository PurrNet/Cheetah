import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { deepStrictEqual, ok } from "node:assert";
import { lowerAll } from "../lower.mjs";

const here = fileURLToPath(new URL(".", import.meta.url));
const [, , exe, godot] = process.argv;
if (!exe) throw Error("usage: node tests/conformance/courier/run.mjs <installed-purr> [godot]");
const purr = resolve(exe);
const root = mkdtempSync(join(tmpdir(), "purr-courier-"));

// Independent integer reference for a runner. Controls are latched before the
// boost gate so different join times and network delays cannot move the gate.
function reference(boost) {
    let x = 0, speed = 0, cargo = 0, score = 0, lap = 0, spent = 0, digest = 0;
    for (let tick = 1; tick <= 1200; tick++) {
        const value = 1 + lap % 3;
        const goal = 60 + value * 20;
        speed = Math.min(4, Math.max(-4, speed + (cargo ? -1 : 1)));
        if (boost && !spent && !cargo && tick >= 240) {
            speed = 12;
            spent++;
        }
        x = Math.min(goal, Math.max(0, x + speed));
        if (x === goal) {
            speed = 0;
            cargo = value;
        } else if (x === 0 && cargo) {
            speed = 0;
            score += cargo;
            cargo = 0;
            lap++;
        }
        digest = (Math.imul(digest, 31) + x + cargo * 128 + score * 512) | 0;
    }
    return [lap, score, spent, digest];
}

function run(frontend, source) {
    const dir = join(root, frontend);
    const data = join(dir, "saves");
    mkdirSync(dir);
    const host = readFileSync(join(here, "host.purr"), "utf8");
    writeFileSync(join(dir, "game.purr"), source + "\n" + (frontend === "unreal" ? host.replaceAll(/\bCourier\b/g, "ACourier") : host));
    const proc = spawnSync(purr, ["run", dir, "--players", "2", "--script", join(here, "race.txt"),
        "--seed", "4057", "--latency", "40", "--jitter", "15", "--loss", "5", "--data-dir", data],
        { cwd: root, encoding: "utf8", timeout: 180000, env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" } });
    if (proc.status !== 0) throw Error([frontend, proc.error, proc.stdout, proc.stderr].join("\n"));
    for (const player of [1, 2]) {
        const path = join(data, "player-" + player, "results.txt");
        const rows = new Set(readFileSync(path, "utf8").trim().split(/\r?\n/));
        const label = frontend + " player " + player;
        ok(rows.has("mine " + player), label + " lost ownership");
        for (const lane of [1, 2]) {
            const line = [...rows].find(row => row.startsWith("finish " + lane + " "));
            ok(line, label + " missing runner " + lane);
            const values = line.split(" ").slice(2).map(Number);
            deepStrictEqual(values.slice(0, 5), [...reference(lane === 2), 2], label + " runner " + lane);
            ok(values[5] > 0, label + " did not observe a return");
        }
        deepStrictEqual(rows.size, 3, label + " saw unexpected results " + [...rows].join(", "));
    }
    console.log(frontend + " passed both players, ownership and delivery histories");
}

try {
    const sources = await lowerAll(root, here, godot && resolve(godot), purr);
    for (const [frontend, source] of Object.entries(sources)) run(frontend, source);
} finally {
    rmSync(root, { recursive: true, force: true });
}
