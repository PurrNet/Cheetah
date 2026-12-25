// The structs, enums and numbers of C that an engine's other language lays out byte for byte, read from the headers
// that hold them, for tools/embed_api.mjs to write. What it can't read, or lays out otherwise than the compiler does
// (each struct's `_Static_assert` of its size), is an error that names it.

export const HEADERS = {
    embed: "platform/include/purr/embed.h",
    packet: "engine/include/purr/embed_game.h",
    session: "engine/include/purr/session.h",
    network: "engine/include/purr/network.h",
    devices: "engine/include/purr/devices.h",
    events: "engine/include/purr/events.h",
    view: "platform/include/purr/embed_view.h",
};

// Bytes of each type. A pointer's and size_t's are wasm's: only an offset in a struct that has one is another in a
// native library, and no language that writes offsets reads one of those from there
const SIZES = {
    bool: 1, char: 1, uint8_t: 1, int8_t: 1, uint16_t: 2, int16_t: 2, int: 4, uint32_t: 4, int32_t: 4, float: 4,
    uint64_t: 8, int64_t: 8, double: 8, size_t: 4, "*": 4,
};

// `text` with spaces for its comments, each character where it was
const bare = (text) => text.replace(/\/\*[^]*?\*\/|\/\/.*$/gm, (all) => all.replace(/[^\n]/g, " "));

// A number of C's from the defines and enums read so far: null for one that isn't
function number(text, known) {
    const plain = text.replace(/\b(0[xX][0-9a-fA-F]+|\d+)[uUlL]+\b/g, "$1").replace(/\b(?:UINT32_MAX)\b/g, "4294967295")
        .replace(/\bPURR_\w+\b/g, (name) => (known.has(name) ? String(known.get(name)) : name));
    if (!/^[\s\d+*()xXa-fA-F-]+$/.test(plain) || !/\d/.test(plain)) return null;
    const value = Function(`"use strict"; return (${plain});`)();
    return Number.isSafeInteger(value) ? value : null;
}

// Each line of a body with what it declares and what is said of it. A comment on lines of its own is of the
// declaration after it, but one further in than the body, under a comment that ended a line, goes on with that one
function lines(body) {
    const all = [];
    let before = [], last = null;
    for (const line of body.split("\n")) {
        const [, indent, code, , said] = /^(\s*)([^/]*?)\s*(\/\/ ?(.*?)\s*)?$/.exec(line) ?? [];
        if (code === undefined) throw new Error(`can't read \`${line.trim()}\``);
        if (code) {
            last = { code, before, after: said === undefined ? [] : [said] };
            before = [];
            all.push(last);
        } else if (said === undefined) last = null;
        else if (last?.after.length && indent.length > 4) last.after.push(said);
        else { before.push(said); last = null; }
    }
    return all;
}

function readEnum(name, body, known) {
    const members = [];
    let next = 0;
    for (const { code, before, after } of lines(body)) {
        const several = code.split(",").map((one) => one.trim()).filter(Boolean);
        for (const [i, one] of several.entries()) {
            const [, member, is] = /^(\w+)(?:\s*=\s*(.+))?$/.exec(one) ?? [];
            if (!member) throw new Error(`${name}: can't read \`${one}\``);
            const value = is === undefined ? next : number(is, known);
            if (value === null) throw new Error(`${name}: can't work out \`${one}\``);
            known.set(member, value);
            next = value + 1;
            members.push({ name: member, value, before: i ? [] : before, after: i < several.length - 1 ? [] : after });
        }
    }
    return { name, members };
}

