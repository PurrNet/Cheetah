// Writes compiler/src/unreal_names.inc: what Unreal calls types of its own, which a type of a project's .purr files can't be
// called too (shared_api.c says it with Purr in front). Unreal's header tool takes two types for one whose names differ by
// their first letter or by case alone, so `component Character` can't be UCharacter beside ACharacter.
//
//   node tools/unreal_names.mjs <engine folder, as UE_5.8> [<another>...]   writes the names of those engines, together
//   node tools/unreal_names.mjs <engine folder> --check                     says which names of that engine the file lacks
//
// Write it from an installed 5.8 and each newer one: a version has names of its own, and the launcher's have Fab's too.
// They're in the compiler, and not asked of the editor, as the headers are written with no editor too, before a build, and are
// to say the same on every machine. The types of every module and of the plugins that are on by default, of up to three words:
// of a longer one, or of another plugin's, Unreal's header tool says itself which two have one name.
import { existsSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

// What Unreal's header tool knows each type of a header by: AActor as Actor, and EAxis as EAxis
export function typesOf(header) {
    if (!/\bU(CLASS|STRUCT|ENUM|INTERFACE)\b/.test(header)) return [];
    const types = /\bU(CLASS|STRUCT|ENUM|INTERFACE)\s*\((?:[^()]|\((?:[^()]|\([^()]*\))*\))*\)\s*(?:class|struct|enum\s+class|enum|namespace)\s+(?:(?:alignas\s*\([^)]*\)|\w+_API|UE_DEPRECATED\w*\s*\([^)]*\)|\[\[[^\]]*\]\])\s+)*([A-Za-z_]\w*)/g;
    const code = header.replace(/"(?:[^"\\\n]|\\.)*"|\/\*[^]*?\*\/|\/\/[^\n]*/g, (text) => (text[0] === '"' ? '""' : "")); // An example in either is no type
    return [...code.matchAll(types)].map(([, kind, name]) => (kind === "ENUM" ? name : name.replace(/^[AUFI](?=[A-Z])/, "")));
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) main();

function main() {
    const file = join(dirname(dirname(fileURLToPath(import.meta.url))), "compiler", "src", "unreal_names.inc");
    const args = process.argv.slice(2), check = args.includes("--check"), roots = args.filter((a) => a !== "--check");
    const wrong = roots.find((root) => !existsSync(join(root, "Engine", "Source", "Runtime")));
    if (!roots.length || wrong || (check && roots.length > 1)) {
        console.error(`usage: node tools/unreal_names.mjs <engine folder> [<another>...], or <engine folder> --check${wrong ? `\n${wrong} has no Engine/Source/Runtime` : ""}`);
        process.exit(2);
    }

    const names = new Map(); // By how the header tool compares them: as if none had a capital
    const words = (name) => name.replace(/^E(?=[A-Z])/, "").match(/[A-Z]+(?![a-z])|[A-Z][a-z0-9]*|[a-z0-9]+/g)?.length ?? 0;
    function add(name) {
        const key = name.toLowerCase();
        if (!name.includes("_") && words(name) <= 3 && !(names.get(key) <= name)) names.set(key, name);
    }

    const unmarked = /^class\s+(?:\w+_API\s+)?U([A-Z]\w*)\s*(?:final\s*)?(?::[^;]*)?$/gm; // UPackage, which no macro is over
    function read(folder, core) {
        for (const e of readdirSync(folder, { withFileTypes: true })) {
            const at = join(folder, e.name);
            if (e.isDirectory()) read(at, core);
            else if (e.name.endsWith(".h")) {
                const text = readFileSync(at, "utf8");
                if (core) for (const [, name] of text.matchAll(unmarked)) add(name);
                for (const name of typesOf(text)) add(name);
            }
        }
    }
    // Adds an engine's names, and gives its version
    function readEngine(engine) {
        for (const part of ["Runtime", "Editor", "Developer"])
            for (const module of readdirSync(join(engine, "Source", part), { withFileTypes: true }))
                if (module.isDirectory()) read(join(engine, "Source", part, module.name), module.name === "CoreUObject");

        const plugins = new Map(), on = new Set();
        (function find(folder) {
            const all = readdirSync(folder, { withFileTypes: true }), own = all.find((e) => e.name.endsWith(".uplugin"));
            if (own) plugins.set(own.name.slice(0, -".uplugin".length), { folder, says: JSON.parse(readFileSync(join(folder, own.name), "utf8").replace(/^\uFEFF/, "").replace(/,(?=\s*[\]}])/g, "")) });
            else for (const e of all) if (e.isDirectory()) find(join(folder, e.name));
        })(join(engine, "Plugins"));
        function turnOn(name) {
            const plugin = plugins.get(name);
            if (!plugin || on.has(name)) return;
            on.add(name);
            if (existsSync(join(plugin.folder, "Source"))) read(join(plugin.folder, "Source"), false);
            for (const other of plugin.says.Plugins ?? []) if (other.Enabled) turnOn(other.Name); // What it needs is on with it
        }
        for (const [name, { says }] of plugins) if (says.EnabledByDefault) turnOn(name);
        const { MajorVersion: major, MinorVersion: minor } = JSON.parse(readFileSync(join(engine, "Build", "Build.version"), "utf8"));
        return `${major}.${minor}`;
    }
    const versions = roots.map((root) => readEngine(join(root, "Engine")));

    if (check) {
        const has = new Set([...readFileSync(file, "utf8").matchAll(/"(\w+)"/g)].map(([, name]) => name.toLowerCase()));
        const lacks = [...names].filter(([key]) => !has.has(key)).map(([, name]) => name);
        if (lacks.length) {
            console.error(`compiler/src/unreal_names.inc lacks ${lacks.length} of this Unreal's names, as ${lacks.slice(0, 8).join(", ")}. Write it again, from this engine and the others it was written from (its first line): node tools/unreal_names.mjs "${roots[0]}" <another>...`);
            process.exit(1);
        }
        console.log(`compiler/src/unreal_names.inc has the ${names.size} names of this Unreal`);
        process.exit(0);
    }
    let text = `// Written by tools/unreal_names.mjs from Unreal ${versions.join(" and ")}: what types of its own are called, in the order that has no capitals\nstatic const char *const unreal_names[] = {`, line = "";
    for (const [, name] of [...names].sort(([a], [b]) => (a < b ? -1 : 1))) {
        if (line.length + name.length + 4 > 156) {
            text += `\n    ${line.trimEnd()}`;
            line = "";
        }
        line += `"${name}", `;
    }
    writeFileSync(file, `${text}\n    ${line.trimEnd()}\n};\n`);
    console.log(`${names.size} names, of Unreal ${versions.join(" and ")}, in ${file}`);
}
