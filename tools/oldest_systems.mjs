// Says whether what a release hands out starts on the oldest systems it supports:
//
//   node tools/oldest_systems.mjs <file or folder>...
//
// Every Linux program and shared library among them may ask for no glibc newer than OLDEST.glibc, and every macOS
// program, library and object (those in a static library too) for no macOS newer than OLDEST.macos. A build takes its
// machine's version by itself wherever nothing says another, and what it makes then starts there and not on a
// player's: this reads what the files ask for. Android's and the web's have no such version in them. Exits 1 after
// saying which files ask for more, and with what.

import { readFileSync, readdirSync, statSync } from "node:fs";
import { basename, join } from "node:path";
import { pathToFileURL } from "node:url";
import { loadPurr, loadTargets } from "./targets.mjs";

// From the list of what games are built for (tools/targets.mjs)
const oldest = (system, number) => loadTargets().find((t) => t.system === system).oldest.match(number)[1];
export const OLDEST = { glibc: oldest("linux", /glibc ([\d.]+)/), macos: oldest("macos", /macOS ([\d.]+)/) };
// purr itself, whose clang is built for a newer macOS than its games (cmake/LLVM.cmake)
const PURR_MACOS = loadPurr().macos.match(/macOS ([\d.]+)/)[1];

const newer = (a, b) => {
    const [x, y] = [a, b].map((v) => v.split(".").map(Number));
    for (let i = 0; i < Math.max(x.length, y.length); i++) if ((x[i] ?? 0) !== (y[i] ?? 0)) return (x[i] ?? 0) > (y[i] ?? 0);
    return false;
};

const ELF = 0x464c457f, MACHO = 0xfeedfacf, FAT = 0xbebafeca;

// The functions a 64-bit ELF program or library takes from glibc, and the version of each: [{ name, version }]
function glibcNeeds(data) {
    const sections = [];
    const at = Number(data.readBigUInt64LE(40)), count = data.readUInt16LE(60);
    for (let i = 0; i < count; i++) {
        const o = at + 64 * i;
        sections.push({
            type: data.readUInt32LE(o + 4), offset: Number(data.readBigUInt64LE(o + 24)),
            size: Number(data.readBigUInt64LE(o + 32)), link: data.readUInt32LE(o + 40),
        });
    }
    const dynamic = sections.find((s) => s.type === 11), versions = sections.find((s) => s.type === 0x6fffffff);
    const needs = sections.find((s) => s.type === 0x6ffffffe);
    if (!dynamic || !versions || !needs) return [];
    const names = sections[dynamic.link].offset;
    const text = (o) => data.toString("latin1", names + o, data.indexOf(0, names + o));
    const version = new Map();
    for (let o = needs.offset, next = 1; next; o += next) {
        const parts = data.readUInt16LE(o + 2);
        next = data.readUInt32LE(o + 12);
        for (let i = 0, a = o + data.readUInt32LE(o + 8); i < parts; i++, a += data.readUInt32LE(a + 12)) {
            version.set(data.readUInt16LE(a + 6), text(data.readUInt32LE(a + 8)));
        }
    }
    const found = [];
    for (let i = 0; i < dynamic.size / 24; i++) {
        const o = dynamic.offset + 24 * i;
        if (data.readUInt16LE(o + 6) !== 0) continue; // Its own
        const asked = version.get(data.readUInt16LE(versions.offset + 2 * i) & 0x7fff);
        if (asked?.startsWith("GLIBC_")) found.push({ name: text(data.readUInt32LE(o)), version: asked.slice(6) });
    }
    return found;
}

// The macOS a 64-bit Mach-O file says it is for, or null where it is another system's (iOS) or says none
function macosOf(data) {
    const said = (v) => `${v >> 16}.${(v >> 8) & 255}`;
    for (let i = 0, o = 32; i < data.readUInt32LE(16); i++, o += data.readUInt32LE(o + 4)) {
        const command = data.readUInt32LE(o);
        if (command === 0x32 && data.readUInt32LE(o + 8) === 1) return said(data.readUInt32LE(o + 12));
        if (command === 0x24) return said(data.readUInt32LE(o + 8));
    }
    return null;
}