function readStruct(name, body, known, structs, enums) {
    const fields = [];
    let at = 0, most = 1, pointers = false;
    for (const [line, { code, before, after }] of lines(body).entries()) {
        const [, base, star, names] = /^((?:const )?(?:struct )?\w+(?: \w+(?= \**\w+[^,;]*$))?)\s*(\**)\s*(.+);$/.exec(code) ?? [];
        if (!base) throw new Error(`${name}: can't read \`${code}\`. Write one plain declaration a line.`);
        const type = base.replace(/^const /, "").replace(/^struct /, "");
        const several = names.split(",").map((one) => one.trim());
        for (const [i, one] of several.entries()) {
            const [, field, dim] = /^(\w+)(?:\[(.+)\])?$/.exec(one) ?? [];
            const count = dim === undefined ? 1 : number(dim, known);
            if (!field || !count) throw new Error(`${name}: can't read \`${one}\``);
            const inner = star ? null : structs.get(type);
            const size = star ? SIZES["*"] : SIZES[type] ?? (enums.has(type) ? 4 : inner?.size);
            if (!size) throw new Error(`${name}.${field}: no size of \`${type}\` in tools/embed_layout.mjs. Give it one in SIZES.`);
            const align = inner?.align ?? size;
            at = Math.ceil(at / align) * align;
            pointers ||= !!star || type === "size_t" || !!inner?.pointers;
            fields.push({
                name: field, type: base.startsWith("const ") && star ? `const ${type}` : type, star: star ?? "", size, count, dim, offset: at, inner, line,
                before: i ? [] : before, after: i < several.length - 1 ? [] : after,
            });
            at += size * count;
            most = Math.max(most, align);
        }
    }
    return { name, fields, size: Math.ceil(at / most) * most, align: most, pointers };
}

// Every one the headers have: { defines, enums, structs }, by C's names, an enum with none by what its members begin
// with. `read(path)` gives a header's text
export function layouts(read) {
    const known = new Map(), enums = new Map(), structs = new Map(), texts = {};
    for (const [key, path] of Object.entries(HEADERS)) texts[key] = read(path).replaceAll("\r\n", "\n");
    for (const text of Object.values(texts)) {
        for (const [, name, value] of bare(text).matchAll(/^#define (PURR_\w+)[ \t]+(\(?(?:0x[0-9A-Fa-f]+|\d+)u?\)?)[ \t]*$/gm)) known.set(name, number(value, known));
    }
    for (const [key, text] of Object.entries(texts)) {
        const plain = bare(text);
        const body = (at, open) => {
            let depth = 1, to = at + open.length;
            for (; depth; to++) depth += plain[to] === "{" ? 1 : plain[to] === "}" ? -1 : 0;
            return [text.slice(at + open.length, to - 1), plain.slice(to).match(/^\s*(\w*)/)[1]];
        };
        for (const found of plain.matchAll(/^(?:typedef )?enum(?: (\w+))? \{/gm)) {
            const [inside, called] = body(found.index, found[0]);
            const read = readEnum(called || found[1] || "", inside, known);
            if (!read.name) {
                const names = read.members.map((m) => m.name.split("_"));
                read.name = names[0].filter((word, i) => names.every((n) => n[i] === word) && i < Math.min(...names.map((n) => n.length)) - 1).join("_") + "_";
            }
            enums.set(read.name, { ...read, header: key });
        }
    }
    for (const found of bare(texts.embed).matchAll(/^typedef struct (purr_embed_\w+) \{/gm)) {
        const plain = bare(texts.embed), from = found.index + found[0].length, to = plain.indexOf("\n}", from);
        structs.set(found[1], readStruct(found[1], texts.embed.slice(from, to), known, structs, enums));
    }
    const plain = bare(texts.embed);
    for (const [, name, said] of plain.matchAll(/_Static_assert\(\s*sizeof\((purr_embed_\w+)\) == ([^,&]+)(?:,|&&)/g)) {
        const size = number(said, known), own = structs.get(name);
        if (!own || own.size !== size) throw new Error(`${HEADERS.embed}: ${name} is ${size} bytes to the compiler, and ${own?.size} as tools/embed_layout.mjs lays it out`);
    }
    return { defines: known, enums, structs };
}
