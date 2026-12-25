// Times the analyzer on a big assembly: the compile of a generated game of a thousand plain C# files and a few dozen
// simulated classes, with no analyzer and with the package's. What it adds is what a game with everything in
// Assembly-CSharp waits for at each change.
//
//   node tools/bench_analyzer.mjs [--plain 1000] [--simulated 40] [--rounds 3] [--saves 8] [--analyzer <dll>] [--against <dll>] [--keep <folder>]
//
// Two times each: a first compile, by a compiler just started, and a save, by a compiler that has compiled the game
// before, as the one Unity keeps has: a line of a plain file changes and the game is compiled again, --saves times.
// --against times a second analyzer (one built from another commit), and says whether every file the two wrote (the
// Purr, its map, the identities, the generated C#) is the same, byte for byte: a change for speed alone changes none.
// Each time is the least of the rounds, the compiles one after another and in turn, so what else the machine does falls
// on all of them. A build beside it still doubles a time: run it with nothing else building.
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { basename, dirname, join, relative, resolve } from "node:path";
import { performance } from "node:perf_hooks";
import { fileURLToPath } from "node:url";

const repo = dirname(dirname(fileURLToPath(import.meta.url)));
const shipped = join(repo, "unity/dev.purrnet.cheetah/Runtime/Api/Analyzer/PurrNet.Cheetah.CSharp.Analyzer.dll");
const opts = { plain: 1000, simulated: 40, rounds: 3, saves: 8, analyzer: shipped, against: null, keep: null };
for (let i = 2; i < process.argv.length; i += 2) {
    const name = process.argv[i].slice(2), value = process.argv[i + 1];
    if (!process.argv[i].startsWith("--") || !(name in opts) || value === undefined) {
        console.error("usage: node tools/bench_analyzer.mjs [--plain N] [--simulated N] [--rounds N] [--saves N] [--analyzer <dll>] [--against <dll>] [--keep <folder>]");
        process.exit(2);
    }
    opts[name] = typeof opts[name] === "number" ? Math.max(1, Number(value)) : resolve(value);
}

function run(exe, args, cwd = repo, env = process.env) {
    const start = performance.now();
    const done = spawnSync(exe, args, { cwd, env, windowsHide: true, encoding: "utf8", maxBuffer: 1 << 28 });
    if (done.status !== 0)
        throw new Error(`${exe} ${args[0]} ... failed (exit ${done.status}):\n${(done.stdout ?? "").slice(0, 4000)}${done.stderr ?? done.error}`);
    return { seconds: (performance.now() - start) / 1000, out: done.stdout };
}

// ---- The game ----

// One of the simulated classes, with what the lowering reads twice or searches the assembly for: a data class changed
// through a list, elements asked for that may not be there, a comparison, an event, a tag, a kept body, a command.
const simulated = i => `using System;
using System.Collections.Generic;
using System.Linq;
using UnityEngine;
using PurrNet.Cheetah;

namespace Game.Units
{
    [Serializable]
    public class Slot${i} { public int id; public int count; public float weight; }

    public partial class Unit${i} : SimulatedIdentity
    {
        public static List<Unit${i}> All = new List<Unit${i}>();
        public event Action<int> Hurt;
        public List<Slot${i}> slots = new List<Slot${i}>();
        public int health = 100, kills, best;
        public float speed = ${i % 7 + 1}f;
        public string targetTag = "Player";
        public GameObject target;
        public Unit${i} rival;
        public Transform model;
        PurrRigidbody body;

        [On<Events.Spawned>] void OnSpawned() { body = GetComponent<PurrRigidbody>(); All.Add(this); }

        Slot${i} Find(int id) => slots.Find(s => s.id == id);

        [Simulate]
        void Step()
        {
            foreach (var slot in slots) slot.weight += speed * 0.5f;
            var found = Find(health % 5);
            if (found != null) found.count++;
            slots.Sort((a, b) => a.count.CompareTo(b.count));
            best = slots.Count > 0 ? slots.Max(s => s.count) : 0;
            if (target != null && target.CompareTag(targetTag)) kills++;
            if (rival != null && rival.health < health) Damage(1);
            switch (health % 3)
            {
                case 0: kills++; goto case 1;
                case 1: best++; break;
            }
        }

        public void Damage(int amount)
        {
            health -= amount;
            Hurt?.Invoke(amount);
            if (health <= 0) Destroy(gameObject);
        }

        [Command, WithOwnership] void Heal(int amount) { health += amount; }
        [View] void Show() { model.localScale = Vector3.one * health; }
    }
}
`;

