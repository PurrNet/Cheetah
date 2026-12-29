// A Unity project's scripts compiled as Unity's editor compiles them, without the editor: its rules for which script is in
// which assembly (.asmdef, .asmref, Assembly-CSharp, Plugins, Editor), its symbols, its own compiler and its own DLLs, by an
// editor's Data folder. Nothing of the project runs: the compiler reads it, and is given no analyzer or generator of its.

import { closeSync, cpSync, existsSync, mkdirSync, openSync, readFileSync, readSync, readdirSync, renameSync, rmSync, writeFileSync } from "node:fs";
import { createHash } from "node:crypto";
import { basename, dirname, join, relative, resolve } from "node:path";
import { run } from "../../../tools/test_program.mjs";

// Of Unity's registry, those the projects use, at versions this editor takes: Unity too gives an old project newer ones.
// Those of the editor's own folder (com.unity.ugui with TextMesh Pro, the render pipelines) are taken from there
const PACKAGES = {
    "com.unity.mathematics": "1.3.2", "com.unity.inputsystem": "1.18.0", "com.unity.timeline": "1.8.9", "com.unity.postprocessing": "3.5.1",
    "com.unity.cinemachine": "2.10.3", "com.unity.ai.navigation": "2.0.9", "com.unity.burst": "1.8.27", "com.unity.collections": "2.6.2",
    "com.unity.nuget.newtonsoft-json": "3.2.1", "com.unity.addressables": "2.6.0", "com.unity.scriptablebuildpipeline": "2.4.2",
    "com.unity.localization": "1.5.5", "com.unity.profiling.core": "1.0.2", "com.unity.searcher": "4.9.3",
    "com.unity.visualscripting": "1.9.9",
};
const REGISTRY = "https://download.packages.unity.com";

const slashes = (path) => path.replaceAll("\\", "/");
const json = (file) => JSON.parse(readFileSync(file, "utf8").replace(/^\uFEFF/, ""));

// ---- The editor ----

export function editorOf(data, dotnet) {
    data = slashes(resolve(data));
    const managed = `${data}/Managed/UnityEngine`, csc = `${data}/DotNetSdkRoslyn/csc.dll`;
    for (const needed of [managed, csc, `${data}/NetStandard/ref/2.1.0/netstandard.dll`, `${data}/Resources/PackageManager/BuiltInPackages`]) {
        if (!existsSync(needed)) throw new Error(`--unity is a Unity editor's Data folder, and ${data} has no ${relative(data, needed)}`);
    }
    // The version is in its path in Hub's folders, and said by its own packages everywhere: com.unity.ugui's `unity`
    const version = /(\d{4,}\.\d+\.\d+)[abf]\d+/.exec(data)?.[1] ?? `${json(`${data}/Resources/PackageManager/BuiltInPackages/com.unity.render-pipelines.core/package.json`).unity}.0`;
    const dlls = (folder) => readdirSync(folder).filter((file) => file.endsWith(".dll")).map((file) => `${folder}/${file}`);
    const references = [...dlls(managed), `${data}/NetStandard/ref/2.1.0/netstandard.dll`, ...dlls(`${data}/NetStandard/compat/2.1.0/shims/netfx`),
        ...dlls(`${data}/NetStandard/compat/2.1.0/shims/netstandard`), ...dlls(`${data}/NetStandard/Extensions/2.0.0`)];
    const [year, minor] = version.split(".").map(Number), defines = [`UNITY_${version.replaceAll(".", "_")}`, `UNITY_${year}_${minor}`, `UNITY_${year}`];
    // Every version there was up to its own. (Unity 6 is 6000.0 and on)
    for (const [from, first, last] of [[5, 3, 6], [2017, 1, 4], [2018, 1, 4], [2019, 1, 4], [2020, 1, 3], [2021, 1, 3], [2022, 1, 3], [2023, 1, 3], [6000, 0, minor]]) {
        for (let n = first; n <= last; n++) if (from < year || (from === year && n <= minor)) defines.push(`UNITY_${from}_${n}_OR_NEWER`);
    }
    defines.push(...("PLATFORM_ARCH_64 UNITY_64 UNITY_INCLUDE_TESTS ENABLE_UNITY_COLLECTIONS_CHECKS ENABLE_AUDIO ENABLE_CACHING ENABLE_CLOTH ENABLE_PHYSICS ENABLE_UNITYEVENTS ENABLE_VR ENABLE_UNITYWEBREQUEST ENABLE_DIRECTOR " +
        "ENABLE_MANAGED_JOBS PLATFORM_SUPPORTS_MONO ENABLE_VIDEO ENABLE_NAVIGATION_OFFMESHLINK_TO_NAVMESHLINK TEXTCORE_1_0_OR_NEWER PLATFORM_STANDALONE UNITY_STANDALONE ENABLE_MONO " +
        "NET_STANDARD_2_0 NET_STANDARD NET_STANDARD_2_1 NETSTANDARD NETSTANDARD2_1 ENABLE_PROFILER DEBUG TRACE UNITY_ASSERTIONS UNITY_EDITOR UNITY_EDITOR_64 ENABLE_BURST_AOT " +
        "ENABLE_LOCALIZATION ENABLE_SPRITES ENABLE_TERRAIN ENABLE_TILEMAP ENABLE_TIMELINE ENABLE_LEGACY_INPUT_MANAGER TEXTCORE_FONT_ENGINE_1_5_OR_NEWER TEXTCORE_TEXT_ENGINE_1_5_OR_NEWER " +
        "TEXTCORE_FONT_ENGINE_1_6_OR_NEWER CSHARP_7_OR_LATER CSHARP_7_3_OR_NEWER").split(" "),
    ...(process.platform === "win32" ? ["UNITY_EDITOR_WIN", "UNITY_STANDALONE_WIN", "PLATFORM_STANDALONE_WIN"] : ["UNITY_EDITOR_LINUX", "UNITY_STANDALONE_LINUX", "PLATFORM_STANDALONE_LINUX"]));
    return { data, csc, dotnet, version, references, defines };
}

