// Godot: cases/godot/2d and 3d, each a game of its own, as a match has one kind of physics. A case is made of Godot's own
// nodes in GDScript (hosts/godot/cases.gd), which Godot saves as a scene. That scene is played twice:
//   by Godot alone     A project with no addon in it. The simulated scripts are made plain here (`plain`): the class
//                      Godot has for the simulated one, and _physics_process calls what `#@simulate` is above. 3D is
//                      played twice, by each of Godot's two physics engines: the same as one of them is the same
//   as a match         A project with the addon, built by an installed purr. Each scene is a level of a game that has
//                      up to 400 of them
//
//   node tests/engine_against_match/run.mjs --engine godot --work <folder> --godot <Godot's console executable, 4.5 or
//        later> --addon <the built addon> --purr <an installed purr> [--only ...] [--beside <class>]
//   --beside <class>   One of cases/godot/<2d or 3d>/beside, in every match, which no scene has. What the build keeps of a
//                      scene can hang on what any code asks, and nothing may play otherwise for it
import { spawn } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, renameSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const cases = join(here, "../cases/godot");

// What tables call a run of Godot's, and the physics engine it's by
const ENGINES = { "2d": [["Godot", "DEFAULT"]], "3d": [["Godot", "GodotPhysics3D"], ["Godot's Jolt", "Jolt Physics"]] };

// The scenes one game is given at most: each level is kinds of entity of its own, and a game has room for 1024
const GAME = 400;

const PLAIN = { SimulatedIdentity: "Node3D", SimulatedIdentity2D: "Node2D" };