// What a file asks for that the oldest supported system hasn't: sentences, none where it is fine. `seen` counts what
// was read: a check that read nothing says nothing
export function askedTooMuch(data, seen = { linux: 0, macos: 0 }, oldestMacos = OLDEST.macos) {
    if (data.length < 64) return [];
    const magic = data.readUInt32LE(0);
    if (magic === ELF && data[4] === 2) {
        const needs = glibcNeeds(data);
        if (needs.length) seen.linux++;
        const over = needs.filter((n) => newer(n.version, OLDEST.glibc));
        return over.length ? [`needs glibc ${over.reduce((m, n) => (newer(n.version, m) ? n.version : m), OLDEST.glibc)}, for ${over.map((n) => `${n.name} (${n.version})`).join(", ")}`] : [];
    }
    if (magic === MACHO) {
        const macos = macosOf(data);
        if (macos) seen.macos++;
        return macos && newer(macos, oldestMacos) ? [`needs macOS ${macos}`] : [];
    }
    if (magic === FAT) { // One file for several CPUs
        const said = [];
        for (let i = 0; i < data.readUInt32BE(4); i++) {
            const o = 8 + 20 * i, start = data.readUInt32BE(o + 8);
            said.push(...askedTooMuch(data.subarray(start, start + data.readUInt32BE(o + 12)), seen, oldestMacos));
        }
        return [...new Set(said)];
    }
    if (data.toString("latin1", 0, 8) === "!<arch>\n") { // A static library: its objects, where they're macOS'
        const said = new Set();
        for (let o = 8; o + 60 <= data.length;) {
            const name = data.toString("latin1", o, o + 16), size = Number(data.toString("latin1", o + 48, o + 58));
            const long = name.startsWith("#1/") ? Number(name.slice(3)) : 0;
            const member = data.subarray(o + 60 + long, o + 60 + size);
            if (member.length >= 64 && member.readUInt32LE(0) === MACHO) for (const s of askedTooMuch(member, seen, oldestMacos)) said.add(s);
            o += 60 + size + (size & 1);
        }
        return [...said];
    }
    return [];
}

function* filesOf(path) {
    if (!statSync(path).isDirectory()) return yield path;
    for (const entry of readdirSync(path, { withFileTypes: true })) {
        if (entry.isDirectory()) yield* filesOf(join(path, entry.name));
        else if (entry.isFile()) yield join(path, entry.name);
    }
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
    const paths = process.argv.slice(2);
    if (!paths.length) {
        console.error("usage: node tools/oldest_systems.mjs <file or folder>...");
        process.exit(2);
    }
    const seen = { linux: 0, macos: 0 };
    let bad = 0;
    for (const path of paths) {
        for (const file of filesOf(path)) {
            for (const said of askedTooMuch(readFileSync(file), seen, basename(file) === "purr" ? PURR_MACOS : OLDEST.macos)) {
                console.error(`${file} ${said}; a release runs from glibc ${OLDEST.glibc} and macOS ${OLDEST.macos} on, and purr itself from macOS ${PURR_MACOS}`);
                bad++;
            }
        }
    }
    if (bad) {
        console.error("Linux files are built with cmake/linux-toolchain.cmake, and macOS ones with CMAKE_OSX_DEPLOYMENT_TARGET (cmake/clang-toolchain.cmake)");
        process.exit(1);
    }
    if (!seen.linux && !seen.macos) {
        console.error(`no Linux or macOS program or library in ${paths.join(", ")}: nothing was checked`);
        process.exit(1);
    }
    console.log(`${seen.linux} Linux and ${seen.macos} macOS files run from glibc ${OLDEST.glibc} and macOS ${OLDEST.macos} on`);
}
