// Unity: cases/unity/2d, 3d and game. A case is made of Unity's own objects in C# (hosts/unity/Cases.cs), which saves a
// scene of each. Those lines are run in two projects, and each plays its scenes in an editor's Play, one after another:
//   by Unity alone     A project with no Cheetah in it. The simulated scripts are made plain here (`plain`): MonoBehaviour for
//                      SimulatedIdentity, Rigidbody for PurrRigidbody, and FixedUpdate calls what [Simulate] is above
//   as a match         A project with the package, its bodies made simulated as the package's menu makes them, built by an
//                      installed purr
// Each project is one start of an editor, in batch mode with no graphics. The second plays a game of each case file.
//
//   node tests/engine_against_match/run.mjs --engine unity --work <folder> --unity <a Unity editor, 6000.0 or later>
//        --purr <an installed purr> [--editors <how many at once for the matches, 1 with nothing said>] [--only ...]
//        [--beside <a script of cases/unity/beside>]
//
// --beside puts one more simulated script in every match's project, which no scene has. What the build keeps of a scene can
// hang on what any code of the project asks, and what a scene does may not: the same known.txt holds with it.
//
// In --work, a folder's `engine` and `match` (`match2`...) are those projects, kept from one run to the next for Unity's import of them.
// match.log and engine.log are what the editors said.
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { builtIn, editorVersion, explain, launch, named, packageFolder } from "../../../unity/tests/batch.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const cases = join(here, "../cases/unity"), folders = ["2d", "3d", "game"];
const limit = 1800;

// A simulated mark on a method, and what Unity calls when the match calls that
const MESSAGES = { EarlySpawned: "Awake", Spawned: "Start", Enabled: "OnEnable", Disabled: "OnDisable", Destroyed: "OnDestroy" };
const TOUCHES = /^(Touched|Parted)(2D)?$/;

// A simulated script as a plain one of Unity's, which does the same with no Cheetah there
export function plain(text, file) {
    const each = [], heard = [];
    const lines = text.replace(/\r/g, "").split("\n");
    const out = lines.map((line, i) => {
        const wrong = what => Error(`${file}:${i + 1}: ${what} has no plain form here (hosts/unity.mjs, plain)`);
        if (/^using PurrNet/.test(line)) return null;
        // An animation's event calls the method of its name, which hears it in the match
        if (/^public struct \w+ : IEvent\b/.test(line)) return null;
        return line.replace(/^(\s*)\[([^\]]+)\]\s*/, (all, indent, marks) => {
            if (!/^(Simulate|On<)/.test(marks)) return all;
            const method = /^\s*(?:\[[^\]]+\]\s*)?(void|IEnumerator) (\w+)\(([^)]*)\)/.exec(line.slice(all.length) || lines[i + 1] || "");
            if (!method) throw wrong(`[${marks}] with no method right after it`);
            const [, returns, name, taken] = method;
            if (marks === "Simulate") {
                if (!/^(Fixed|Late)?Update$/.test(name)) each.push(`${name}(${taken.split(",").map(p => p.trim()).filter(Boolean).map(p => `GetComponent<${p.split(" ")[0]}>()`).join(", ")});`);
                return indent;
            }
            const on = /^On<(?:Events\.)?(\w+)>$/.exec(marks)?.[1];
            if (MESSAGES[on]) heard.push([MESSAGES[on], returns === "void" ? `${name}();` : `StartCoroutine(${name}());`, ""]);
            else if (on === "JointBroke") heard.push(["OnJointBreak", `${name}();`, "float force"]);
            else if (!on || (TOUCHES.test(on) ? !/^On(Collision|Trigger)/.test(name) : !new RegExp(`struct ${on} `).test(text))) throw wrong(`[${marks}]`);
            else if (!TOUCHES.test(on)) heard.push([on, `${name}(${taken ? "default" : ""});`, ""]);
            return indent;
        });
    }).filter(line => line !== null).join("\n")
        .replace(/\bSimulatedIdentity\b/g, "MonoBehaviour")
        .replace(/\bMatch\.(fixedDeltaTime|deltaTime)\b/g, "Time.fixedDeltaTime")
        .replace(/\bPurr(Rigidbody|Rigidbody2D|Animator|CharacterController|\w*Joint|\w*Joint2D|WheelCollider)\b/g, "$1");
    const left = /\b(Purr\w+|Match\.\w+|Events\.\w+|Stages\.\w+|\[(Local|View|Command))\b/.exec(out);
    if (left) throw Error(`${file}: \`${left[0]}\` is Cheetah's, and Unity alone has none (hosts/unity.mjs, plain)`);
    const calls = [];
    if (each.length) calls.push(`    void FixedUpdate()\n    {\n${each.map(c => `        ${c}\n`).join("")}    }`);
    for (const message of new Set(heard.map(([m]) => m))) {
        const its = heard.filter(([m]) => m === message);
        calls.push(`    void ${message}(${its[0][2]})\n    {\n${its.map(([, c]) => `        ${c}\n`).join("")}    }`);
    }
    return calls.length ? out.replace(/\}\s*$/, `\n${calls.join("\n\n")}\n}\n`) : out;
}