// A plain file as games have them: a component that polls, loops, asks LINQ and turns objects on, a class of numbers,
// and settings. One in ten reads a simulated class.
const plain = i => {
    const unit = i % opts.simulated;
    const reads = i % 10 !== 0 ? "" : `
        public Game.Units.Unit${unit} watched;
        void LateUpdate()
        {
            if (watched == null) return;
            total = watched.health + watched.slots.Count;
            foreach (var slot in watched.slots) total += slot.count;
        }
`;
    return `using System;
using System.Collections.Generic;
using System.Linq;
using UnityEngine;

namespace Game.Feature${i % 25}
{
    [Serializable]
    public class Entry${i} { public string name; public int amount; public float weight; public Entry${i} next; }

    public class Panel${i} : MonoBehaviour
    {
        [SerializeField] List<Entry${i}> entries = new List<Entry${i}>();
        [SerializeField] GameObject root;
        readonly Dictionary<string, Entry${i}> byName = new Dictionary<string, Entry${i}>();
        public event Action<Entry${i}> Changed;
        public static Panel${i} Instance;
        int total; float time, speed = 2f, health; bool open;
        public int Total => total;
        public Entry${i} First { get { return entries.Count > 0 ? entries[0] : null; } }

        void Awake() { Instance = this; foreach (var entry in entries) byName[entry.name] = entry; }

        void Update()
        {
            time += Time.deltaTime * speed;
            if (time > 1f) { time -= 1f; Refresh(); }
            if (gameObject.tag == "Panel" && open) root.SetActive(false);
        }
${reads}
        void Refresh()
        {
            total = 0;
            for (int k = 0; k < entries.Count; k++)
            {
                var entry = entries[k];
                entry.weight = Mathf.Max(entry.weight - 0.1f * k, 0f);
                total += entry.amount * (k + 1);
                health += entry.weight;
                if (entry.amount > ${i % 13}) Changed?.Invoke(entry);
            }
            var top = entries.Where(e => e.amount > total / 2).OrderBy(e => e.weight).Select(e => e.name).ToList();
            foreach (var name in top) if (byName.TryGetValue(name, out var found)) { found.amount++; Mark(found, total); }
        }

        void Mark(Entry${i} entry, int by) { entry.amount += by; for (var at = entry; at != null; at = at.next) at.weight *= 0.5f; }
        public Entry${i} Find(string name) => entries.Find(e => e.name == name);
    }

    public static class Numbers${i}
    {
        public static int Mix(int seed)
        {
            int state = seed ^ ${i};
            for (int k = 0; k < 16; k++) { state = state * 31 + k; if ((state & 1) == 0) state ^= state >> 3; else state += k << 2; }
            return state;
        }

        public static float Curve(float t, float[] keys)
        {
            float sum = 0f;
            for (int k = 0; k + 1 < keys.Length; k++) sum += Mathf.Lerp(keys[k], keys[k + 1], t) * (k % 2 == 0 ? 1f : -1f);
            return sum;
        }
    }
}
`;
};

// ---- The compile ----

// One compile in a folder of its own, by the name it is reported by: how long it took, and what it wrote. `server` is the
// name of the compiler server that does it, started by the first compile that names it; without one a new compiler does
function compile(work, name, options, analyzer, server) {
    const project = join(work, name), gen = join(project, "gen"), purr = join(project, "Library/Purr/csharp");
    rmSync(project, { recursive: true, force: true });
    mkdirSync(gen, { recursive: true });
    mkdirSync(purr, { recursive: true });
    // Unity's file, which names the project's folder, and where the Purr goes (GameCode)
    const file = join(project, "Game.UnityAdditionalFile.txt");
    writeFileSync(file, `${work}\npurr-output:${purr}\n`);
    const rsp = join(project, "Game.rsp");
    writeFileSync(rsp, [...options, `-out:"${join(project, "Game.dll")}"`,
        ...(analyzer ? [`-analyzer:"${analyzer}"`, `-additionalfile:"${file}"`, `-generatedfilesout:"${gen}"`, "-define:UNITY_EDITOR"] : [])].join("\n") + "\n");
    const { seconds } = run(dotnet, ["exec", csc, "-noconfig", ...(server ? [`-shared:${server}`, "-keepalive:600"] : []), `@${rsp}`], work,
        { ...process.env, DOTNET_HOST_PATH: dotnet, PURR_LOWERED: join(work, "lowered") });
    const wrote = new Map();
    for (const dir of [gen, purr])
        for (const entry of readdirSync(dir, { recursive: true, withFileTypes: true }))
            // (Lowering.g.cs has the DLL's own id in it, which is another for another build, and so has the key of what it lowered)
            if (entry.isFile() && !/(Lowering|Lowered)\.g\.cs$|\.key$/.test(entry.name)) {
                const path = join(entry.parentPath ?? entry.path, entry.name);
                wrote.set(basename(dir) + "/" + relative(dir, path).replaceAll("\\", "/"), readFileSync(path));
            }
    return { seconds, wrote };
}