// ---- Packages ----

/** The folder of a package of the editor's or, at PACKAGES' version, of Unity's registry; null for one that isn't taken. */
const unpacked = new Map();
const packageFolder = (editor, name, work) => unpacked.get(name) ?? unpacked.set(name, unpack(editor, name, work)).get(name);

async function unpack(editor, name, work) {
    const own = `${editor.data}/Resources/PackageManager/BuiltInPackages/${name}`;
    if (existsSync(own)) return own;
    const version = PACKAGES[name];
    if (!version) return null;
    const at = join(work, "packages", `${name}@${version}`);
    if (existsSync(at)) return slashes(at);
    const from = `${REGISTRY}/${name}/-/${name}-${version}.tgz`, got = await fetch(from);
    if (!got.ok) throw new Error(`${from}: ${got.status}`);
    const making = `${at}.part`;
    rmSync(making, { recursive: true, force: true });
    mkdirSync(making, { recursive: true });
    writeFileSync(join(making, "package.tgz"), Buffer.from(await got.arrayBuffer()));
    const ran = await run("tar", ["-xzf", "package.tgz"], { what: `unpacking ${name}`, cwd: making, seconds: 300 });
    if (ran.why) throw new Error(`${ran.why}\n${ran.out}`);
    renameSync(join(making, "package"), at);
    rmSync(making, { recursive: true, force: true });
    return slashes(at);
}

/** Every package `names` are and need, as name → { folder, version }. The engine's own modules are all there. */
async function packagesOf(editor, names, work) {
    const found = new Map(), left = [...names];
    while (left.length) {
        const name = left.pop();
        if (found.has(name) || name.startsWith("com.unity.modules.")) continue;
        const folder = await packageFolder(editor, name, work);
        if (!folder) continue;
        const said = json(`${folder}/package.json`);
        found.set(name, { folder, version: said.version });
        left.push(...Object.keys(said.dependencies ?? {}));
    }
    return found;
}

// ---- Which script is in which assembly ----

function versionIn(version, range) {
    if (!range) return true;
    const parts = (of) => of.trim().split(/[.-]/).map((part) => parseInt(part, 10) || 0);
    const order = (a, b) => {
        for (let i = 0; i < 3; i++) if ((parts(a)[i] ?? 0) !== (parts(b)[i] ?? 0)) return (parts(a)[i] ?? 0) - (parts(b)[i] ?? 0);
        return 0;
    };
    const both = /^([[(])\s*([^,\])]*)\s*(?:,\s*([^\])]*))?\s*([\])])$/.exec(range.trim());
    if (!both) return order(version, range) >= 0;
    const [, opens, least, most, closes] = both;
    if (most === undefined) return order(version, least) === 0;
    return (!least || (opens === "[" ? order(version, least) >= 0 : order(version, least) > 0)) && (!most || (closes === "]" ? order(version, most) <= 0 : order(version, most) < 0));
}

