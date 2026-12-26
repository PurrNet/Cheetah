// Validate's machines (.github/workflows/validate.yml), from the run's inputs in the environment
// (SYSTEMS, SUITES, SHARDS, EDITORS), written as the Plan job's outputs: lines of name=value on stdout.
//
//   SYSTEMS=windows+linux SUITES="native web mingw tsan godot unreal unity web-packages" SHARDS=3 EDITORS= node .github/validate-plan.mjs
import { readFileSync } from "node:fs";

const os = { windows: "windows-2025", linux: "ubuntu-24.04", "linux-arm": "ubuntu-24.04-arm", macos: "macos-latest" };
// Each suite: its preset, the one system it runs on (none: every system asked for), and whether it is one machine
const kinds = {
    native: { preset: "sanitize" },
    web: { preset: "web-debug" },
    mingw: { preset: "mingw-release", only: "windows" },
    tsan: { preset: "tsan", only: "linux", whole: true },
};
const registry = JSON.parse(readFileSync("frontends/registry.json", "utf8"));
const frontendIds = new Set(registry.frontends.map((f) => f.id));
const frontendSuites = [
    ...(frontendIds.has("godot") ? ["godot"] : []),
    ...(frontendIds.has("unreal") ? ["unreal", "unreal-editor", "unreal-linux", "unreal-linux-smoke"] : []),
    ...(frontendIds.has("unity") ? ["unity"] : []),
    ...(frontendIds.has("web") ? ["web-packages"] : []),
];
// Run only when named, each on the machine it needs, whichever systems are asked for
const asked = ["players", "android", "ios", "mac"];
const known = [...Object.keys(kinds), ...frontendSuites, ...asked];
const suites = (process.env.SUITES ?? "").trim().split(/[\s+,]+/).filter(Boolean);
for (const s of suites) if (!known.includes(s)) throw new Error(`there is no suite ${s}: the suites are ${known.join(", ")}`);
const systems = (process.env.SYSTEMS ?? "").split("+").filter(Boolean);
for (const s of systems) if (!(s in os)) throw new Error(`there is no system ${s}: the systems are ${Object.keys(os).join(", ")}`);

const include = [];
for (const system of systems)
    for (const suite of suites.filter((s) => s in kinds && (!kinds[s].only || kinds[s].only === system))) {
        const shards = kinds[suite].whole ? 1 : Number(process.env.SHARDS || 1);
        for (let shard = 1; shard <= shards; shard++)
            include.push({ system, os: os[system], suite, preset: kinds[suite].preset, shard, shards });
    }

// The editor the projects are of, which they share; others when asked
const projects = ["Identities", "Physics", "Physics2D", "InputActions"];
const of = projects.map((p) => readFileSync(`unity/${p}/ProjectSettings/ProjectVersion.txt`, "utf8").match(/m_EditorVersion: (\S+)/)[1]);
if (new Set(of).size !== 1) throw new Error(`the Unity projects are of different editors (${projects.map((p, i) => p + " " + of[i]).join(", ")}): they share one`);
const editors = (process.env.EDITORS ?? "").trim() ? process.env.EDITORS.trim().split(/\s+/) : [of[0]];
const unity = [];
if (suites.includes("unity"))
    for (const editor of editors)
        for (const project of projects) unity.push({ editor, project, step: "test" });
if (suites.includes("players"))
    for (const editor of editors) unity.push({ editor, project: "Identities", step: "player" });

console.log("matrix=" + JSON.stringify({ include }));
console.log("suites=" + (include.length ? "yes" : "no"));
console.log("unity=" + JSON.stringify({ include: unity }));
console.log("editor=" + editors[0]);
console.log("godot=" + (suites.includes("godot") && systems.includes("windows") ? "yes" : "no"));
console.log("unreal=" + (suites.includes("unreal") && systems.includes("windows") ? "yes" : "no"));
console.log("unreal_editor=" + (suites.includes("unreal-editor") ? "yes" : "no"));
// The full Linux suite includes the smoke tests. Only ever request one larger machine.
console.log("unreal_linux=" + (suites.includes("unreal-linux") ? "editor" : suites.includes("unreal-linux-smoke") ? "smoke" : "no"));
for (const suite of asked) console.log(`${suite}=${suites.includes(suite) ? "yes" : "no"}`);
console.log("web_packages=" + (suites.includes("web-packages") && systems.includes("linux") ? "yes" : "no"));
