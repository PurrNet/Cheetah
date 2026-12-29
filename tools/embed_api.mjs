#!/usr/bin/env node
// Every engine's connection to purr/embed.h, written from the header: what each native
// host finds in the library, what purr keeps in it, Unity's table of it, and, for each call that takes and gives plain
// values alone, the function that passes it on in every engine and on the web. Such a call added to the header is in all
// of them once this has run; what a developer types for it is each engine's own. And how the header's structs, its enums
// and the view packet's numbers lie in memory, for the languages that read them there: C#, GDScript and JavaScript.
//
//   node tools/embed_api.mjs            writes each engine's part
//   node tools/embed_api.mjs --check    says which of them isn't the header's

import { existsSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { HEADERS, layouts } from "./embed_layout.mjs";
import { parts as keys } from "./keys.mjs";

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const HEADER = HEADERS.embed;

// The generated host calls it itself as it's loaded, and no program that loads the host does
const OWN = ["made_by"];
// Not in a build without the development console
const OPTIONAL = ["console"];
// A name that is a word of C's, and what a table's field is called instead
const FIELD = { continue: "go_on" };

// The calls of plain values that an engine doesn't pass on as they are, and why. One that isn't here is passed on in all
const APART = {
    everywhere: {
        abi: "asked as the library is loaded",
        destroy: "ends the match, which each engine does with its own state",
        workers_frame: "a queue's, not a match's",
        view_passes: "said by the schema",
    },
    page: {
        reload_check: "a page loads no library", frame_ready: "a page's frames are its own thread's",
        profile: "a development build's alone has it (page_dev_exports)", profile_clear: "the same",
        consensus_registers: "a dev server's page alone has it, with the rest of its calls (page_share_exports)",
    },
    unity: { authenticates: "says whether it was taken" },
    unityWeb: {
        authenticates: "says whether it was taken",
        reload_check: "a page loads no library", frame_ready: "a page's frames are its own thread's", profile: "the editor's Profiler window reads it",profile_clear: "the same", consensus_registers: "the editor's",
    },
    godot: {
        authenticates: "GDScript says yes or no, the header who", reload_check: "Godot starts a process for each Play",
        view_again: "the extension calls it itself", view_pass: "native views aren't Godot's", tick_rate: "said as a match is opened",
        frame_ready: "it lets go of the packet before",
        network_supply: "its errors name the call", network_peer: "its errors name the call", network_self: "Godot's ids are commands",
    },
    godotWeb: {
        proof_wanted: "asked once the program knows it's checked", profile: "a development build's alone has it", profile_clear: "the same", consensus_registers: "the editor's",
    },
    unreal: {
        authenticates: "the plugin says yes or no, the header who", reload_check: "an editor's match has the newest build",
        view_again: "`frame` calls it itself", frame_ready: "it opens the frame's packet", view_pass: "native views aren't Unreal's", tick_rate: "said as a match is opened",
        background: "Unreal's own pause says it", network_supply: "Unreal's matches are on purr's networks",
        network_peer: "the same", network_self: "the same",
    },
};
// A page's exports in Godot go through the same runner as the extension's
Object.assign(APART.godotWeb, { ...APART.godot, ...APART.godotWeb });

// What an engine calls one, where that isn't the header's name
const NAMES = {
    godot: { step: "step_tick", show: "show_tick", continue: "continue_from_here" },
    unreal: { travel_keep: "keep" },
};

// Unity's: those it never calls, and those its editor alone does
const UNITY_NEVER = ["view_more", "view_passes", "carry", "carried", "input_kept", "input_again", "work_again"];
const UNITY_EDITOR = /^(consensus_(registers|unregistered|registered|refusal)|edits_(next|take))$/;

// ---------------------------------------------------------------------------
// The header

const PLAIN = ["bool", "float", "double", "uint32_t", "int32_t", "uint8_t"];

export function parse(header) {
    const abi = /^#define PURR_EMBED_ABI (\d+)/m.exec(header)?.[1];
    if (!abi) throw new Error(`${HEADER}: no PURR_EMBED_ABI`);
    const text = header.replace(/\/\*[^]*?\*\//g, "").replace(/\/\/.*$/gm, "");
    const functions = [];
    for (const [, type, star, name, inside] of text.matchAll(/^([A-Za-z_][A-Za-z0-9_ ]*?) ?(\*?)purr_embed_([a-z_]+)\(([^;{]*)\);/gm)) {
        const args = inside.trim() === "void" ? [] : inside.split(",").map((one) => {
            const arg = one.replace(/\s+/g, " ").trim();
            const m = /^(.*?)([A-Za-z_]\w*)(\[\d+\])?$/.exec(arg);
            if (!m || !m[1].trim()) throw new Error(`${HEADER}: purr_embed_${name}: can't read \`${arg}\``);
            return { type: m[1].trim() + (m[3] ? " *" : ""), name: m[2] };
        });
        const result = (type.trim() + (star ? " *" : ""));
        const match = /^(const )?purr_embed \*$/.test(args[0]?.type ?? "");
        const values = match ? args.slice(1) : args;
        // A name of its own, where a language takes the function's for it
        for (const a of values) if (a.name === name) a.name = "on";
        const plain = (match || !args.length) && values.every((a) => PLAIN.includes(a.type)) && ["void", ...PLAIN].includes(result) && !star;
        functions.push({ name, result, args, values, match, plain });
    }
    const declared = [...text.matchAll(/\bpurr_embed_[a-z_]+\(/g)].length;
    if (declared !== functions.length) throw new Error(`${HEADER}: ${declared} functions, but only ${functions.length} could be read`);
    return { abi: Number(abi), functions };
}

function plain(functions, ...where) {
    return functions.filter((f) => f.plain && ![APART.everywhere, ...where.map((w) => APART[w])].some((a) => a[f.name]));
}

const named = (engine, f) => NAMES[engine]?.[f.name] ?? f.name;
const pascal = (name) => name.replace(/(^|_)([a-z])/g, (_, __, c) => c.toUpperCase());
const join_ = (lines, indent = "") => lines.map((l) => (l ? indent + l : l)).join("\n");

// `items` with `between`, broken into lines of at most `width`
function wrapped(items, { between = " ", width = 116, end = "" }) {
    const lines = [""];
    for (const item of items) {
        const line = lines[lines.length - 1];
        if (line && line.length + between.length + item.length + end.length > width) lines.push(item);
        else lines[lines.length - 1] = line ? line + between + item : item;
    }
    return lines;
}

// ---------------------------------------------------------------------------
// Each engine's part

const C_VARIANT = { bool: "BOOL", float: "FLOAT", double: "FLOAT", uint32_t: "INT", int32_t: "INT", uint8_t: "INT", void: "NIL" };

const parts = {
    // The X list every native host's table is made of
    list({ functions }) {
        const all = functions.filter((f) => !OWN.includes(f.name) && !OPTIONAL.includes(f.name));
        const rows = wrapped(all.filter((f) => !FIELD[f.name]).map((f) => `X(${f.name})`), { end: " \\" });
        return [
            "#define PURR_EMBED_API(X) \\", ...rows.map((r, i) => `    ${r}${i < rows.length - 1 ? " \\" : ""}`),
            "// ...the ones whose name is a word of C's: X(field, name)",
            `#define PURR_EMBED_API_NAMED(X) ${all.filter((f) => FIELD[f.name]).map((f) => `X(${FIELD[f.name]}, ${f.name})`).join(" ")}`,
            "// ...and the ones a player's build may lack, NULL there",
            `#define PURR_EMBED_API_OPTIONAL(X) ${OPTIONAL.map((n) => `X(${n})`).join(" ")}`,
        ].join("\n");
    },

    // What purr keeps in the library
    exports({ functions }) {
        return join_(wrapped(functions.filter((f) => !OWN.includes(f.name)).map((f) => `"purr_embed_${f.name}",`), { width: 112 }), "    ");
    },

    // What a page's program gives the page, a C string literal each
    page({ functions }) {
        const type = { bool: "int", float: "float", double: "double", uint32_t: "uint32_t", int32_t: "int32_t", uint8_t: "int", void: "void" };
        const pass = { bool: (n) => `${n} != 0`, uint8_t: (n) => `(uint8_t)${n}` };
        return join_(plain(functions, "page").map((f) => {
            const args = f.values.map((a) => `${type[a.type]} ${a.name}`).join(", ") || "void";
            const values = [...(f.match ? ["page_embed"] : []), ...f.values.map((a) => pass[a.type]?.(a.name) ?? a.name)].join(", ");
            return `"PURR_PAGE_EXPORT(purr_page_${f.name}) ${type[f.result]} purr_page_${f.name}(${args}) { ` +
                `${f.result === "void" ? "" : "return "}purr_embed_${f.name}(${values}); }\\n",`;
        }), "    ");
    },

    // ...as @purrnet/cheetah may ask for them, by name
    typescript({ functions }) {
        return join_(plain(functions, "page").map((f) => `${f.name}: [${f.values.map((a) => `${camel(a.name)}: number`).join(", ")}];`), "    ");
    },

    // ...and as Unity's page calls them. What gives nothing back is a setting: kept until the page's program is there
    jslib({ functions }) {
        return plain(functions, "page", "unityWeb").map((f) => {
            const name = `PurrWeb${pascal(f.name)}`, args = f.values.map((a) => a.name).join(", "), call = [`'${f.name}'`, ...f.values.map((a) => a.name)].join(", ");
            return join_([
                `${name}__deps: ['$PurrWeb'],`, `${name}: function (${args}) {`,
                f.result === "void" && f.values.length ? `    PurrWeb.host().keep(${call});`
                    : f.result === "void" ? `    PurrWeb.host().ask(${call});` : `    return PurrWeb.host().ask(${call}) || 0;`, "},",
            ], "    ");
        }).join("\n");
    },

    // Godot's extension: the methods, and their rows of PurrSimulation's
    godotCalls({ functions }) {
        const limits = { uint32_t: ["0", "UINT32_MAX"], int32_t: ["INT32_MIN", "INT32_MAX"], uint8_t: ["0", "UINT8_MAX"] };
        return plain(functions, "godot").filter((f) => f.match).map((f) => {
            const wide = f.values.map((a, i) => ({ ...a, i })).filter((a) => limits[a.type]);
            const reads = { bool: (i) => `variant_bool(args[${i}])`, float: (i) => `(float)variant_float(args[${i}])`, double: (i) => `variant_float(args[${i}])` };
            const read = f.values.map((a, i) => reads[a.type]?.(i) ?? `(${a.type})${a.name}`);
            const when = ["self->embed", ...wide.map((a) => `${a.name} >= ${limits[a.type][0]} && ${a.name} <= ${limits[a.type][1]}`)].join(" && ");
            const call = `process.api.${FIELD[f.name] ?? f.name}(${["self->embed", ...read].join(", ")})`;
            return [
                `static void m_${named("godot", f)}(purr_simulation *self, const void *const *args, void *ret)`, "{",
                ...(f.values.length ? [] : ["    (void)args;"]),
                ...wide.map((a) => `    const int64_t ${a.name} = variant_int(args[${a.i}]);`),
                ...(f.result === "void" ? [`    if (${when}) ${call};`, "    gd.variant_new_nil(ret);"]
                    : f.result === "bool" ? [`    set_bool(ret, ${when} && ${call});`] : [`    set_int(ret, ${when} ? (int64_t)${call} : 0);`]),
                "}",
            ].join("\n");
        }).join("\n\n");
    },
    godotMethods({ functions }) {
        return join_(plain(functions, "godot").filter((f) => f.match).map((f) => {
            const name = named("godot", f), n = f.values.length;
            return `{"${name}", m_${name}, T(${C_VARIANT[f.result]}), ${n}, {${n ? f.values.map((a) => `T(${C_VARIANT[a.type]})`).join(", ") : 0}}, ` +
                `{${n ? f.values.map((a) => `"${a.name}"`).join(", ") : 0}}},`;
        }), "    ");
    },

    // ...and the same methods of a web export's
    godotWeb({ functions }) {
        const type = { bool: "bool", float: "float", double: "float", uint32_t: "int", int32_t: "int", uint8_t: "int", void: "void" };
        const text = { bool: (n) => `str(int(${n}))`, float: (n) => `_number(${n})`, double: (n) => `_number(${n})`, uint32_t: (n) => `str(${n})`, int32_t: (n) => `str(${n})`, uint8_t: (n) => `str(${n})` };
        return plain(functions, "page", "godotWeb").filter((f) => f.match).map((f) => {
            const head = `func ${named("godot", f)}(${f.values.map((a) => `${a.name}: ${type[a.type]}`).join(", ")}) -> ${type[f.result]}:`;
            const values = f.values.length ? `, ${f.values.map((a) => text[a.type](a.name)).join(' + "," + ')}` : "";
            const ask = `_ask("${f.name}"${values})`;
            return `${head}\n\t${f.result === "void" ? (f.values.length ? `_keep("${f.name}"${values})` : ask) : f.result === "bool" ? `return ${ask} == 1` : `return int(${ask})`}`;
        }).join("\n\n\n");
    },
    godotAbi: ({ abi }) => `const EMBED_ABI := ${abi}`,

    // The table Unreal's plugin calls: its fields, the functions and what fills it
    unrealFields({ functions }) {
        return join_(plain(functions, "unreal").filter((f) => f.match).map((f) =>
            `${f.result} (*${unreal(f)})(${["purr_unreal_match *match", ...f.values.map((a) => `${a.type} ${a.name}`)].join(", ")});`), "    ");
    },
    unrealCalls({ functions }) {
        return plain(functions, "unreal").filter((f) => f.match).map((f) => [
            `static ${f.result} call_${f.name}(${["purr_unreal_match *m", ...f.values.map((a) => `const ${a.type} ${a.name}`)].join(", ")})`, "{",
            `    ${f.result === "void" ? "" : "return "}process.api.${FIELD[f.name] ?? f.name}(${["m->embed", ...f.values.map((a) => a.name)].join(", ")});`, "}",
        ].join("\n")).join("\n\n");
    },
    unrealTable({ functions }) {
        return join_(wrapped(plain(functions, "unreal").filter((f) => f.match).map((f) => `.${unreal(f)} = call_${f.name},`), { width: 112 }), "        ");
    },
    // The plugin and its library are one build of both
    unrealVersion: ({ abi }) => `#define PURR_UNREAL_VERSION (PURR_UNREAL_TABLE * 1000u + ${abi}u)`,
};

// ---------------------------------------------------------------------------
// What lies in memory: the header's structs, its enums and the view packet's numbers

// The enums a language of an engine's reads or writes: what the names of C's begin with, what an engine calls it, and
// in C# whether games see it (`shown`) and under which name. `without` are those that are none of an engine's. One of
// embed.h's own that isn't here is in every language too, by its own name, for the package alone.
const ENUMS = {
    purr_session_state: { begins: "PURR_SESSION_", name: "SessionState", csharp: "PurrSessionState", shown: true, words: "SESSION_STATES" },
    purr_session_request_kind: {
        begins: "PURR_REQUEST_", name: "SessionRequest", csharp: "PurrRequest", shown: true,
        without: ["NONE", "COPY", "WATCH", "UNWATCH", "QUIT"], // The program does these itself
    },
    purr_disconnect_reason: { begins: "PURR_DISCONNECT_", name: "DisconnectReason", csharp: "PurrDisconnect", shown: true, words: "DISCONNECT_REASONS" },
    purr_embed_travel_state: { begins: "PURR_TRAVEL_", name: "TravelState", csharp: "PurrTravelState", shown: true, words: "TRAVEL_STATES" },
    PURR_EMBED_NETWORK_: { begins: "PURR_EMBED_NETWORK_", name: "NetworkAsk", csharp: "PurrNetworkAsk", shown: true },
    purr_embed_log_kind: { begins: "PURR_EMBED_LOG_", name: "LogKind", csharp: "PurrLogKind" },
    purr_embed_weight: { begins: "PURR_EMBED_", name: "SaidWeight", csharp: "PurrSaidWeight" },
    purr_embed_words_kind: { begins: "PURR_WORDS_", name: "Words", csharp: "PurrWords" },
    PURR_TRAVEL_CAN_: { begins: "PURR_TRAVEL_CAN_", name: "TravelCan", csharp: "PurrTravelCan" },
    purr_embed_work_state: { begins: "PURR_EMBED_WORK_", name: "WorkState", csharp: "PurrWorkState" },
    purr_embed_who: { begins: "PURR_EMBED_WHO_", name: "Who", csharp: "PurrWho" },
    purr_console_mode: { begins: "PURR_CONSOLE_", name: "ConsoleMode", csharp: "PurrConsoleMode" },
    purr_packet_kind: { begins: "PURR_PACKET_", name: "SectionKind", csharp: "PurrSectionKind", shown: true },
    purr_touch_phase: { begins: "PURR_TOUCH_", name: "TouchPhase", csharp: "PurrTouchPhase" },
};
// The structs' names in C#, where they aren't PurrEmbed<Name>, and what of one isn't as it is in the header. `hidden` is
// the package's own: what games would read of it has no name of the owner's yet
const CSHARP_STRUCTS = {
    purr_embed_desc: { hidden: true }, // Only PurrLibrary makes one
    // PurrInputReader's alone, which has each as held as well: a script (PurrRunner.editInput) holds a key or lets it go
    purr_embed_input: { fields: { keys_pressed: { hidden: true }, mouse_pressed: { hidden: true }, gamepad_pressed: { hidden: true } } },
    purr_embed_profile_totals: { hidden: true }, // PurrRunner's own counters
    purr_embed_travel: {
        name: "PurrTravel", // PurrRunner.travel, which games read
        fields: {
            state: { type: "PurrTravelState" }, checked: { name: "checkedTo" }, why: { name: "whyBytes" }, refused: { name: "refusedBytes" },
            can: { type: "PurrTravelCan", hidden: true },
        },
    },
    purr_embed_status: { fields: { sent_rate: { hidden: true }, received_rate: { hidden: true }, again_rate: { hidden: true }, ahead_ticks: { hidden: true } } },
    purr_embed_said: { hidden: true, fields: { weight: { type: "PurrSaidWeight" }, kind: { type: "PurrLogKind" }, text: { type: "byte*" }, file: { type: "byte*" } } },
    purr_embed_checkpoint: { hidden: true, fields: { lost: { name: "lostBytes" }, said: { name: "saidBytes" } } },
    purr_embed_check: { fields: { proof: { type: "byte*" } } },
    purr_embed_session_event: { hidden: true }, // PurrRunner tells each as C#'s own
};
// An array as long as one of these says so in C# too, by this name
const CSHARP_ROOM = {
    PURR_TEXT_MAX: "public TextMax", PURR_EMBED_TOUCHES: "public TouchMax", PURR_EMBED_TRAVEL_TEXT: "internal TextBytes",
    PURR_MESSAGE_BYTES: "internal TextBytes", PURR_NETWORK_ADDRESS_BYTES: "internal RoomBytes",
    PURR_EMBED_CHECKPOINT_TEXT: "internal TextBytes", PURR_EMBED_CHECKPOINT_LOST: "internal LostBytes",
};
const CSHARP_FIELD = {
    bool: "byte", char: "byte", uint8_t: "byte", int8_t: "sbyte", uint16_t: "ushort", int16_t: "short", int: "int", uint32_t: "uint", int32_t: "int",
    float: "float", double: "double", uint64_t: "ulong", int64_t: "long", size_t: "UIntPtr",
};

// The enums a language has, each { name, csharp, shown, words, header, members: [{ name (without what they all begin with), value, before, after }] }
function enumsOf({ enums }) {
    const all = [...enums.values()].filter((e) => ENUMS[e.name] || e.header === "embed").map((e) => {
        const own = ENUMS[e.name] ?? { begins: common(e.members.map((m) => m.name)), name: pascal(e.name.replace(/^purr_(embed_)?/i, "").toLowerCase()) };
        const { begins, name, csharp = `PurrEmbed${name}`, shown = false, words, without = [] } = own;
        const members = e.members.map((m) => ({ ...m, name: m.name.slice(begins.length) })).filter((m) => !without.includes(m.name));
        return { c: e.name, name, csharp, shown, words, begins, header: HEADERS[e.header], members };
    });
    for (const name of Object.keys(ENUMS)) if (!enums.has(name)) throw new Error(`tools/embed_api.mjs: ENUMS names ${name}, which no header has`);
    return all;
}
function common(names) {
    const first = names[0];
    let n = 0;
    while (names.every((name) => name[n] === first[n]) && n < first.length) n++;
    return first.slice(0, first.lastIndexOf("_", n - 1) + 1);
}
// The structs that are the same bytes everywhere (no pointer in them) and stand by themselves: a field's is in its own
const flat = ({ structs }) => [...structs.values()].filter((s) => !s.pointers && ![...structs.values()].some((o) => o.fields.some((f) => f.inner === s)));
const short = (s) => s.name.replace(/^purr_embed_/, "");
const words = (name) => name.toLowerCase().replaceAll("_", "-");
const isPadding = (f) => /^pad(_|$)/.test(fieldName(f));
const fieldName = (f) => f.name.replace(/^purr_/, "").replace(/_$/, "");
// The packet's numbers that aren't one of its sections' kinds, and the flags in it
const packetNumbers = ({ defines, enums }) => {
    const kinds = new Set(enums.get("purr_packet_kind").members.map((m) => m.name));
    const all = [
        ...[...defines].filter(([name]) => name.startsWith("PURR_PACKET_") && !kinds.has(name)).map(([name, value]) => [name.slice("PURR_PACKET_".length), value]),
        ...enums.get("PURR_VIEW_").members.map((m) => [m.name.slice("PURR_VIEW_".length).replace(/^PACKET_/, ""), m.value]),
    ].filter(([name]) => name !== "LOCAL_ENTITY"); // ENTITY_LOCAL is the same
    return [...new Map(all)]; // A name both headers have is one number
};

// Lines of code with what the header says of each: after the line where that fits, else over it
function said(rows, { indent, mark = "//", names = (text) => text }) {
    return rows.flatMap(({ code, before, after }) => {
        const over = before.map((line) => `${indent}${mark} ${names(line)}`.trimEnd()), line = `${indent}${code}`;
        const beside = after.length === 1 ? `${line} ${mark} ${names(after[0])}` : "";
        if (!after.length || (beside && beside.length <= 140)) return [...over, beside || line];
        return [...over, ...after.map((one) => `${indent}${mark} ${names(one)}`.trimEnd()), line];
    }).join("\n");
}

// C#'s whole file of them
function csharpLayouts(header) {
    const { structs, defines } = header, enums = enumsOf(header);
    const structName = (s) => CSHARP_STRUCTS[s.name]?.name ?? `PurrEmbed${pascal(short(s))}`;
    // What a comment of the header's calls by a name of C's is called here
    const calls = new Map([...enums.map((e) => [e.c, e.csharp]), ...[...structs.values()].map((s) => [s.name, structName(s)]),
        ...enums.flatMap((e) => [[`${e.begins}*`, e.csharp], ...e.members.map((m) => [e.begins + m.name, `${e.csharp}.${pascal(m.name.toLowerCase())}`])])]);
    const names = (text) => text.replace(/\b(?:purr|PURR)_\w+(?:\*|\b)/g, (name) => calls.get(name) ?? name);
    const type = (s, f, own) => {
        if (own?.type) return own.type;
        if (f.star) return "IntPtr";
        const known = CSHARP_FIELD[f.type] ?? (f.inner && structName(f.inner));
        if (!known) throw new Error(`${s.name}.${f.name}: no C# type for \`${f.type}\`. Give it one in tools/embed_api.mjs's CSHARP_FIELD.`);
        return known;
    };
    const struct = (s) => {
        const how = CSHARP_STRUCTS[s.name], rooms = new Map();
        const rows = s.fields.map((f) => {
            const own = how?.fields?.[f.name], name = own?.name ?? camel(fieldName(f));
            const at = CSHARP_WORDS.includes(name) ? `@${name}` : name, access = own?.hidden ? "internal" : "public";
            const said = type(s, f, own);
            // What a comment that names the type alone says is said already
            if (f.dim === undefined) return { is: said, at, line: f.line, code: `${access} ${said} ${at};`, before: f.before, after: f.after.filter((a) => names(a) !== said) };
            const room = CSHARP_ROOM[f.dim];
            if (room) rooms.set(room, f.count);
            const many = room ? room.split(" ")[1] : f.count;
            const code = f.inner ? `${access} fixed byte ${at}[${many} * ${f.size}]; // ${structName(f.inner)} each` : `${access} fixed ${said} ${at}[${many}];`;
            return { code, before: f.before, after: f.after };
        }).reduce((all, row) => { // Those declared on one line are here too, with the one comment it has
            const last = all.at(-1);
            if (last?.is && last.line === row.line && last.is === row.is) Object.assign(last, { code: `${last.code.slice(0, -1)}, ${row.at};`, after: row.after });
            else all.push(row);
            return all;
        }, []);
        return `    // ${s.name}, byte for byte
    [StructLayout(LayoutKind.Sequential)]
    ${how?.hidden ? "internal" : "public"} unsafe partial struct ${structName(s)}
    {
${[...rooms].map(([room, n]) => `        ${room.replace(" ", " const int ")} = ${n};\n`).join("")}${s.pointers ? "" : `        public const int Size = ${s.size};\n`}${rooms.size || !s.pointers ? "\n" : ""}${said(rows, { indent: "        ", names })}
    }`;
    };
    const one = (e) => `    // ${e.c.endsWith("_") ? `${e.c}*` : e.c} (${e.header.replace(/^.*include\//, "")})
    ${e.shown ? "public" : "internal"} enum ${e.csharp} : uint
    {
${said(e.members.map((m) => ({ ...m, code: `${pascal(m.name.toLowerCase())} = ${m.value},` })), { indent: "        ", names })}
    }`;
    return `// Written by tools/embed_api.mjs from ${HEADER} and the headers it names: change those, and run it.
using System;
using System.Runtime.InteropServices;

namespace PurrNet.Cheetah.Unity
{
${[...enums.map(one), ...[...structs.values()].map(struct)].join("\n\n")}

    // The numbers of a view packet's bytes (purr/embed_game.h, purr/embed_view.h)
    internal static class PurrPacketNumbers
    {
${packetNumbers(header).map(([name, value]) => `        public const uint ${pascal(name.toLowerCase())} = ${name === "MAGIC" ? `0x${value.toString(16).toUpperCase()}` : value}${name === "NONE" ? "u" : ""};`).join("\n")}
    }

    // What an event of a packet's was heard as (purr/events.h)
    internal static class PurrHeardAs
    {
        public const uint Predicted = ${defines.get("PURR_HEARD_PREDICTED")};
        public const uint Verified = ${defines.get("PURR_HEARD_VERIFIED")};
        public const uint Again = ${defines.get("PURR_PACKET_EVENT_AGAIN")}; // Beside either (purr_embed_hear_again)
    }
}
`;
}

// @purrnet/cheetah's whole file of them
function typescriptLayouts(header) {
    const upper = (name) => name.replace(/([a-z])([A-Z])/g, "$1_$2").toUpperCase();
    const object = (rows) => wrapped(rows.map(([name, value]) => `${name}: ${value},`), { width: 112 }).map((line) => `    ${line}`).join("\n");
    const structs = flat(header).map((s) => {
        const inner = s.fields.filter((f) => f.inner).map((f) => layout(f.inner, `${s.name}'s ${f.name}`));
        return [...inner, layout(s)].join("\n\n");
    });
    function layout(s, of) {
        const room = s.fields.filter((f) => f.count > 1 && !isPadding(f)).map((f) => [camel(`${fieldName(f)}_most`), f.count]);
        return `/** Where the fields of ${s.name} are, in bytes${of ? `: each of ${of}` : ""}. */
export const ${upper(pascal(short(s)))}_AT = {
${object(s.fields.filter((f) => !isPadding(f)).map((f) => [camel(fieldName(f)), f.offset]))}
} as const;
export const ${upper(pascal(short(s)))}_SIZE = ${s.size};${room.length ? `
/** How many each of its arrays holds. */
export const ${upper(pascal(short(s)))}_ROOM = { ${room.map(([name, n]) => `${name.replace(/Most$/, "")}: ${n}`).join(", ")} } as const;` : ""}`;
    }
    const enums = enumsOf(header).map((e) => (e.words ? `/** ${e.c}, by its number. */
export const ${e.words} = [${e.members.map((m) => `"${words(m.name)}"`).join(", ")}] as const;` : `/** ${e.c.endsWith("_") ? `${e.c}*` : e.c}. */
export const ${e.name} = {
${object(e.members.map((m) => [pascal(m.name.toLowerCase()), m.value]))}
} as const;
export type ${e.name} = (typeof ${e.name})[keyof typeof ${e.name}];`));
    for (const e of enumsOf(header)) if (e.words && e.members.some((m, i) => m.value !== i)) throw new Error(`${e.c}: ${e.words} names its values from 0 on, one after another`);
    return `// Written by tools/embed_api.mjs from ${HEADER} and the headers it names: change those, and run it.
// How the program's memory lies, for the page that reads it there. All of it is little-endian.

${[...structs, ...enums].join("\n\n")}

// The numbers of a view packet's bytes (purr/embed_game.h, purr/embed_view.h)
${packetNumbers(header).map(([name, value]) => `export const PACKET_${name} = ${name === "MAGIC" || name === "NONE" ? `0x${value.toString(16)}` : value};`).join("\n")}
/** What an event of a packet's was heard as (purr/events.h). */
export const HEARD_PREDICTED = ${header.defines.get("PURR_HEARD_PREDICTED")}, HEARD_VERIFIED = ${header.defines.get("PURR_HEARD_VERIFIED")};
`;
}

// Enums of GDScript's: each its name in C, in GDScript and what's said of it
const gdscriptEnums = (header, which) => which.flatMap(([c, name, doc]) => {
    const { members } = enumsOf(header).find((e) => e.c === c);
    return [`## ${doc}`, `enum ${name} { ${members.map((m) => `${m.name} = ${m.value}`).join(", ")} }`];
}).join("\n");

Object.assign(parts, {
    // The sizes purr.js gives its pages the structs by
    pageSizes: (header) => join_([`const SIZE = { ${flat(header).map((s) => `${short(s)}: ${s.size}`).join(", ")} };`], "        "),
    // What Unity's page reads of the purr_embed_desc the player made, in words
    jslibDesc: ({ structs }) => join_(["desc: {", join_(wrapped(structs.get("purr_embed_desc").fields.map((f) => `${camel(f.name)}: ${f.offset / 4},`), { width: 108 }), "    "), "},"].join("\n").split("\n"), "        "),
    godotPacket(header) {
        const kinds = enumsOf(header).find((e) => e.c === "purr_packet_kind").members;
        return [
            ...packetNumbers(header).map(([name, value]) => `const ${name} := ${name === "MAGIC" || name === "NONE" ? `0x${value.toString(16).toUpperCase()}` : value}`),
            "# A section's kind (purr_packet_kind)", ...kinds.map((m) => `const ${m.name} := ${m.value}`),
            "# An event's flags: heard as this machine ran the tick, and once the server confirmed it",
            ...["PREDICTED", "VERIFIED"].map((name) => `const HEARD_${name} := ${header.defines.get(`PURR_HEARD_${name}`)}`),
        ].join("\n");
    },
    godotEnums: (header) => gdscriptEnums(header, [
        ["purr_embed_log_kind", "Log", "What a frame's game said (purr_embed_log_kind)"],
        ["purr_embed_weight", "_Weight", "...and how it's shown (purr_embed_weight)"],
        ["purr_session_request_kind", "Request", "purr_session_request_kind"],
        ["purr_embed_session_kind", "_Told", "What became of this machine's session (purr_embed_session_kind)"]]),
    godotTravel: (header) => gdscriptEnums(header, [
        ["purr_embed_travel_state", "State", "purr_embed_travel_state, as `travel().state` is"],
        ["PURR_TRAVEL_CAN_", "Can", "...and PURR_TRAVEL_CAN_*, as `travel().can` holds: what each call would do something of now"]]),
    godotReasons: (header) => said(enumsOf(header).find((e) => e.c === "purr_disconnect_reason").members
        .map((m) => ({ ...m, code: `${m.name} = ${m.value},` })), { indent: "\t", mark: "##", names: (text) => text.replace(/\(purr_[^)]*\)/g, "").replace(/ +(,|$)/g, "$1") }),
    godotLayouts: (header) => flat(header).map((s) => [`class _${pascal(short(s))}At: # ${s.name}`, `\tconst SIZE := ${s.size}`,
        ...s.fields.filter((f) => !isPadding(f)).map((f) => `\tconst ${fieldName(f).toUpperCase()} := ${f.offset}`)].join("\n")).join("\n\n"),
});

const camel = (name) => name.replace(/_([a-z])/g, (_, c) => c.toUpperCase());
const unreal = (f) => NAMES.unreal[f.name] ?? FIELD[f.name] ?? f.name;

// Unity's whole table: PurrLibrary's calls are written once, by the header's names, and are a field that holds a found
// function where the library is loaded, and the function itself where it's linked into the player
const CSHARP = {
    void: "void", bool: "byte", uint8_t: "byte", uint32_t: "uint", int32_t: "int", uint64_t: "ulong", float: "float", double: "double",
    purr_session_request_kind: "uint", purr_embed_work_state: "int", purr_embed_words_kind: "uint",
    "purr_embed *": "IntPtr", "purr_host_game *": "IntPtr", "char *": "byte*", "uint8_t *": "byte*", "uint8_t **": "byte**",
    "void *": "void*", "uint32_t *": "uint*", "uint64_t *": "ulong*", "bool *": "byte*", "purr_entity *": "PurrEntityId*",
    "purr_embed_desc *": "PurrEmbedDesc*", "purr_embed_input *": "PurrEmbedInput*", "purr_embed_status *": "PurrEmbedStatus*",
    "purr_embed_travel *": "PurrTravel*", "purr_embed_network *": "PurrEmbedNetwork*", "purr_embed_check *": "PurrEmbedCheck*",
    "purr_embed_session_event *": "PurrEmbedSessionEvent*",
    "purr_embed_said *": "PurrEmbedSaid*", "purr_embed_checkpoint *": "PurrEmbedCheckpoint*",
    "purr_embed_profile_totals *": "PurrEmbedProfileTotals*",
};
function csharpType(f, type) {
    const known = CSHARP[type.replace(/^const /, "")];
    if (!known) throw new Error(`purr_embed_${f.name}: no C# type for \`${type}\`. Give it one in tools/embed_api.mjs's CSHARP.`);
    return known;
}
const CSHARP_WORDS = ["base", "in", "out", "object", "ref", "string"];

function csharp({ abi, functions }) {
    const used = functions.filter((f) => !OWN.includes(f.name) && !UNITY_NEVER.includes(f.name));
    const at = (f) => (OPTIONAL.includes(f.name) ? "console" : UNITY_EDITOR.test(f.name) ? "editor" : "all");
    // The lines `write` gives for each, those for the console and the editor under their own condition
    const each = (write) => ["all", "console", "editor"].flatMap((group) => {
        const lines = used.filter((f) => at(f) === group).map((f) => write(f));
        return group === "all" ? lines : [`#if ${group === "console" ? "PURR_HAS_DEV_CONSOLE" : "UNITY_EDITOR"}`, ...lines, "#endif"];
    });
    const arg = (f, a) => `${csharpType(f, a.type)} ${CSHARP_WORDS.includes(a.name) ? "@" : ""}${camel(a.name)}`;
    const pointer = (f) => `delegate* unmanaged[Cdecl]<${[...f.args.map((a) => csharpType(f, a.type)), csharpType(f, f.result)].join(", ")}>`;
    const linkedArgs = (f) => f.args.map((a, i) => (i === 0 && f.match ? "IntPtr embed" : arg(f, a))).join(", ");
    const access = (f) => (f.name.startsWith("consensus_") ? "internal" : "public");
    const wrapper = (f, web) => {
        const args = [...(f.match ? ["IntPtr embed"] : []), ...f.values.map((a) => arg(f, a))].join(", ");
        const values = [...(f.match && !web ? ["embed"] : []), ...f.values.map((a) => camel(a.name))].join(", ");
        const call = web ? `${f.result === "bool" ? "(byte)" : ""}PurrWeb${pascal(f.name)}(${values})` : `purr_embed_${f.name}(${values})`;
        return `${access(f)} ${csharpType(f, f.result)} ${pascal(f.name)}(${args}) => ${call};`;
    };
    const native = plain(functions, "unity").filter((f) => used.includes(f));
    const web = plain(functions, "page", "unityWeb").filter((f) => used.includes(f));
    const external = '[DllImport("__Internal")] static extern';
    const text = `// Written by tools/embed_api.mjs from ${HEADER}: change the header, and run it.
#if (UNITY_IOS || UNITY_TVOS || PURR_LINKED_GAME) && !UNITY_EDITOR
#define PURR_LINKED
#endif
#pragma warning disable UAC0009
#if UNITY_EDITOR || DEVELOPMENT_BUILD || (UNITY_7000_0_OR_NEWER && DEBUG)
#define PURR_HAS_DEV_CONSOLE
#endif
#pragma warning restore UAC0009

using System;
using System.Runtime.InteropServices;

namespace PurrNet.Cheetah.Unity
{
    public sealed unsafe partial class PurrLibrary
    {
        // PURR_EMBED_ABI: a library that says otherwise was built by another purr
        public const uint Abi = ${abi};

        // The calls that take and give plain values, passed on as they are
#if UNITY_WEBGL && !UNITY_EDITOR
${join_(web.map((f) => wrapper(f, true)), "        ")}

${join_(web.map((f) => `${external} ${f.result === "bool" ? "int" : csharpType(f, f.result)} PurrWeb${pascal(f.name)}(${f.values.map((a) => arg(f, a)).join(", ")});`), "        ")}
#else
${join_(native.filter((f) => at(f) === "all").map((f) => wrapper(f, false)), "        ")}
#if UNITY_EDITOR
${join_(native.filter((f) => at(f) === "editor").map((f) => wrapper(f, false)), "        ")}
#endif

#if PURR_LINKED
        // Each by its own name: the player's link finds it in the sources Purr's build processor added
${each((f) => `        ${external} ${csharpType(f, f.result)} purr_embed_${f.name}(${linkedArgs(f)});`).join("\n")}
#else
${each((f) => `        ${pointer(f)} purr_embed_${f.name};`).join("\n")}

        // Finds each in the library, and says which it lacks: "" for none
        string FindAll()
        {
            var lacks = "";
${each((f) => `            purr_embed_${f.name} = (${pointer(f)})Find("purr_embed_${f.name}"${OPTIONAL.includes(f.name) ? "" : ", ref lacks"});`).join("\n")}
            return lacks;
        }

        IntPtr Find(string name, ref string lacks)
        {
            var found = Find(name);
            if (found == IntPtr.Zero) lacks += (lacks == "" ? "" : ", ") + name;
            return found;
        }
#endif
#endif
    }
}
`;
    return text;
}

// ---------------------------------------------------------------------------
// The files: a part between the lines that hold `<embed_api name>` and `</embed_api>`, or a whole file

export const PLACES = [
    ["platform/include/purr/embed_load.h", "list", parts.list],
    ["compiler/cli/build.c", "exports", parts.exports],
    ["compiler/cli/build.c", "page", parts.page],
    ["platform/web/purr.js", "sizes", parts.pageSizes],
    ["web/packages/cheetah/src/page.ts", "calls", parts.typescript],
    ["web/packages/cheetah/src/embed.g.ts", null, typescriptLayouts],
    ["unity/dev.purrnet.cheetah/Runtime/PurrLibrary.g.cs", null, csharp],
    ["unity/dev.purrnet.cheetah/Runtime/PurrNative.g.cs", null, csharpLayouts],
    ["unity/dev.purrnet.cheetah/Runtime/Plugins/WebGL/Purr.jslib", "desc", parts.jslibDesc],
    ["unity/dev.purrnet.cheetah/Runtime/Plugins/WebGL/Purr.jslib", "calls", parts.jslib],
    ["godot/extension/purr_godot.c", "calls", parts.godotCalls],
    ["godot/extension/purr_godot.c", "methods", parts.godotMethods],
    ["godot/addons/purr/runtime/purr_web_simulation.gd", "abi", parts.godotAbi],
    ["godot/addons/purr/runtime/purr_web_simulation.gd", "calls", parts.godotWeb],
    ["godot/addons/purr/runtime/purr_web_simulation.gd", "layouts", parts.godotLayouts],
    ["godot/addons/purr/runtime/purr_packet.gd", "packet", parts.godotPacket],
    ["godot/addons/purr/runtime/purr_runner.gd", "enums", parts.godotEnums],
    ["godot/addons/purr/runtime/purr_travel.gd", "enums", parts.godotTravel],
    ["godot/addons/purr/runtime/session.gd", "reasons", parts.godotReasons],
    ["unreal/native/purr_unreal.h", "version", parts.unrealVersion],
    ["unreal/native/purr_unreal.h", "fields", parts.unrealFields],
    ["unreal/native/purr_unreal.c", "calls", parts.unrealCalls],
    ["unreal/native/purr_unreal.c", "table", parts.unrealTable],
    // The keys' and the buttons' tables (tools/keys.mjs)
    ...["unityNames", "unityJoystick", "unityKeyCodes", "unityKeys", "unityMouse", "unityPad"]
        .map((name) => ["unity/dev.purrnet.cheetah/Runtime/PurrInputReader.cs", name, keys[name]]),
    ...["godotKeys", "godotMouse", "godotPad"].map((name) => ["godot/extension/purr_godot.c", name, keys[name]]),
    ["godot/addons/purr/runtime/purr_web_simulation.gd", "godotWeb", keys.godotWeb],
    ["web/packages/cheetah/src/input.ts", "web", keys.web],
    ...["unrealKeys", "unrealMouse", "unrealPad"].map((name) => ["unreal/Purr/Source/Purr/Private/PurrInput.cpp", name, keys[name]]),
    ["compiler/unreal/lower.c", "unrealLower", keys.unrealLower],
    ["compiler/csharp/Lowering/Lowerer.Identity.Input.cs", "unityLower", keys.unityLower],
    ["godot/addons/purr/build/purr_inputs.txt", "godotLower", keys.godotLower],
    ...["webKeyboard", "webMouse", "webPad"].map((name) => ["web/packages/cheetah/src/authoring.ts", name, keys[name]]),
];

// `text` with the part `name` replaced
export function placed(text, name, part, file) {
    const lines = text.split("\n");
    const from = lines.findIndex((l) => l.includes(`<embed_api ${name}>`));
    const to = lines.findIndex((l, i) => i > from && l.includes("</embed_api>"));
    if (from < 0 || to < 0) throw new Error(`${file}: no lines with \`<embed_api ${name}>\` and \`</embed_api>\``);
    return [...lines.slice(0, from + 1), ...part.split("\n"), ...lines.slice(to)].join("\n");
}

// Each file as it should be, by its path, with the line endings it has
export function written(read = (file) => (existsSync(join(root, file)) ? readFileSync(join(root, file), "utf8") : "")) {
    const header = { ...parse(read(HEADER).replaceAll("\r\n", "\n")), ...layouts(read) };
    for (const [where, names] of Object.entries(APART)) {
        for (const name of Object.keys(names)) {
            if (!header.functions.some((f) => f.name === name && f.plain)) throw new Error(`tools/embed_api.mjs: APART.${where} names ${name}, which isn't a call of plain values in ${HEADER}`);
        }
    }
    const files = new Map();
    for (const [file, name, write] of PLACES) {
        const now = files.get(file) ?? read(file).replaceAll("\r\n", "\n");
        files.set(file, name ? placed(now, name, write(header), file) : write(header));
    }
    return files;
}

if (import.meta.url === pathToFileURL(process.argv[1] ?? "").href) {
    const check = process.argv.includes("--check");
    const stale = [];
    for (const [file, text] of written()) {
        const path = join(root, file), now = existsSync(path) ? readFileSync(path, "utf8") : "";
        if (now.replaceAll("\r\n", "\n") === text) continue;
        stale.push(file);
        if (!check) writeFileSync(path, now.includes("\r\n") ? text.replaceAll("\n", "\r\n") : text);
    }
    if (check && stale.length) {
        console.error(`These aren't what ${HEADER} says:\n${stale.map((f) => `  ${f}`).join("\n")}\nRun node tools/embed_api.mjs, and look at what it changed.`);
        process.exit(1);
    }
    console.log(stale.length ? `Written: ${stale.join(", ")}` : `Every engine's part is ${HEADER}'s`);
}