const managedDll = (file) => { // Not a pointer of git's large files, and not native
    const start = Buffer.alloc(2048), open = openSync(file, "r");
    readSync(open, start, 0, 2048, 0);
    closeSync(open);
    if (start.toString("latin1", 0, 2) !== "MZ") return false;
    const pe = start.readUInt32LE(0x3c);
    if (pe + 256 > 2048) return true;
    const plus = start.readUInt16LE(pe + 24) === 0x20b;
    return start.readUInt32LE(pe + 24 + (plus ? 112 : 96) + 14 * 8) !== 0; // The header a .NET assembly has
};

/** The assemblies of `root` (Assets of a project, or a package): { name, sources, definition, dlls } */
function assembliesOf(root, inAssets) {
    const definitions = [], refs = [], dlls = [], scripts = [];
    const walk = (folder, owner) => {
        const entries = readdirSync(folder, { withFileTypes: true }).sort((a, b) => (a.name < b.name ? -1 : 1));
        const own = entries.find((entry) => entry.isFile() && entry.name.endsWith(".asmdef")), ref = entries.find((entry) => entry.isFile() && entry.name.endsWith(".asmref"));
        if (own) {
            const file = `${folder}/${own.name}`, definition = json(file), meta = existsSync(`${file}.meta`) ? /^guid: (\w+)/m.exec(readFileSync(`${file}.meta`, "utf8"))?.[1] : null;
            definitions.push((owner = { name: definition.name, guid: meta, definition, sources: [] }));
        } else if (ref) refs.push((owner = { to: json(`${folder}/${ref.name}`).reference, sources: [] }));
        for (const entry of entries) {
            if (entry.name.startsWith(".") || entry.name.endsWith("~") || entry.name === "cvs") continue;
            const path = `${folder}/${entry.name}`;
            if (entry.isDirectory()) walk(path, owner);
            else if (entry.name.endsWith(".cs")) owner ? owner.sources.push(path) : scripts.push(path);
            else if (entry.name.endsWith(".dll") && managedDll(path)) {
                const meta = existsSync(`${path}.meta`) ? readFileSync(`${path}.meta`, "utf8") : "";
                if (/RoslynAnalyzer/.test(meta)) continue;
                dlls.push({ path, explicit: /isExplicitlyReferenced: 1/.test(meta), editor: /\/Editor\//.test(path) });
            }
        }
    };
    walk(root, null);
    if (inAssets && scripts.length) {
        const first = [], rest = [];
        for (const path of scripts) {
            const at = path.slice(root.length + 1);
            if (/(^|\/)Editor\//.test(at)) continue; // The editor's own scripts, which no game has
            (/^(Plugins|Standard Assets|Pro Standard Assets)\//.test(at) ? first : rest).push(path);
        }
        if (first.length) definitions.push({ name: "Assembly-CSharp-firstpass", sources: first, definition: null });
        if (rest.length) definitions.push({ name: "Assembly-CSharp", sources: rest, definition: null });
    }
    return { definitions, refs, dlls };
}

const forTests = (definition) => (definition.optionalUnityReferences ?? []).includes("TestAssemblies") || (definition.defineConstraints ?? []).includes("UNITY_INCLUDE_TESTS") ||
    (definition.references ?? []).some((one) => /TestRunner|nunit/i.test(one)) || (definition.precompiledReferences ?? []).some((one) => /nunit/i.test(one));

/**
 * The compiles of `roots` ([{ folder, assets }]), each after those it refers to: { name, sources, references, defines, unsafe,
 * own }. `versions` are the packages' for the symbols a definition asks by them. `ours` gives the assemblies whose sources are the project's.
 */
function compilesOf(editor, roots, versions, symbols) {
    const all = new Map(), guids = new Map(), dlls = [], refs = [];
    for (const root of roots) {
        const found = assembliesOf(root.folder, root.assets);
        for (const one of found.definitions) {
            const platforms = one.definition?.includePlatforms ?? [];
            if (one.definition && (forTests(one.definition) || (platforms.length && !platforms.includes("Editor")) || (one.definition.excludePlatforms ?? []).includes("Editor"))) continue;
            // Only the editor's: kept where a game's own refers to it, which then runs in the editor alone
            all.set(one.name, { ...one, editor: platforms.length === 1, own: root.assets });
            if (one.guid) guids.set(one.guid, one.name);
        }
        refs.push(...found.refs);
        dlls.push(...found.dlls);
    }
    const named = (reference) => (reference.startsWith("GUID:") ? guids.get(reference.slice(5)) : reference);
    for (const ref of refs) all.get(named(ref.to))?.sources.push(...ref.sources);
    const compiles = new Map();
    for (const one of all.values()) {
        const definition = one.definition, defines = [...editor.defines, ...symbols];
        for (const asked of definition?.versionDefines ?? []) {
            const has = asked.name === "Unity" ? editor.version : asked.name.startsWith("com.unity.modules.") ? "1.0.0" : versions.get(asked.name);
            if (has && versionIn(has, asked.expression)) defines.push(asked.define);
        }
        const meets = (constraint) => constraint.split("||").some((part) => (part.trim().startsWith("!") ? !defines.includes(part.trim().slice(1)) : defines.includes(part.trim())));
        if (!(definition?.defineConstraints ?? []).every(meets) || !one.sources.length) continue;
        const needs = definition ? definition.references?.map(named).filter((name) => name && all.has(name)) ?? []
            : [...all.values()].filter((other) => (other.definition ? other.definition.autoReferenced !== false && !other.editor : one.name === "Assembly-CSharp" && other.name === "Assembly-CSharp-firstpass")).map((other) => other.name);
        // As Unity hands them to every one
        for (const [at, name] of ["UnityEngine.UI", "UnityEditor.UI"].entries()) if (all.has(name) && !needs.includes(name) && !["UnityEngine.UI", "UnityEditor.UI"].slice(0, at + 1).includes(one.name)) needs.push(name);
        const beside = definition?.overrideReferences ? dlls.filter((dll) => definition.precompiledReferences?.includes(basename(dll.path))) : dlls.filter((dll) => !dll.explicit && !dll.editor);
        compiles.set(one.name, { name: one.name, sources: one.sources, defines, needs, dlls: beside.map((dll) => dll.path), unsafe: !!definition?.allowUnsafeCode, engine: !definition?.noEngineReferences, editor: one.editor, own: one.own });
    }
    // An editor's own assembly is compiled only where one that isn't needs it
    const kept = new Set(), keep = (name) => {
        const one = compiles.get(name);
        if (!one || kept.has(name)) return;
        kept.add(name);
        one.needs.forEach(keep);
    };
    for (const one of compiles.values()) if (!one.editor) keep(one.name);
    const order = [], seen = new Set(), visit = (name) => {
        if (seen.has(name) || !kept.has(name)) return;
        seen.add(name);
        compiles.get(name).needs.forEach(visit);
        order.push(compiles.get(name));
    };
    [...kept].forEach(visit);
    return order;
}

// ---- Compiling ----

/** What csc says of `compile` in `folder`, given the DLLs of those it needs: the DLL, and each error */
export async function csc(editor, compile, { folder, out, built, analyzer, seconds = 300 }) {
    mkdirSync(out, { recursive: true });
    const dll = slashes(join(out, `${compile.name}.dll`)), rsp = join(out, `${compile.name}.rsp`), added = join(out, `${compile.name}.UnityAdditionalFile.txt`);
    writeFileSync(added, resolve(folder));
    const references = [...(compile.engine ? editor.references : editor.references.filter((path) => !path.includes("/Managed/"))), ...compile.dlls, ...reached(compile, built)];
    writeFileSync(rsp, [
        "-target:library", `-out:"${dll}"`, ...compile.defines.map((define) => `-define:${define}`), ...references.map((path) => `-r:"${path}"`),
        ...(analyzer ? [`-analyzer:"${slashes(analyzer)}"`] : []), ...compile.sources.map((path) => `"${relativeTo(folder, path)}"`), "/unsafe" + (compile.unsafe ? "+" : "-"),
        "/deterministic", "/optimize+", "/debug-", "/nologo", "/RuntimeMetadataVersion:v4.0.30319", "/nowarn:0169,0649,0282,1701,1702", "-langversion:preview",
        "/utf8output", "/preferreduilang:en-US", "/warn:0", `/additionalfile:"${slashes(added)}"`,
    ].join("\n"));
    const env = { DOTNET_ROLL_FORWARD: "Major", DOTNET_gcServer: "0", DOTNET_CLI_TELEMETRY_OPTOUT: "1", PURR_LOWERED: resolve(out, "lowered") };
    const ran = await run(editor.dotnet, ["exec", editor.csc, "/noconfig", `@${rsp}`], { what: `csc ${compile.name}`, cwd: folder, seconds, env });
    const errors = [...ran.out.matchAll(/^(?:(.+?)\((\d+),(\d+)\): )?error (\w+): (.*)$/gm)].map(([, file, line, , code, message]) => ({ file: file ? slashes(file) : "", line: Number(line ?? 0), code, message: message.replace(/ \[.*\]$/, "") }));
    return { dll, errors, ran };
}

const relativeTo = (folder, path) => {
    const at = slashes(relative(folder, path));
    return at.startsWith("..") ? path : at;
};

// The DLLs of those `compile` refers to. Unity hands an assembly those it names alone, and so are these
const reached = (compile, built) => compile.needs.map((name) => built.get(name)).filter(Boolean);

/** The packages' assemblies compiled once for every project that has the same ones: name → DLL */
const once = new Map();
async function compilePackage(editor, compile, built, work) {
    const key = createHash("sha256").update(JSON.stringify([editor.version, compile.sources, compile.defines, compile.needs.map((name) => built.get(name)), compile.dlls])).digest("hex").slice(0, 16);
    const out = join(work, "assemblies", `${compile.name}-${key}`);
    if (!once.has(out)) once.set(out, (async () => {
        const dll = slashes(join(out, `${compile.name}.dll`));
        if (existsSync(join(out, ".made"))) return dll;
        const made = await csc(editor, compile, { folder: dirname(out), out, built });
        if (made.errors.length || made.ran.why) throw new Error(`${compile.name} of a package doesn't compile with this editor: ${made.errors.slice(0, 3).map((error) => `${error.file}(${error.line}): ${error.code} ${error.message}`).join("; ") || `${made.ran.why}\n${made.ran.out.slice(-600)}`}`);
        writeFileSync(join(out, ".made"), "");
        return dll;
    })());
    return once.get(out);
}

// Scripting Define Symbols, for a desktop
const symbolsIn = (settings) => (/^ {2}scriptingDefineSymbols:\n(?: {4}.*\n)*? {4}(?:1|Standalone): (.*)$/m.exec(settings.replaceAll("\r\n", "\n"))?.[1] ?? "").split(";").map((one) => one.trim()).filter(Boolean);

/**
 * The project in `folder` ready to compile: its own assemblies in order, and the DLLs of every package it has with
 * `cheetah` (the folder of this repository's package). A package that doesn't compile is left out, and said in `without`.
 */
export async function projectOf(editor, folder, { cheetah, work, slot }) {
    folder = slashes(resolve(folder));
    const manifest = existsSync(`${folder}/Packages/manifest.json`) ? json(`${folder}/Packages/manifest.json`).dependencies ?? {} : {};
    const packages = await packagesOf(editor, ["com.unity.ugui", ...Object.keys(json(`${cheetah}/package.json`).dependencies), ...Object.keys(manifest)], work);
    const settings = existsSync(`${folder}/ProjectSettings/ProjectSettings.asset`) ? readFileSync(`${folder}/ProjectSettings/ProjectSettings.asset`, "utf8") : "";
    const embedded = existsSync(`${folder}/Packages`) ? readdirSync(`${folder}/Packages`, { withFileTypes: true }).filter((entry) => entry.isDirectory() && existsSync(`${folder}/Packages/${entry.name}/package.json`)).map((entry) => `${folder}/Packages/${entry.name}`) : [];
    const versions = new Map([...packages].map(([name, one]) => [name, one.version]));
    const roots = [...[...packages.values()].map((one) => ({ folder: one.folder })), { folder: slashes(resolve(cheetah)) }, ...embedded.map((path) => ({ folder: path })), { folder: `${folder}/Assets`, assets: true }];
    const order = compilesOf(editor, roots, versions, 
        [...(packages.has("com.unity.inputsystem") && !/activeInputHandler: 0/.test(settings) ? ["ENABLE_INPUT_SYSTEM"] : []), ...symbolsIn(settings)]);
    const built = new Map(), without = [], making = new Map();
    await Promise.all(order.filter((one) => !one.own).map((one) => {
        const makes = (async () => {
            await Promise.all(one.needs.map((name) => making.get(name)));
            try {
                built.set(one.name, await slot(() => compilePackage(editor, one, built, work)));
            } catch (error) {
                without.push(error.message);
            }
        })();
        making.set(one.name, makes);
        return makes;
    }));
    return { order: order.filter((one) => one.own), packages: order.filter((one) => !one.own), built, without };
}

/** What Unity leaves of its last compile, which purr-port reads: a build graph that names the compiler and each response file */
export function leaveBuild(editor, folder, compiles, out) {
    const at = join(folder, "Library/Bee");
    rmSync(at, { recursive: true, force: true });
    mkdirSync(at, { recursive: true });
    writeFileSync(join(at, "1900b0aE.dag.json"), JSON.stringify({
        Nodes: compiles.map((one) => ({ Annotation: `Csc ${slashes(join(out, one.name))}.dll (+2 others)`, Action: `"${editor.dotnet}" exec "${editor.csc}" /nostdlib /noconfig /shared "@${slashes(join(out, one.name))}.rsp"` })),
    }));
}
