// Unreal's side of engine_against_match. The cases are cases/unreal/<game>/: its <Game>Cases.cpp says the scenes, each a sentence, what
// is in it and what is watched, by hosts/unreal/Harness/Scene.h, and the files beside it are the simulated C++ they have. The
// Blueprints are drawn there too, node by node.
//
// Two projects are made of them, with no windows and no graphics, each scene from the same lines:
//   engine   Plain Unreal, with no plugin in the project. The same C++, as hosts/unreal/Plain has the names it's written with
//            as Unreal's own calls, and `plain` writes beside a class which of its methods its marks name. What isn't there
//            doesn't compile
//   match    The project with the plugin. A game a folder of the cases: its level is built by the plugin and purr as Play
//            builds it, and played as Play plays it, a tick at a time
//
//   --unreal <folder>     Unreal: the folder that has Engine
//   --purr <purr>         An installed purr
//   --library <file>      The match library, purr_unreal, as the release preset builds it
//   --limit <seconds>     For a build or a run of Unreal's (3600)
//   --beside <class>      One of cases/unreal/beside, in every match, which no scene has. What the build keeps of a level can
//                         hang on what any code asks, and nothing may play otherwise for it
//
// Both projects stay in <work>/<Unreal's version>/, so the next run compiles what changed.
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import { basename, dirname, join, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { building, editorProgram, run, withoutZen } from "../../../unreal/tests/program.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const root = resolve(here, "../../..");
const cases = join(here, "../cases/unreal");
const system = { win32: "Win64", darwin: "Mac", linux: "Linux" }[process.platform];

const files = folder => readdirSync(folder, { recursive: true }).filter(f => statSync(join(folder, f)).isFile()).map(f => f.replaceAll("\\", "/"));

// Where what opens at `at` closes
function past(text, at) {
    const open = text[at], close = { "(": ")", "{": "}" }[open];
    for (let deep = 0, i = at; i < text.length; i++) {
        if (text[i] === open) deep++;
        else if (text[i] === close && !--deep) return i + 1;
    }
    throw Error(`a ${open} isn't closed`);
}

// A header of simulated C++ for a project without the plugin: beside each GENERATED_BODY(), what Unreal's own calls of the
// class run (Plain/Simulated.h), on the same line. The rest is as it was
export function plain(text, file) {
    const wrong = what => Error(`${file}: ${what}. hosts/unreal.mjs has no way to say it in plain Unreal`);
    return text.replace(/\bclass\s+(?:\w+_API\s+)?(\w+)(\s*(?:final\s*)?:\s*public\s+)(\w+)([^;{]*)\{/g, (whole, name, as, base, more, at) => {
        const body = text.slice(at + whole.length - 1, past(text, at + whole.length - 1));
        return base === "ASimulatedActor" && /\bUPurrCharacterMovement\b/.test(body) ? `class ${name}${as}APlainCharacter${more}{` : whole;
    }).replace(/\bclass\s+(?:\w+_API\s+)?(\w+)\s*(?:final\s*)?:\s*public\s+(\w+)[^;{]*(?=\{)/g, (whole, name, base, at, all) => {
        const from = at + whole.length, body = all.slice(from, past(all, from));
        const calls = [];
        for (const mark of body.matchAll(/^[ \t]*(SIMULATE|ON)\(([^)]*)\)\s*(?:UFUNCTION\([^)]*\)\s*)?(virtual\s+)?(\w+)\s+(\w+)\s*\(([^)]*)\)([^;{]*)/gm)) {
            const [, kind, words, , gives, method, takes, after] = mark;
            if (gives !== "void") throw wrong(`${name}::${method} gives a ${gives}`);
            if (/\boverride\b/.test(after)) continue; // The class above calls it
            const late = /^After\s*=\s*Stages::Physics$/.test(words.trim());
            if (kind === "SIMULATE" && words.trim() && !late) throw wrong(`SIMULATE(${words}) of ${name}::${method}`);
            if (kind === "ON" && !/^\w+$/.test(words)) throw wrong(`ON(${words}) of ${name}::${method}`);
            const event = kind === "ON" ? words : late ? "Late" : "Tick";
            const type = /^(?:const\s+)?(\w+)/.exec(takes.trim())?.[1];
            calls.push(`if (PlainIs == TEXT("${event}")) ${method}(${type ? `*static_cast<const ${type}*>(PlainHas)` : ""});`);
        }
        if (/\b(ON_CHANGED|COMMAND|VIEW_CALL|SHOULD_PREDICT)\(/.test(body)) throw wrong(`${name} has an ${RegExp.lastMatch}`);
        marks.set(name, calls.length && `virtual void PlainHear(const FString& PlainIs, const void* PlainHas) override { Super::PlainHear(PlainIs, PlainHas); ${calls.join(" ")} }`);
        return whole;
    }).replace(/(\bclass\s+(?:\w+_API\s+)?(\w+)\s*(?:final\s*)?:\s*public\s+\w+[^;{]*\{\s*GENERATED_BODY\(\))/g, (whole, all, name) => marks.get(name) ? `${all} public: ${marks.get(name)} private:` : whole);
}
const marks = new Map();

export default function unreal(options) {
    for (const [tool, what] of [["unreal", "the folder of Unreal that has Engine"], ["purr", "an installed purr"], ["library", "the match library, purr_unreal"]]) {
        if (!options[tool]) throw Error(`--${tool} is missing: ${what}`);
        options[tool] = resolve(options[tool]);
        if (!existsSync(options[tool])) throw Error(`--${tool} names ${options[tool]}, which isn't there`);
    }
    if (options.beside && !existsSync(join(cases, "beside", `${options.beside}.h`))) throw Error(`--beside names ${options.beside}, which cases/unreal/beside doesn't have`);
    const engine = join(options.unreal, "Engine"), limit = Number(options.limit ?? 3600);
    const { MajorVersion, MinorVersion } = JSON.parse(readFileSync(join(engine, "Build/Build.version"), "utf8"));
    const work = join(options.work, `${MajorVersion}.${MinorVersion}`);

    // A folder of a project's: what's written into it, and at the end what an older run left in it goes. A file that is as it
    // was keeps its time, so Unreal compiles what changed alone
    function folder(at) {
        const there = new Set();
        return {
            put(name, content) {
                const to = join(at, name), bytes = Buffer.from(content);
                there.add(name);
                if (existsSync(to) && readFileSync(to).equals(bytes)) return;
                mkdirSync(dirname(to), { recursive: true });
                writeFileSync(to, bytes);
            },
            all(from, into = "", by = (_, bytes) => bytes) {
                for (const f of files(from)) this.put(into + f, by(f, readFileSync(join(from, f))));
            },
            done() {
                for (const f of files(at)) if (!there.has(f)) rmSync(join(at, f));
            },
        };
    }

    async function make(name, hasPlugin) {
        const at = join(work, name), kit = join(here, "unreal");
        mkdirSync(join(at, "Source"), { recursive: true });
        const source = folder(join(at, "Source"));
        source.all(join(kit, "Project/Source"));
        source.all(join(kit, "Harness"), "Against/Harness/");
        source.all(join(kit, hasPlugin ? "Match" : "Engine"), hasPlugin ? "Against/Match/" : "Against/Engine/");
        if (!hasPlugin) source.all(join(kit, "Plain"), "Against/Plain/");
        for (const f of ["PurrDrawing.h", "PurrAnimDrawing.h"]) source.put(`Against/Harness/${f}`, readFileSync(join(root, "unreal/tests/PurrTest/Source/PurrTest", f)));
        source.all(cases, "Against/Cases/", (f, bytes) => !hasPlugin && f.endsWith(".h") ? plain(bytes.toString(), f) : bytes);
        for (const f of files(cases)) if (!/\.(h|cpp)$/.test(f)) rmSync(join(at, "Source/Against/Cases", f), { force: true });
        source.done();
        cpSync(join(kit, "Project/Config"), join(at, "Config"), { recursive: true });
        if (hasPlugin) {
            const plugin = folder(join(at, "Plugins/Purr/Source")), whole = join(root, "unreal/Purr");
            plugin.all(join(whole, "Source"));
            plugin.done();
            cpSync(whole, join(at, "Plugins/Purr"), { recursive: true, filter: f => !relative(whole, f).startsWith("Source") });
            mkdirSync(join(at, "Plugins/Purr/Native/Include"), { recursive: true });
            mkdirSync(join(at, "Plugins/Purr/Native", system), { recursive: true });
            cpSync(join(root, "unreal/native/purr_unreal.h"), join(at, "Plugins/Purr/Native/Include/purr_unreal.h"), { preserveTimestamps: true });
            cpSync(options.library, join(at, "Plugins/Purr/Native", system, basename(options.library)), { preserveTimestamps: true });
        }
        const off = ["UdpMessaging", "TcpMessaging"].map(Name => ({ Name, Enabled: false }));
        writeFileSync(join(at, "Against.uproject"), JSON.stringify({ FileVersion: 3, EngineAssociation: `${MajorVersion}.${MinorVersion}`,
            Modules: [{ Name: "Against", Type: "UncookedOnly", LoadingPhase: "Default" }], Plugins: [...hasPlugin ? [{ Name: "Purr", Enabled: true }] : [], ...off] }, null, 2));

        const log = join(work, `${name}-build.log`), scripts = join(engine, "Build/BatchFiles");
        const command = system === "Win64" ? join(scripts, "Build.bat") : join(scripts, system, "Build.sh");
        if (await run(`Unreal's build of ${name}`, command, ["AgainstEditor", system, "Development", `-Project=${join(at, "Against.uproject")}`, ...building, "-NoHotReload", "-WaitMutex"], log, limit)) {
            const said = readFileSync(log, "utf8").split(/\r?\n/).filter(l => /error|conflict|duplicate|^\* |Result:/i.test(l));
            throw Error(`the ${name}'s project doesn't build:\n${[...new Set(said)].slice(0, 30).join("\n") || `See ${log}`}`);
        }
        return at;
    }

    async function play(name, only) {
        const at = await make(name, name === "match"), out = join(work, `${name}.json`), now = `${out}.now`, log = join(work, `${name}.log`), saved = join(at, "Saved/Crashes");
        rmSync(out, { force: true });
        for (;;) {
            for (const f of [now, saved]) rmSync(f, { recursive: true, force: true });
            const words = [join(at, "Against.uproject"), "-run=Against", `-Out=${out}`, ...options.beside && name === "match" ? [`-Beside=${options.beside}`] : [], ...only ? [`-Only=${only.join(",")}`] : [],
                "-nullrhi", "-unattended", "-nosound", "-nosplash", "-NoShaderCompile", ...withoutZen(engine), "-notraceserver", "-stdout", "-FullStdOutLogOutput", "-AllowUnsafeBlueprintCalls"];
            const code = await run(`Unreal's run of ${name}`, editorProgram(engine, system), words, log, limit, { PURR: options.purr });
            const did = existsSync(out) ? readFileSync(out, "utf8").split("\n").filter(Boolean).map(l => JSON.parse(l)) : [];
            if (!code) return did;
            const crash = existsSync(saved) ? files(saved).filter(f => f.endsWith("CrashContext.runtime-xml")).map(f => readFileSync(join(saved, f), "utf8"))[0] : null;
            if (name === "engine" || !crash || !existsSync(now)) {
                const said = readFileSync(log, "utf8").split(/\r?\n/).filter(l => /\[against\]|Error:|Fatal|Assertion|LogPurr/.test(l));
                throw Error(`the ${name}'s run ended with ${code}:\n${said.slice(-30).join("\n")}\nSee ${log}`);
            }
            // The match took the editor with it. Those of its level are broken, and the others are played by another
            const its = readFileSync(now, "utf8").split(/\r?\n/).filter(Boolean), of = tag => (new RegExp(`<${tag}>([^]*?)</${tag}>`).exec(crash)?.[1] ?? "").trim();
            const broken = `it crashes the game${its.length > 1 ? `, with the ${its.length} of its level` : ""}: ${of("ErrorMessage")} in ${of("CallStack").split("\n").slice(0, 5).map(l => l.replace(/^.*?!| \[.*$/g, "").trim()).join(" < ")}`;
            writeFileSync(out, [...did, ...its.map(name => ({ scenario: { name }, warned: [], broken }))].map(one => JSON.stringify(one) + "\n").join(""));
        }
    }

    return {
        async play(only) {
            const plainly = await play("engine", only), matched = plainly.length ? await play("match", only) : [];
            return {
                scenarios: plainly.map(one => one.scenario),
                engine: new Map(plainly.map(one => [one.scenario.name, { runs: [{ by: "Unreal", trace: one.trace }] }])),
                match: new Map(matched.map(one => [one.scenario.name, one])),
            };
        },
    };
}
