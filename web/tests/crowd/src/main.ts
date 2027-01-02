// The page web/tests/page_bench.mjs opens, once a scene: it plays the scene's frames as fast as they run, each a frame's
// time after the last by the program's clock, and says what each part of a frame took. `by=hand` plays the same scene
// with no framework: the same meshes, moved from arrays by a loop written for them.
//
//   ?scene=S2 &entities=10000 &frames=240 &warmup=120 &threads=0 &by=hand &draw=1 &heap=1 &instances=1 &renderer=babylon
import { Caller, Director, Guest, Member, seen, Watched } from "./crowd.js";
import type { Thing } from "./stage.js";

const asked = new URLSearchParams(location.search);
const number = (name: string, fallback: number) => Number(asked.get(name) ?? fallback);
const scenario = asked.get("scene") ?? "S1";
const COUNT = number("entities", scenario === "S6" ? 1000 : 10000);
const FRAMES = number("frames", 240);
const WARMUP = number("warmup", 120);
const STEP = 1000 / number("rate", 120);
const byHand = asked.get("by") === "hand";
const draws = asked.get("draw") === "1";
const heap = asked.get("heap") === "1";
const instanced = asked.get("instances") === "1"; // sim.instances, and not a Mesh each
const babylon = asked.get("renderer") === "babylon"; // And not Three.js

// The program and the page's packages ask performance.now(): the bench's clock, which only a frame moves
const now = performance.now.bind(performance);
let clock = 1000;
performance.now = () => clock;
// A page that isn't cross-origin isolated has no shared memory, and coarser timers: this one keeps the timers
if (asked.get("threads") === "0") delete (globalThis as { SharedArrayBuffer?: unknown }).SharedArrayBuffer;

/** What each part of a frame took, in microseconds, a row a frame. */
const PARTS = ["frame", "program", "read", "heard", "show", "page", "matrices", "draw"] as const;
type Part = (typeof PARTS)[number];
const spent = Object.fromEntries(PARTS.map(p => [p, 0])) as Record<Part, number>;

const channel = new MessageChannel();
let turn: () => void = () => {};
channel.port1.onmessage = () => turn();
/** Lets the browser at its own work between two frames, as a page's loop does. */
const breathe = () => new Promise<void>(done => { turn = done; channel.port2.postMessage(0); });
const memory = () => (performance as unknown as { memory?: { usedJSHeapSize: number } }).memory?.usedJSHeapSize ?? 0;
const collect = () => (globalThis as { gc?: () => void }).gc?.();

const canvas = document.createElement("canvas");
canvas.width = 1280;
canvas.height = 720;
canvas.style.cssText = "width:1280px;height:720px";
document.body.append(canvas);
// Imported when it's asked for, so that a page has one renderer in it
const stage = (await (babylon ? import("./babylon.js") : import("./three.js"))).stage(canvas, draws);

interface Played {
    /** Runs a frame: the match's part of it, by itself, and what the page does with it. */
    frame(): void;
    page(): void;
    /** Ticks run so far. */
    tick(): number;
    result(): Record<string, unknown>;
}

const wrap = (of: Record<string, (...args: never[]) => unknown>, name: string, part: Part) => {
    const plain = of[name]!;
    of[name] = function (this: unknown, ...args: never[]) {
        const from = now();
        const returned = plain.apply(this, args);
        spent[part] += now() - from;
        return returned;
    };
};

async function played(): Promise<Played> {
    const began = now();
    const sim = await stage.load();
    const ready = now();
    const inner = sim as unknown as Record<string, unknown>;
    const host = (inner.page as { host: Record<string, () => void> }).host;
    const step = () => {
        clock += STEP;
        sim.frame();
    };
    step();
    const first = now();
    while (sim.status.state !== "connected" || !sim.entities(Director).length) {
        step();
        await breathe();
    }
    const kind = (scenario === "S4" ? Guest : scenario === "S5" ? Watched : scenario === "S6" ? Caller : Member) as new () => Member;
    if (instanced || scenario !== "S7") stage.show(sim, kind, instanced);
    const director = sim.entities(Director)[0]!;
    const every = scenario === "S2" ? 1 : scenario === "S3" ? 100 : scenario === "S4" ? 1 : 0;
    director.fill(scenario === "S4" ? 2 : scenario === "S5" ? 3 : scenario === "S6" ? 4 : 1, COUNT, every); // Of `kind`
    while (sim.entities(kind).length < COUNT) {
        step();
        await breathe();
    }
    // The frame's parts, by the calls it makes
    wrap(host, "frame", "program");
    wrap(inner.packet as Record<string, () => void>, "parse", "read");
    wrap(inner as Record<string, () => void>, "hear", "heard");
    if (inner.placeFrame) wrap(inner as Record<string, () => void>, "placeFrame", "show"); // Before the events are heard
    wrap(inner as Record<string, () => void>, "show", "show");
    let total = 0;
    const packet = inner.packet as { header: { tick: number } | null; view: DataView | null };
    return {
        frame: () => sim.frame(),
        page: () => {
            if (scenario !== "S7") return;
            for (const member of sim.entities(Member)) total += member.health;
        },
        tick: () => packet.header?.tick ?? 0,
        result: () => ({
            total, seen: { ...seen }, entities: sim.entities(kind).length, tick: packet.header?.tick,
            packet: packet.view?.byteLength ?? 0,
            memory: (inner.page as { memory(): WebAssembly.Memory }).memory().buffer.byteLength,
            shared: typeof SharedArrayBuffer !== "undefined" &&
                (inner.page as { memory(): WebAssembly.Memory }).memory().buffer instanceof SharedArrayBuffer,
            start: { load: ready - began, first: first - ready },
        }),
    };
}