const work = opts.keep ?? mkdtempSync(join(tmpdir(), "purr-bench-analyzer-"));
mkdirSync(work, { recursive: true });
const sdk = run("dotnet", ["--list-sdks"]).out.trim().split(/\r?\n/).pop().match(/^(\S+) \[(.+)\]$/);
const csc = join(sdk[2], sdk[1], "Roslyn/bincore/csc.dll"), dotnet = join(dirname(sdk[2]), process.platform === "win32" ? "dotnet.exe" : "dotnet");
try {
    // What game C# compiles against without Unity: the package's API and Unity's stand-ins, as the front end's tests do
    const cli = join(work, "cli");
    run("dotnet", ["build", join(repo, "compiler/csharp/Cli"), "-c", "Release", "-o", cli, "-nologo", "-v", "quiet"]);
    const packs = join(dirname(sdk[2]), "packs/Microsoft.NETCore.App.Ref");
    const pack = readdirSync(packs).sort((a, b) => a.localeCompare(b, "en", { numeric: true })).pop();
    const refs = join(packs, pack, "ref", `net${pack.split(".").slice(0, 2).join(".")}`);
    const references = [...readdirSync(refs).filter(f => f.endsWith(".dll")).map(f => join(refs, f)),
        ...["PurrNet.Cheetah.Api.dll", "UnityEngine.CoreModule.dll", "Unity.Mathematics.dll", "PurrNet.Runtime.dll"].map(f => join(cli, f))];
    const sources = [];
    const write = (folder, name, text) => {
        mkdirSync(join(work, "Assets", folder), { recursive: true });
        sources.push(join(work, "Assets", folder, name + ".cs"));
        writeFileSync(sources.at(-1), text);
    };
    write("Units", "Scene", "public struct Main : PurrNet.Cheetah.IScene { }\n");
    for (let i = 0; i < opts.simulated; i++) write("Units", `Unit${i}`, simulated(i));
    for (let i = 0; i < opts.plain; i++) write(`Feature${i % 25}`, `Panel${i}`, plain(i));
    const options = ["-target:library", "-langversion:preview", "-nologo", "-deterministic", "-nowarn:0067,0169,0414,0649",
        ...references.map(r => `-r:"${r}"`), ...sources.map(s => `"${s}"`)];

    const variants = [{ name: "no analyzer" }, { name: "analyzer", dll: opts.analyzer }, ...(opts.against ? [{ name: "against", dll: opts.against }] : [])];
    for (let round = 0; round < opts.rounds; round++)
        for (const variant of variants) {
            const { seconds, wrote } = compile(work, variant.name.replace(" ", "-"), options, variant.dll);
            variant.best = Math.min(variant.best ?? Infinity, seconds);
            variant.wrote = wrote;
        }
    const [none, first, second] = variants;
    const report = (what, time) => {
        console.log(what);
        for (const variant of variants)
            console.log(`  ${variant.name}: ${variant[time].toFixed(1)} s${variant.dll ? `, which adds ${(variant[time] - none[time]).toFixed(1)} s` : ""}`);
    };
    for (const { dll, wrote } of variants)
        if (dll && ![...wrote].some(([path, text]) => path.endsWith(".purr") && text.length > 0))
            throw new Error(`${dll} wrote no Purr: the generated game isn't lowered, so there is nothing to time`);
    report(`${opts.plain} plain files and ${opts.simulated} simulated classes, the least of ${opts.rounds} first compile${opts.rounds === 1 ? "" : "s"} each:`, "best");

    // Saves, each variant's on a server of its own: a server keeps the analyzer it loaded, and the code it warmed up
    const server = variant => `purr-bench-${process.pid}-${variants.indexOf(variant)}`, saved = sources.at(-1), text = readFileSync(saved, "utf8");
    try {
        for (let save = 0; save <= opts.saves; save++) {
            writeFileSync(saved, text.replace("int state = seed", `int saved = ${save}, state = saved + seed`));
            for (const variant of variants) {
                const { seconds, wrote } = compile(work, variant.name.replace(" ", "-"), options, variant.dll, server(variant));
                if (save > 0) variant.save = Math.min(variant.save ?? Infinity, seconds); // (the first starts the server)
                variant.wrote = wrote;
            }
        }
    } finally {
        for (const variant of variants)
            run(dotnet, ["exec", join(dirname(csc), "VBCSCompiler.dll"), "-shutdown", `-pipename:${server(variant)}`], work);
    }
    report(`a line of a plain file changed, the least of ${opts.saves} save${opts.saves === 1 ? "" : "s"} each:`, "save");
    if (second) {
        const differ = [...new Set([...first.wrote.keys(), ...second.wrote.keys()])].filter(path => !first.wrote.get(path)?.equals(second.wrote.get(path) ?? Buffer.alloc(0)));
        console.log(differ.length === 0 ? `  both wrote the same ${first.wrote.size} files` : `  the two wrote these differently: ${differ.join(", ")}`);
        process.exitCode = differ.length === 0 ? 0 : 1;
    }
} finally {
    if (!opts.keep) rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
