// What the match reads of a constant of the page's can't change on the page (packages/cheetah/src/constants.ts): a `vite build` of a game
// whose page changes some by ways that the build can't find, each of which throws where it does. What the match doesn't read stays the page's.
//
//   node web/tests/locks.mjs --purr <an installed purr with the web platform>
import assert from "node:assert/strict";
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { build } from "vite";
import purr from "../packages/vite/dist/index.js";

const cli = resolve(process.argv[process.argv.indexOf("--purr") + 1]), tests = fileURLToPath(new URL(".", import.meta.url));
process.env.PURR_HIDDEN = "1";
mkdirSync(join(tests, ".out"), { recursive: true });
const root = mkdtempSync(join(tests, ".out/locks-"));

const FILES = {
    // A library that writes in what it's given
    "node_modules/tweens/package.json": `{ "name": "tweens", "version": "1.0.0", "type": "module", "main": "index.js", "types": "index.d.ts" }`,
    "node_modules/tweens/index.d.ts": `export function to(target: object, values: object): void;
export function each<T>(of: T, use: (one: T) => void): void;`,
    "node_modules/tweens/index.js": `export function to(target, values) { for (const name of Object.keys(values)) target[name] = values[name]; }
export function each(of, use) { use(of); }`,

    "src/constants.ts": `export interface Wave { hp: number; gaps: number[]; seen: boolean }
export class Renderer { frames = 0; size = { w: 1, h: 1 }; draw() { return ++this.frames; } }
export const RULES = { lives: 3, speed: 4 };
export const DEEP = { row: { list: [1, 2] } };
export const WAVES: Wave[] = [{ hp: 3, gaps: [1], seen: false }, { hp: 4, gaps: [2], seen: false }];
export interface Spot { hp: number; at: number[] }
export const WHOLE: Spot[] = [{ hp: 3, at: [1] }];
export const SOLID = new Set([1, 2]);
export const SPEEDS: Record<string, number> = { rat: 3, orc: 1 };
export const SIZE = [4, 6];
export class Limits { static readonly GAPS = [1, 2]; static readonly MOST = 4; static drawn = 0; }
export const { ship: SHIP } = { ship: { size: 20, name: "a" } };
export default { tick: 3, theme: "dark" };
export const ALONE = [111222333, 444555666];

export const SETTINGS = { speed: 4, volume: 1 };
export const COLORS = { lives: 3, tint: ["red"] };
export const CONFIG = { speed: 4, renderer: new Renderer(), ship: { size: 20, skin: "red" } };
`,
    "src/match.ts": `import { Events, on, Simulated, simulate, View, view, type i32 } from "@purrnet/cheetah";
import RATE, { ALONE, COLORS, CONFIG, DEEP, Limits, RULES, SETTINGS, SHIP, SIZE, SOLID, SPEEDS, WAVES, WHOLE } from "./constants";
export class Ball extends Simulated {
    n = RULES.lives; at: i32 = 0; key = "rat";
    @on(Events.Started) static start() { Ball.spawn(); }
    @simulate tick() {
        this.n += RULES.speed + DEEP.row.list[this.at]! + WAVES[this.at]!.hp + SPEEDS[this.key]! + SHIP.size + RATE.tick + ALONE[this.at]!;
        for (const wave of WHOLE) this.n += wave.hp;
        if (SOLID.has(this.at) && this.at < SIZE.length) this.n += Limits.GAPS[this.at]! + Limits.MOST;
        this.n += SETTINGS.speed + COLORS.lives + CONFIG.speed + CONFIG.ship.size;
        View(() => { SETTINGS.volume = 0; });
    }
    @view show() { CONFIG.renderer.draw(); }
}
`,
    "src/page.ts": `import { each, to } from "tweens";
import RATE, { COLORS, CONFIG, DEEP, Limits, RULES, SETTINGS, SHIP, SIZE, SOLID, SPEEDS, WAVES, WHOLE } from "./constants";
export { COLORS, CONFIG, RULES, SETTINGS };
export { Ball } from "./match";
/** Each way that the build doesn't find. */
export const CHANGES: Record<string, () => unknown> = {
    library: () => to(RULES, { speed: 9 }),
    awaited: async () => { (await Promise.resolve(RULES)).lives = 9; },
    proxy: () => { new Proxy(RULES, {}).lives = 9; },
    lambda: () => each(DEEP.row, row => { row.list = []; }),
    list: () => each(DEEP.row.list, list => { list.push(3); }),
    place: () => each(WAVES, waves => { waves[0] = waves[1]!; }),
    field: () => each(WAVES[1]!, wave => { wave.hp = 1; }),
    whole: () => each(WHOLE[0]!, one => { one.at[0] = 1; }),
    set: () => each(SOLID, set => { set.add(4); }),
    key: () => to(SPEEDS, { elf: 3 }),
    length: () => each(SIZE, size => { size.pop(); }),
    static: () => to(Limits, { MOST: 5 }),
    staticList: () => each(Limits.GAPS, gaps => { gaps.length = 0; }),
    taken: () => to(SHIP, { size: 4 }),
    default: () => to(RATE, { tick: 9 }),
};
/** ...and what the match doesn't read, which the page may. */
export function own(): unknown[] {
    SETTINGS.volume = Number("2");
    to(SETTINGS, { volume: SETTINGS.volume + 1 });
    COLORS.tint.push("blue");
    each(WAVES[0]!, wave => { wave.seen = true; wave.gaps.push(4); });
    each(SIZE, size => { size[0] = 5; });
    to(Limits, { drawn: 7 });
    to(RATE, { theme: "light" });
    CONFIG.renderer.size.w = 640;
    CONFIG.renderer.draw();
    // As Vue and Valtio do: what's in it comes wrapped too
    const wrapped: typeof CONFIG = new Proxy(CONFIG, { get: (of, key) => { const has = Reflect.get(of, key); return typeof has === "object" ? new Proxy(has as object, {}) : has; } });
    each(wrapped, config => { config.ship.skin = "blue"; });
    return [SETTINGS.volume, COLORS.tint.length, WAVES[0]!.seen, WAVES[0]!.gaps.length, SIZE[0], Limits.drawn, RATE.theme, CONFIG.renderer.frames, CONFIG.renderer.size.w, CONFIG.ship.skin, wrapped.ship.size];
}
`,
};