// A simulated script as a plain one of Godot's, which does the same with no Cheetah there
export function plain(text, file) {
    const lines = text.replace(/\r/g, "").split("\n"), each = [], heard = [];
    lines.forEach((line, i) => {
        if (!line.startsWith("#@")) return;
        const fn = /^func (\w+)\(/.exec(lines[i + 1] ?? "")?.[1], on = /^#@on\((\w+)\)$/.exec(line)?.[1];
        if (fn && line === "#@simulate") each.push(fn);
        else if (fn && on) heard.push([on, fn]);
        else throw Error(`${file}:${i + 1}: \`${line}\` has no plain form here (hosts/godot.mjs, plain): #@simulate and #@on(<signal>) right above a function have`);
    });
    let out = lines.join("\n").replace(/\bSimulated\w*\b/g, name => {
        if (PLAIN[name]) return PLAIN[name];
        const own = /^Simulated((?:RigidBody|CharacterBody|AnimatableBody|Area|VehicleBody)[23]D)$/.exec(name)?.[1];
        if (!own) throw Error(`${file}: \`${name}\` is Cheetah's, and Godot alone has none`);
        return own;
    });
    const ready = heard.filter(([on]) => on === "spawned").map(([, fn]) => `\t${fn}()`);
    const signals = heard.filter(([on]) => on !== "spawned").map(([on, fn]) => `\t${on}.connect(${fn})`);
    if (ready.length || signals.length) out += `\n\nfunc _ready() -> void:\n${[...signals, ...ready].join("\n")}\n`;
    if (each.length) out += `\n\nfunc _physics_process(delta: float) -> void:\n${each.map(fn => `\t${fn}(delta)`).join("\n")}\n`;
    return out;
}

export default function godot(options) {
    for (const [tool, what] of [["godot", "Godot's console executable"], ["addon", "the built addon"], ["purr", "an installed purr"]]) {
        if (!options[tool]) throw Error(`--${tool} is missing: ${what}`);
        options[tool] = resolve(options[tool]);
        if (!existsSync(options[tool])) throw Error(`--${tool} names ${options[tool]}, which isn't there`);
    }
    if (!existsSync(join(options.addon, "bin"))) throw Error(`${options.addon} has no bin: build the purr_godot_addon target first`);

    function start(project, limit, ...args) {
        return new Promise((done, fail) => {
            const child = spawn(options.godot, ["--headless", "--path", project, ...args],
                { env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", PURR: options.purr }, windowsHide: true });
            let said = "";
            for (const pipe of [child.stdout, child.stderr]) pipe.setEncoding("utf8").on("data", text => {
                said += text;
                if (/^(SCRIPT ERROR|FAIL)\b/m.test(said)) setTimeout(() => child.kill(), 500); // It would go on, and come to nothing
            });
            const timer = setTimeout(() => { limit = 0; child.kill(); }, limit * 1000);
            child.on("error", fail);
            child.on("close", code => {
                clearTimeout(timer);
                writeFileSync(join(project, "..", "said.txt"), said, { flag: "a" });
                const erred = /^(SCRIPT ERROR|FAIL|USER ERROR|ERROR): .*(\n.*){0,12}/m.exec(said);
                if (code !== 0 || erred) fail(Error(`Godot in ${project} (${args.join(" ")}) ended with ${limit ? code ?? "that error" : "nothing in all its time"}:\n${erred?.[0] ?? said.slice(-2000)}`));
                else done(said);
            });
        });
    }

    // What makes the scripts' class names known. Godot 4.7.2 crashes now and then as it ends an import, all of it done
    async function importProject(at) {
        for (let left = 3; ; left--) {
            try { return await start(at, 120, "--import"); }
            catch (e) { if (left === 1) throw e; }
        }
    }

    // In 3D a body spins at 40 radians a second at most with Jolt. A new project's is 47, as much as a body turns with no limit
    const physics = (folder, engine) => `\n[physics]\n\n${folder}/physics_engine="${engine}"\n${folder === "3d" ? "jolt_physics_3d/limits/max_angular_velocity=40.0\n" : ""}`;

    // A project of its own: its settings, scripts/ and harness/
    function project(folder, name, script, more) {
        const at = join(options.work, folder, name);
        rmSync(at, { recursive: true, force: true });
        mkdirSync(join(at, "scripts"), { recursive: true });
        cpSync(join(here, "godot"), join(at, "harness"), { recursive: true });
        const scripts = join(cases, folder, "scripts");
        for (const file of readdirSync(scripts)) writeFileSync(join(at, "scripts", file), script(readFileSync(join(scripts, file), "utf8"), file));
        writeFileSync(join(at, "project.godot"), `config_version=5

[application]

config/name="Engine against match ${folder}"
config/folder="${folder}"
config/features=PackedStringArray("4.7")
run/main_scene="res://stage.tscn"

[debug]

file_logging/enable_file_logging=false
file_logging/enable_file_logging.pc=false
${more}`);
        return at;
    }

    async function playFolder(folder, only) {
        const own = join(options.work, folder);
        // What purr compiled of itself, kept from one run to the next as a game's project keeps it
        const compiled = name => join(own, name, ".godot/purr/src/.purr"), aside = name => `${own}-${name}-compiled`;
        for (const name of existsSync(own) ? readdirSync(own).filter(name => existsSync(compiled(name))) : []) {
            rmSync(aside(name), { recursive: true, force: true });
            renameSync(compiled(name), aside(name));
        }
        rmSync(own, { recursive: true, force: true });
        const wrote = name => join(own, name + ".json"), read = name => JSON.parse(readFileSync(wrote(name), "utf8"));
        const [[first, engine], ...others] = ENGINES[folder];

        const alone = project(folder, "engine", plain, physics(folder, engine));
        mkdirSync(join(alone, "cases"));
        for (const file of readdirSync(join(cases, folder)).filter(f => f.endsWith(".gd"))) cpSync(join(cases, folder, file), join(alone, "cases", file));
        mkdirSync(join(alone, "addons/purr/runtime"), { recursive: true });
        renameSync(join(alone, "harness/animator_plain.gd"), join(alone, "addons/purr/runtime/purr_animator.gd"));
        writeFileSync(join(alone, "stage.tscn"), '[gd_scene format=3]\n\n[node name="Stage" type="Node"]\n');
        writeFileSync(join(alone, "only.json"), JSON.stringify(only ?? ["*"]));
        await importProject(alone);
        const play = (at, name, make) => start(at, 300, "--fixed-fps", "60", "--script", "res://harness/play_engine.gd", "--", wrote(name), make);
        await play(alone, "engine", "make");
        const { scenarios, traces } = read("engine");
        if (!scenarios.length) return { scenarios, engine: [], match: {} };

        const size = Math.ceil(scenarios.length / Math.ceil(scenarios.length / GAME)), games = [];
        for (let i = 0; i < scenarios.length; i += size) games.push({ name: "match" + (i ? games.length + 1 : ""), scenarios: scenarios.slice(i, i + size) });
        for (const { name, scenarios } of games) matchProject(name, scenarios);

        function matchProject(name, scenarios) {
            const both = project(folder, name, text => text, physics(folder, others.at(-1)?.[1] ?? engine) + '\n[autoload]\n\nPurr="*res://addons/purr/runtime/purr_runner.gd"\n');
            for (const file of ["play_engine.gd", "animator_plain.gd", "cases.gd", "cases_2d.gd", "cases_3d.gd"]) rmSync(join(both, "harness", file));
            if (options.beside) cpSync(join(cases, folder, "beside", options.beside + ".gd"), join(both, "scripts", options.beside + ".gd"));
            cpSync(options.addon, join(both, "addons/purr"), { recursive: true });
            mkdirSync(join(both, "scenes"));
            for (const { scene } of scenarios) cpSync(join(alone, scene.slice("res://".length)), join(both, scene.slice("res://".length)));
            // Godot 4.7.2's --import faults where it finds a new extension on its way
            mkdirSync(join(both, ".godot"));
            writeFileSync(join(both, ".godot/extension_list.cfg"), "res://addons/purr/purr.gdextension\n");
            if (existsSync(aside(name))) {
                mkdirSync(dirname(compiled(name)), { recursive: true });
                renameSync(aside(name), compiled(name));
            }
            writeFileSync(wrote(name + "-scenes"), JSON.stringify({ scenarios }));
            writeFileSync(join(both, "stage.gd"), `class_name Stage\nextends SimulatedIdentity${folder === "2d" ? "2D" : ""}\n`);
            writeFileSync(join(both, "stage.tscn"), `[gd_scene format=3]\n\n[ext_resource type="Script" path="res://stage.gd" id="1"]\n\n[node name="Stage" type="Node${folder.toUpperCase()}"]\nscript = ExtResource("1")\n`);
        }

        const runs = [[first, traces]];
        await Promise.all([
            ...games.map(async ({ name }) => {
                const both = join(own, name);
                await importProject(both);
                await start(both, 900, "--fixed-fps", "60", "--script", "res://harness/play_match.gd", "--", wrote(name + "-scenes"), wrote(name));
            }),
            ...others.map(async ([by, other], i) => {
                const at = join(own, "engine" + (i + 2)), settings = join(at, "project.godot");
                cpSync(alone, at, { recursive: true });
                writeFileSync(settings, readFileSync(settings, "utf8").replace(`"${engine}"`, `"${other}"`));
                await play(at, "engine" + (i + 2), "");
                runs.push([by, read("engine" + (i + 2)).traces]);
            }),
        ]);
        return { scenarios, engine: scenarios.map(s => [s.name, { runs: runs.filter(([by]) => !s.by || by === s.by).map(([by, its]) => ({ by, trace: its[s.name] })) }]), match: Object.assign({}, ...games.map(({ name }) => read(name))) };
    }

    return {
        async play(only) {
            const played = await Promise.all(Object.keys(ENGINES).filter(f => existsSync(join(cases, f, "scripts"))).map(f => playFolder(f, only)));
            return {
                scenarios: played.flatMap(p => p.scenarios),
                engine: new Map(played.flatMap(p => p.engine)),
                match: new Map(played.flatMap(p => Object.entries(p.match))),
            };
        },
    };
}