// What the harness reads of a script's public fields. It's C# that names them, as the package gives plain C# that does so the
// match's values as it's compiled, which reflection wouldn't have
export function reader(text, name) {
    const fields = [...text.matchAll(/^ {4}public (?!static|const)(bool|int|float|string|Vector2|Vector3)((?: \w+(?: = [^,;]+(?:\([^)]*\))?)?,?)+);/gm)]
        .flatMap(m => m[2].replace(/\([^)]*\)/g, "").split(",").map(f => f.trim().split(" ")[0]));
    return `public static class ${name}Read\n{\n    public static object Of(${name} of, string what)\n    {\n        switch (what)\n        {\n`
        + fields.map(f => `            case "${f}": return of.${f};\n`).join("") + "        }\n        return null;\n    }\n}\n";
}

export default function unity(options) {
    named("engine_against_match");
    for (const [tool, what] of [["unity", "a Unity editor's executable"], ["purr", "an installed purr"]]) {
        if (!options[tool]) throw Error(`--${tool} is missing: ${what}`);
        options[tool] = resolve(options[tool]);
        if (!existsSync(options[tool])) throw Error(`--${tool} names ${options[tool]}, which isn't there`);
    }
    const beside = options.beside && join(cases, "beside", `${options.beside}.cs`);
    if (beside && !existsSync(beside)) throw Error(`--beside names ${beside}, which isn't there`);
    const work = join(options.work, editorVersion(options.unity));

    const scripts = new Map(folders.flatMap(f => {
        const at = join(cases, f, "scripts");
        return existsSync(at) ? readdirSync(at).filter(n => n.endsWith(".cs")).map(n => [n.slice(0, -3), readFileSync(join(at, n), "utf8")]) : [];
    }));

    // Scripts with those they name
    function withTheirs(names) {
        const all = new Set(names);
        for (const name of all) for (const word of scripts.get(name).match(/\b[A-Z]\w+/g)) if (scripts.has(word)) all.add(word);
        return [...all].sort();
    }

    // A project of its own, its Library kept: the harness and the cases in an editor's assembly, and the scripts by `put`.
    // `games`: each has a folder of Games/, by its name, with the scenarios asked for
    function project(name, games, references, harness) {
        const at = join(work, name);
        for (const folder of ["Assets", "ProjectSettings", "Packages", "Games", "Temp", "Library/Purr"]) rmSync(join(at, folder), { recursive: true, force: true });
        for (const folder of ["Assets/Harness", "Assets/Game", "ProjectSettings", "Packages"]) mkdirSync(join(at, folder), { recursive: true });
        for (const file of harness) cpSync(join(here, "unity", file), join(at, "Assets/Harness", file));
        for (const folder of folders) for (const file of existsSync(join(cases, folder)) ? readdirSync(join(cases, folder)) : [])
            if (file.endsWith(".cs")) cpSync(join(cases, folder, file), join(at, "Assets/Harness", `${folder}_${file}`));
        writeFileSync(join(at, "Assets/Harness/EngineAgainstMatch.asmdef"), JSON.stringify({ name: "EngineAgainstMatch", references, includePlatforms: ["Editor"] }));
        writeFileSync(join(at, "Assets/csc.rsp"), "-langversion:preview\n");
        writeFileSync(join(at, "ProjectSettings/ProjectVersion.txt"), `m_EditorVersion: ${editorVersion(options.unity)}\n`);
        for (const [game, only] of games) {
            mkdirSync(join(at, "Games", game), { recursive: true });
            writeFileSync(join(at, "Games", game, "only.txt"), only.join("\n") + "\n");
        }
        const modules = ["physics", "physics2d", "animation", "imgui", "jsonserialize", "vehicles", "terrain", "terrainphysics", "tilemap"];
        writeFileSync(join(at, "Packages/manifest.json"), JSON.stringify({ dependencies: {
            ...(references.length ? { "dev.purrnet.cheetah": "file:" + packageFolder.replaceAll("\\", "/"), "com.unity.mathematics": builtIn(options.unity, "com.unity.mathematics", "1.3.2") } : {}),
            ...Object.fromEntries(modules.map(m => [`com.unity.modules.${m}`, "1.0.0"])),
        } }, null, 2));
        return at;
    }

    function put(at, name, text) {
        writeFileSync(join(at, `${name}.cs`), text);
        writeFileSync(join(at, `${name}Read.cs`), reader(scripts.get(name), name));
    }

    // What the editor made of the project's games
    async function play(at, name, games) {
        const ran = await launch(options.unity, ["-projectPath", at], { log: join(work, `${name}.log`), limit, what: `${name} on Unity`, env: { PURR_COMMAND: options.purr } });
        const said = existsSync(ran.log) ? readFileSync(ran.log, "utf8").replace(/\r/g, "") : "";
        const failed = /^\[against\] FAIL ([^]*?)(?=\n\n|$(?![^]))/m.exec(said)?.[1] ?? [...new Set(said.match(/^(Assets\S+\(\d+,\d+\): error .*|\w*Exception: .*(\n  at .*){0,4})$/gm))].slice(0, 20).join("\n");
        const read = (game, file) => JSON.parse(readFileSync(join(at, "Games", game, file), "utf8"));
        if (ran.code !== 0 || !games.every(([game]) => existsSync(join(at, "Games", game, "traces.json")))) throw Error(`Unity's ${name} run ended with ${ran.code}:\n${failed || explain(ran)}`);
        const all = games.map(([game]) => ({ ...read(game, "scenarios.json"), traces: read(game, "traces.json") }));
        return { scenarios: all.flatMap(g => g.scenarios), said: all.flatMap(g => g.said), traces: Object.assign({}, ...all.map(g => g.traces)) };
    }

    // As plain Unity: every scenario in one game
    async function playEngine(only, harness) {
        const games = [["all", only ?? ["*"]]];
        const at = project("engine", games, [], [...harness, "PlayEngine.cs"]);
        for (const [name, text] of scripts) put(join(at, "Assets/Game"), name, plain(text, `${name}.cs`));
        return play(at, "engine", games);
    }

    // As matches: a game of each case file, in --editors editors
    async function playMatch(scenarios, harness) {
        const games = new Map();
        for (const s of scenarios) games.set(s.game, [...games.get(s.game) ?? [], s]);
        const editors = Array.from({ length: Math.min(games.size, Number(options.editors ?? 1)) }, () => []);
        const size = its => its.reduce((sum, [, all]) => sum + all.length + 40, 0); // A game takes as long as some forty of its scenarios to compile and build
        for (const game of [...games].sort((a, b) => b[1].length - a[1].length)) editors.sort((a, b) => size(a) - size(b))[0].push(game);
        const all = await Promise.all(editors.map((its, i) => {
            const name = i ? `match${i + 1}` : "match";
            const each = its.map(([game, all]) => [game, all.map(s => s.name)]);
            const at = project(name, each, ["PurrNet.Cheetah.Api", "PurrNet.Cheetah.Runtime", "PurrNet.Cheetah.Editor"], [...harness, "PlayMatch.cs"]);
            for (const [game, all] of its) for (const script of withTheirs(all.flatMap(s => s.scripts))) put(join(at, "Games", game), script, scripts.get(script));
            if (beside) for (const [game] of its) cpSync(beside, join(at, "Games", game, `${options.beside}.cs`));
            return play(at, name, each);
        }));
        return { said: all.flatMap(g => g.said), traces: Object.assign({}, ...all.map(g => g.traces)) };
    }

    return {
        async play(only) {
            mkdirSync(work, { recursive: true });
            const harness = ["Scenario.cs", "Trace.cs", "Cases.cs", "Cases2D.cs", "Cases3D.cs", "CasesGame.cs"];
            // One after the other: an editor takes gigabytes
            const engine = await playEngine(only, harness), match = await playMatch(engine.scenarios, harness);
            const scenarios = engine.scenarios.map(s => ({
                name: s.name, says: s.says, ticks: s.ticks, from: s.from, unit: s.unit,
                watch: Object.fromEntries(s.watch.map(w => [w.value, w.kind])), allow: Object.fromEntries(s.allow.map(({ kind, within, ticks }) => [kind, { within, ticks }])),
            }));
            const of = name => {
                const said = state => match.said.filter(s => s.scenario === name && s.state === state).map(({ code, message }) => ({ code, message }));
                const trace = match.traces[name];
                if (said("refused").length) return { refused: said("refused") };
                if (said("broken").length) return { broken: said("broken")[0].message };
                return trace?.broken ? trace : trace ? { trace, warned: said("warned") } : undefined;
            };
            return {
                scenarios,
                engine: new Map(scenarios.map(s => [s.name, { runs: [{ by: "Unity", trace: engine.traces[s.name] }] }])),
                match: new Map(scenarios.map(s => [s.name, of(s.name)])),
            };
        },
    };
}