try {
    for (const [name, text] of Object.entries(FILES)) {
        mkdirSync(dirname(join(root, name)), { recursive: true });
        writeFileSync(join(root, name), text);
    }
    copyFileSync(join(tests, "lower/arena/tsconfig.json"), join(root, "tsconfig.json"));
    await build({
        root, configFile: false, logLevel: "warn", plugins: [purr({ title: "Locks", purr: cli, mode: "debug" })],
        build: { minify: false, rollupOptions: { input: join(root, "src/page.ts"), preserveEntrySignatures: "strict", output: { entryFileNames: "page.js" } } },
    });
    const page = await import(pathToFileURL(join(root, "dist/page.js")).href);
    for (const [name, change] of Object.entries(page.CHANGES)) {
        const said = name === "set" ? /^PWB0015: SOLID can't change: the match reads it\. Make it a static field of a simulated class\.$/ : /read.only|not extensible|'set' on proxy/;
        await assert.rejects(async () => change(), { message: said }, name);
    }
    assert.deepEqual(page.RULES, { lives: 3, speed: 4 });
    assert.deepEqual(page.own(), [3, 2, true, 2, 5, 7, "light", 1, 640, "blue", 20]);
    assert.ok(!readFileSync(join(root, "dist/page.js"), "utf8").includes("111222333"), "a constant that only the match reads is no part of the page");
    console.log("locks: OK");
} finally {
    rmSync(root, { recursive: true, force: true });
}
