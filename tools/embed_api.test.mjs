// tools/embed_api.mjs: a header's calls read, a new one passed on in every engine, and the tree's own parts current.
//   node --test tools/embed_api.test.mjs
import assert from "node:assert/strict";
import { readFileSync, readdirSync } from "node:fs";
import { join } from "node:path";
import { test } from "node:test";
import { godotPage, pageHost, pageProgram, unityPage } from "../cmake/page_host.mjs";
import { parse, written } from "./embed_api.mjs";
import { check } from "./keys.mjs";

const root = join(import.meta.dirname, "..");
const read = (file) => readFileSync(join(root, file), "utf8");
const HEADER = "platform/include/purr/embed.h";

test("every engine's part is the header's", () => {
    for (const [file, text] of written()) {
        assert(read(file).replaceAll("\r\n", "\n") === text, `${file} isn't what ${HEADER} says. Run node tools/embed_api.mjs, and look at what it changed.`);
    }
});

// A frame may run on the simulation's own thread (purr_embed_frame_begin): a call that takes the match waits for it, by
// `here` or `work_live`, unless it is safe without
test("every call waits for a frame on the simulation's own thread, or says why it needn't", () => {
    const SAFE = {
        frame_ready: "it is what says so", log_next: "the log has its own lock", problems: "reads the log",
        console: "takes the schema first, which waits", workers_frame: "of a workers' match alone, which has no frames",
    };
    const code = ["platform/src/embed.c", "platform/src/embed_session.inc", "platform/src/embed_packets.inc"].map(read).join("\n").replaceAll("\r\n", "\n");
    let found = 0;
    for (const [, name] of read(HEADER).matchAll(/^[\w* ]+?\**purr_embed_(\w+)\((?:const )?purr_embed \*e\b/gm)) {
        const body = new RegExp(`^[\\w* ]+?\\**purr_embed_${name}\\([^;{]*\\)\\n\\{(.*?)^\\}`, "ms").exec(code)?.[1];
        const waits = body !== undefined && /\b(here|work_live)\(e\)/.test(body);
        assert(waits !== name in SAFE, waits ? `purr_embed_${name} waits: take it off SAFE` : `purr_embed_${name} doesn't wait for a frame on its own thread: ask \`here(e)\` first`);
        found++;
    }
    assert(found > 80, `${found} calls were found: ${HEADER}'s lines aren't as this test reads them`);
});

// A C# file's lines that are compiled with `symbols` defined
function compiled(text, symbols) {
    const defined = new Set(symbols), open = [], lines = [];
    const holds = (condition) => Function(`return ${condition.replace(/\/\/.*/, "").replace(/\w+/g, (word) => (word === "true" ? true : defined.has(word)))}`)();
    for (const line of text.replaceAll("\r\n", "\n").split("\n")) {
        const [, word, rest] = /^\s*#\s*(if|elif|else|endif|define)\b(.*)/.exec(line) ?? [];
        const on = open.every((o) => o.on);
        if (word === "if") open.push({ on: holds(rest), was: false });
        else if (word === "elif" || word === "else") {
            const last = open.at(-1);
            last.was ||= last.on;
            last.on = !last.was && (word === "else" || holds(rest));
        } else if (word === "endif") open.pop();
        else if (word === "define" && on) defined.add(rest.trim());
        else if (on) lines.push(line);
    }
    return lines.join("\n");
}

test("a page's half of Unity's library has each call the package makes, as the other half has it", () => {
    const RUNTIME = "unity/dev.purrnet.cheetah/Runtime", LIBRARY = [`${RUNTIME}/PurrLibrary.cs`, `${RUNTIME}/PurrLibrary.g.cs`];
    const calls = (symbols) => new Map([...LIBRARY.map((file) => compiled(read(file), symbols)).join("\n")
        .matchAll(/^ {8}(?:public|internal) (?!static|const)[\w*]+ (\w+)\((.*?)\)(?: =>|$| \{)/gm)].map(([, name, args]) => [name, args]));
    const sources = readdirSync(join(root, RUNTIME), { recursive: true }).filter((file) => file.endsWith(".cs")).map((file) => `${RUNTIME}/${file.replaceAll("\\", "/")}`);
    for (const symbols of [["UNITY_WEBGL"], ["UNITY_WEBGL", "DEVELOPMENT_BUILD"]]) {
        const page = calls(symbols), native = calls(symbols.slice(1));
        assert(page.size > 60 && native.size > 60, `${page.size} and ${native.size} calls were found in PurrLibrary.cs: its lines aren't as this test reads them`);
        for (const [name, args] of page) if (native.has(name)) assert.equal(args, native.get(name), `PurrLibrary.${name} takes one thing in a page and another elsewhere`);
        for (const file of sources) {
            for (const [, name] of compiled(read(file), symbols).matchAll(/\blibrary\.([A-Z]\w*)\(/g)) {
                assert(page.has(name), `${file} calls library.${name} in a WebGL player, whose half of PurrLibrary.cs (UNITY_WEBGL) hasn't it: write it there`);
            }
        }
    }
    const linked = read(`${RUNTIME}/Plugins/WebGL/Purr.jslib`);
    for (const file of sources) {
        for (const [, name] of compiled(read(file), ["UNITY_WEBGL"]).matchAll(/static extern [\w*]+ (PurrWeb\w+)\(/g)) {
            assert(new RegExp(`^ {4}${name}: function`, "m").test(linked), `${file} links ${name}, which Purr.jslib hasn't`);
        }
    }
});

test("a call of plain values added to the header is passed on in every engine", () => {
    const files = written((file) => (file === HEADER ? `${read(file)}\nbool purr_embed_softly(purr_embed *e, float how, uint32_t times, bool on);\n` : read(file)));
    for (const [file, wants] of Object.entries({
        "platform/include/purr/embed_load.h": ["X(softly)"],
        "compiler/cli/build.c": ['"purr_embed_softly",', "int purr_page_softly(float how, uint32_t times, int on) { return purr_embed_softly(page_embed, how, times, on != 0); }"],
        "web/packages/cheetah/src/page.ts": ["softly: [how: number, times: number, on: number];"],
        "unity/dev.purrnet.cheetah/Runtime/PurrLibrary.g.cs": ["public byte Softly(IntPtr embed, float how, uint times, byte on) => purr_embed_softly(embed, how, times, on);",
            "(byte)PurrWebSoftly(how, times, on);", 'Find("purr_embed_softly", ref lacks)', "static extern byte purr_embed_softly(IntPtr embed, float how, uint times, byte on);"],
        "unity/dev.purrnet.cheetah/Runtime/Plugins/WebGL/Purr.jslib": ["return PurrWeb.host().ask('softly', how, times, on) || 0;"],
        "godot/extension/purr_godot.c": ["times >= 0 && times <= UINT32_MAX && process.api.softly(self->embed, (float)variant_float(args[0]), (uint32_t)times, variant_bool(args[2]))",
            '{"softly", m_softly, T(BOOL), 3, {T(FLOAT), T(INT), T(BOOL)}, {"how", "times", "on"}},'],
        "godot/addons/purr/runtime/purr_web_simulation.gd": ["func softly(how: float, times: int, on: bool) -> bool:",
            'return _ask("softly", _number(how) + "," + str(times) + "," + str(int(on))) == 1'],
        "unreal/native/purr_unreal.h": ["bool (*softly)(purr_unreal_match *match, float how, uint32_t times, bool on);"],
        "unreal/native/purr_unreal.c": ["return process.api.softly(m->embed, how, times, on);", ".softly = call_softly,"],
    })) for (const want of wants) assert(files.get(file).includes(want), `${file} has no \`${want}\``);
});

test("a key, a button or an order of the header's that the engines' tables haven't is said", () => {
    const devices = read("engine/include/purr/devices.h");
    check(devices);
    assert.throws(() => check(devices.replace("X(space)", "X(space) X(globe)")), /key 37 is globe, and tools\/keys.mjs's is enter: give its table a row for each, in the header's order/);
    assert.throws(() => check(devices.replace("X(a) X(b)", "X(b) X(a)")), /key 0 is b, and tools\/keys.mjs's is a/);
    assert.throws(() => check(devices.replace("X(forward)", "")), /mouse button 4 is nothing, and tools\/keys.mjs's is forward/);
});

test("a type or a declaration it can't read is said", () => {
    const abi = "#define PURR_EMBED_ABI 1\n";
    assert.throws(() => parse("uint32_t purr_embed_abi(void);\n"), /no PURR_EMBED_ABI/);
    assert.throws(() => parse(`${abi}  uint32_t purr_embed_abi(void);\n`), /1 functions, but only 0 could be read/);
    assert.throws(() => written((file) => (file === HEADER ? `${read(file)}\nvoid purr_embed_odd(purr_embed *e, const purr_odd *odd);\n` : read(file))), /purr_embed_odd: no C# type/);
});

test("a field, a struct and an enum added to the header are in every language that reads them", () => {
    const added = read(HEADER).replaceAll("\r\n", "\n")
        .replace("\n} purr_embed_network;", "\n    uint32_t warmth; // How warm it is\n} purr_embed_network;").replace("== 20 + PURR_MESSAGE_BYTES", "== 24 + PURR_MESSAGE_BYTES")
        + `
typedef struct purr_embed_lamp {
    uint32_t state; // purr_embed_lamp_state
    bool on;
    float glow[3];
} purr_embed_lamp;

typedef enum purr_embed_lamp_state {
    PURR_LAMP_OFF, // It is dark
    PURR_LAMP_ON = 4,
} purr_embed_lamp_state;
`;
    const files = written((file) => (file === HEADER ? added : read(file)));
    for (const [file, wants] of Object.entries({
        "platform/web/purr.js": ["network: 280, lamp: 20 };"],
        "web/packages/cheetah/src/embed.g.ts": ["warmth: 276,", "state: 0, on: 4, glow: 8,", "export const LAMP_SIZE = 20;", "export const LAMP_ROOM = { glow: 3 } as const;", "Off: 0, On: 4,"],
        "unity/dev.purrnet.cheetah/Runtime/PurrNative.g.cs": ["public uint warmth; // How warm it is", "unsafe partial struct PurrEmbedLamp\n", "public uint state; // PurrEmbedLampState",
            "public fixed float glow[3];", "internal enum PurrEmbedLampState : uint\n    {\n        Off = 0, // It is dark\n        On = 4,\n    }"],
        "godot/addons/purr/runtime/purr_web_simulation.gd": ["\tconst WARMTH := 276", "class _LampAt: # purr_embed_lamp\n\tconst SIZE := 20\n\tconst STATE := 0\n\tconst ON := 4\n\tconst GLOW := 8\n"],
    })) for (const want of wants) assert(files.get(file).includes(want), `${file} has no \`${want}\``);
});

test("a struct laid out otherwise than the compiler lays it is said", () => {
    const wrong = read(HEADER).replaceAll("\r\n", "\n").replace("\n} purr_embed_network;", "\n    uint32_t warmth;\n} purr_embed_network;");
    assert.throws(() => written((file) => (file === HEADER ? wrong : read(file))), /purr_embed_network is 276 bytes to the compiler, and 280 as tools\/embed_layout\.mjs lays it out/);
});

// Purr's program of a page, not there until `begin`: what it was called with
function program() {
    const calls = [], said = (name) => (...values) => { calls.push([name, ...values]); };
    let there = false;
    return { calls, begin: () => { there = true; }, page: { start() {}, host: pageHost(pageProgram({
        purr_page_ready: () => (there ? 1 : 0), purr_page_pause: (on) => (calls.push(["pause", on]), 1),
        purr_page_travel_keep: said("travel_keep"), purr_page_network_self: said("network_self"),
    })) } };
}

test("Unity's page gives a setting said before its program was there with the first frame", () => {
    const { calls, begin, page } = program();
    const { library } = unityPage({ Purr: page });
    library.PurrWebTravelKeep(3);
    library.PurrWebTravelKeep(5);
    library.PurrWebNetworkSelf(7);
    assert.equal(library.PurrWebPause(1), 0);
    library.PurrWebFrame(0, 0, 4, 1, 1);
    assert.deepEqual(calls, []);
    begin();
    library.PurrWebFrame(0, 0, 4, 1, 1);
    library.PurrWebFrame(0, 0, 4, 1, 1);
    assert.deepEqual(calls, [["travel_keep", 5], ["network_self", 7]]);
    assert.equal(library.PurrWebPause(1), 1);
});

test("Godot's page gives a setting said before its program was there with the first frame", () => {
    const { calls, begin, page } = program();
    const gdscript = godotPage({ Purr: page }); // The lines _keep, _ask and frame of purr_web_simulation.gd eval
    gdscript("window.Purr.host.keep('travel_keep',3)");
    gdscript("window.Purr.host.keep('travel_keep',5)");
    assert.equal(gdscript("window.Purr.host.ask('pause',1)"), null);
    gdscript("window.Purr.host.frame(0,1,1,window.__purrGodot.bytes('AAAA'))");
    assert.deepEqual(calls, []);
    begin();
    for (let i = 0; i < 2; i++) assert.equal(gdscript("window.Purr.host.frame(0,1,1,window.__purrGodot.bytes('AAAA'))"), true);
    assert.deepEqual(calls, [["travel_keep", 5]]);
    assert.equal(gdscript("window.Purr.host.ask('pause',1)"), 1);
});