/** The scene with no framework: what a page that keeps its crowd in arrays would write. */
function written(): Played {
    const now3 = new Float32Array(COUNT * 3), last3 = new Float32Array(COUNT * 3);
    const now4 = new Float32Array(COUNT * 4), last4 = new Float32Array(COUNT * 4);
    const speed = new Float32Array(COUNT);
    const health = Array.from({ length: COUNT }, () => ({ health: 100 }));
    const meshes: Thing[] = [];
    let tick = 0, lag = 0, heard = 0, looked = 0, total = 0;
    const walkers: number[] = [];
    for (let i = 0; i < COUNT; i++) {
        now3[i * 3] = last3[i * 3] = (i % 100) * 1.5;
        now3[i * 3 + 2] = last3[i * 3 + 2] = Math.floor(i / 100) * 1.5;
        now4[i * 4 + 3] = last4[i * 4 + 3] = 1;
        speed[i] = scenario === "S2" || (scenario === "S3" && i % 100 === 0) ? 2 : 0;
        if (speed[i]) walkers.push(i);
        if (scenario !== "S7") {
            const mesh = stage.add();
            mesh.place(now3[i * 3]!, now3[i * 3 + 1]!, now3[i * 3 + 2]!);
            meshes.push(mesh);
        }
    }
    const half = 1 / 120, s = Math.sin(half), c = Math.cos(half);
    const walk = () => {
        for (const i of walkers) {
            const p = i * 3, q = i * 4;
            last3[p] = now3[p]!; last3[p + 1] = now3[p + 1]!; last3[p + 2] = now3[p + 2]!;
            for (let k = 0; k < 4; k++) last4[q + k] = now4[q + k]!;
            // Turned about y, then a step along its z
            const y = now4[q + 1]!, w = now4[q + 3]!;
            now4[q + 1] = y * c + w * s;
            now4[q + 3] = w * c - y * s;
            const ty = now4[q + 1]!, tw = now4[q + 3]!, by = speed[i]! / 60;
            now3[p] = now3[p]! + 2 * ty * tw * by;
            now3[p + 2] = now3[p + 2]! + (1 - 2 * ty * ty) * by;
        }
    };
    const place = () => {
        const a = lag / (1000 / 60);
        for (const i of walkers) {
            const p = i * 3, q = i * 4, mesh = meshes[i]!;
            mesh.place(last3[p]! + (now3[p]! - last3[p]!) * a, 0, last3[p + 2]! + (now3[p + 2]! - last3[p + 2]!) * a);
            const y = last4[q + 1]! + (now4[q + 1]! - last4[q + 1]!) * a, w = last4[q + 3]! + (now4[q + 3]! - last4[q + 3]!) * a;
            const n = 1 / Math.sqrt(y * y + w * w);
            mesh.turn(0, y * n, 0, w * n);
        }
    };
    /** Each object written each frame, moved or not: what a page that doesn't know which moved does. */
    const placeAll = () => {
        for (let i = 0; i < COUNT; i++) {
            const mesh = meshes[i]!;
            mesh.place(now3[i * 3]!, now3[i * 3 + 1]!, now3[i * 3 + 2]!);
            mesh.turn(now4[i * 4]!, now4[i * 4 + 1]!, now4[i * 4 + 2]!, now4[i * 4 + 3]!);
            mesh.resize(1, 1, 1);
        }
    };
    return {
        frame: () => {
            let from = now();
            lag += STEP;
            while (lag >= 1000 / 60 - 1e-6) {
                lag -= 1000 / 60;
                tick++;
                walk();
                if (scenario === "S6") for (let i = 0; i < COUNT; i++) heard += 1;
            }
            spent.program += now() - from;
            from = now();
            if (asked.get("all") === "1") placeAll();
            else place();
            if (scenario === "S4") { // One goes, one comes
                meshes.shift()!.remove();
                meshes.push(stage.add());
            }
            if (scenario === "S5") for (let i = 0; i < COUNT; i++) { meshes[i]!.show(health[i]!.health > 0); looked++; }
            spent.show += now() - from;
        },
        page: () => {
            if (scenario === "S7") for (let i = 0; i < COUNT; i++) total += health[i]!.health;
        },
        tick: () => tick,
        result: () => ({ total, seen: { looked, heard }, entities: COUNT }),
    };
}

async function run(): Promise<Record<string, unknown>> {
    const game = byHand ? written() : await played();
    const rows: number[][] = [];
    const grew: number[] = [];
    let at = 0;
    for (let i = -WARMUP; i < FRAMES; i++) {
        for (const part of PARTS) spent[part] = 0;
        const tick = game.tick();
        clock += STEP;
        const before = heap ? memory() : 0;
        const from = now();
        game.frame();
        const framed = now();
        game.page();
        const paged = now();
        const after = heap ? memory() : 0;
        const matricesFrom = now();
        stage.matrices();
        const matrices = now();
        stage.draw?.();
        const drawn = now();
        spent.frame = framed - from;
        spent.page = paged - framed;
        spent.matrices = matrices - matricesFrom;
        spent.draw = drawn - matrices;
        if (i >= 0) {
            rows[at++] = [game.tick() - tick, ...PARTS.map(p => Math.round(spent[p] * 1e6) / 1e3)];
            if (after > before) grew.push(after - before);
        }
        if (heap && i % 16 === 0) collect();
        await breathe();
    }
    grew.sort((a, b) => a - b);
    return { scene: scenario, parts: PARTS, rows, heap: heap ? grew[grew.length >> 1] ?? 0 : null, shown: stage.hash(), ...game.result() };
}

const report = (body: unknown) => fetch("/result", { method: "POST", body: JSON.stringify(body) });
run().then(report, error => report({ error: String(error?.stack ?? error) }));
