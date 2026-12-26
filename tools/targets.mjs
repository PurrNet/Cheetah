#!/usr/bin/env node
// What purr builds games for, and from which systems: one list (frontends/targets.json), which every front end
// refuses an export or a player by.
//
//   node tools/targets.mjs            writes each front end's copy and docs/supported-systems.md's table from the list
//   node tools/targets.mjs --check    says which of them isn't the list's, and where the builds' oldest systems differ
//
// A front end ships without this repository, so it has the list as a small file in its own language. A system or a CPU
// added to the list is one the release builds (.github/workflows/release.yml) and compiler/cli/build.c takes.

import { existsSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const LIST = "frontends/targets.json";
const SYSTEMS = ["windows", "linux", "macos", "android", "ios", "web"];
const NAMES = { windows: "Windows", linux: "Linux", macos: "macOS", android: "Android", ios: "iOS", web: "Web" };
const CPUS = { x86_64: "x86-64", arm64: "ARM64", universal: "Apple silicon and Intel, in one file", wasm32: "WebAssembly" };

// What an engine may ask for and get: a universal game is a game for either of its CPUs too
const asks = (cpu) => (cpu === "universal" ? ["universal", "arm64", "x86_64"] : [cpu]);

export const loadPurr = (from = root) => JSON.parse(readFileSync(join(from, LIST), "utf8")).purr;

export function loadTargets(from = root) {
    const { targets } = JSON.parse(readFileSync(join(from, LIST), "utf8"));
    for (const t of targets) {
        if (!SYSTEMS.includes(t.system) || !CPUS[t.cpu] || !t.from?.length || !t.from.every((s) => SYSTEMS.includes(s)) || !t.oldest) {
            throw new Error(`${LIST}: ${JSON.stringify(t)} isn't a target: it takes system, cpu, from, flag, oldest and server`);
        }
    }
    return targets;
}

const written = (mark) => `${mark} Written by tools/targets.mjs from ${LIST}: change the list, and run it.`;

function csharp(targets) {
    const rows = targets.map((t) => `            ("${t.system}", "${asks(t.cpu).join(" ")}", "${t.flag}", "${t.from.join(" ")}"),`).join("\n");
    return `${written("//")}
using System;
using System.Linq;

namespace PurrNet.Cheetah.Editor
{
    /// <summary>What purr builds games for, and from which systems: the one list every engine's package has.</summary>
    static class PurrTargets
    {
        static readonly (string system, string cpus, string flag, string from)[] all =
        {
${rows}
        };

        /// <summary>Whether a game for \`system\` (windows, linux, macos, android, ios, web) is built on \`here\`.</summary>
        public static bool Builds(string system, string here) => all.Any(t => t.system == system && t.from.Split(' ').Contains(here));

        /// <summary>The CPUs a player for \`system\` can be for: x86_64, arm64, universal (a Mac's both) or wasm32.</summary>
        public static string[] Cpus(string system) => all.Where(t => t.system == system).SelectMany(t => t.cpus.Split(' ')).ToArray();

        /// <summary>What purr is asked for \`system\` with: "--linux", or "" where it's the system purr runs on.</summary>
        public static string Flag(string system) => all.FirstOrDefault(t => t.system == system).flag ?? "";
    }
}
`;
}

function gdscript(targets) {
    const rows = targets.map((t) => `\t{"system": "${t.system}", "cpus": [${asks(t.cpu).map((c) => `"${c}"`).join(", ")}], "flag": "${t.flag}", "from": [${t.from.map((s) => `"${s}"`).join(", ")}]},`).join("\n");
    return `${written("##")}
## What purr builds games for, and from which systems: the one list every engine's package has.
@tool
class_name PurrTargets
extends RefCounted

const ALL: Array[Dictionary] = [
${rows}
]


## The system this editor runs on, as the list names it
static func here() -> String:
	return str({"Windows": "windows", "Linux": "linux", "macOS": "macos"}.get(OS.get_name(), ""))


## Whether a game for \`system\` (windows, linux, macos, android, ios, web) is built on \`from\`
static func builds(system: String, from := here()) -> bool:
	for t in ALL:
		if t.system == system and from in t.from:
			return true
	return false


## The CPUs an export for \`system\` can be for, the one to pick first: x86_64, arm64, universal (a Mac's both) or wasm32
static func cpus(system: String) -> PackedStringArray:
	var found := PackedStringArray()
	for t in ALL:
		if t.system == system:
			found.append_array(PackedStringArray(t.cpus))
	return found


## What purr is asked for \`system\` with: "--linux", or "" where it's the system purr runs on
static func flag(system: String) -> String:
	for t in ALL:
		if t.system == system:
			return t.flag
	return ""
`;
}

function typescript(targets) {
    const servers = targets.filter((t) => t.server);
    return `${written("//")}

/** A system a dedicated server is built for, with its CPU, purr's option for it and the systems it's built on. */
export interface ServerTarget {
    readonly system: "windows" | "linux" | "macos";
    /** "universal": both of a Mac's, in one file. */
    readonly cpu: "x86_64" | "universal";
    readonly flag: string;
    readonly from: readonly string[];
}

/** What purr builds dedicated servers for: the one list every engine's package has. */
export const serverTargets: readonly ServerTarget[] = [
${servers.map((t) => `    { system: "${t.system}", cpu: "${t.cpu}", flag: "${t.flag}", from: [${t.from.map((s) => `"${s}"`).join(", ")}] },`).join("\n")}
];
`;
}

// What the plugin packages a match for, and builds servers for: the desktop's
function cpp(targets) {
    const text = (s) => `TEXT("${s}")`;
    const rows = targets.filter((t) => t.server).map((t) => `\t\t\t{ ${text(t.system)}, ${text(NAMES[t.system])}, ${text(t.flag)}, { ${t.from.map(text).join(", ")} } },`).join("\n");
    return `${written("//")}
#pragma once

#include "CoreMinimal.h"

/** A system that the plugin packages a match and builds dedicated servers for: from the one list every engine's package has. */
struct FPurrTarget
{
	FString System, Name; // windows, Windows
	FString Flag;         // What purr is asked for it with: --linux. Empty where it's the system purr runs on
	TArray<FString> From; // The systems it's built on

	static const TArray<FPurrTarget>& All()
	{
		static const TArray<FPurrTarget> Is = {
${rows}
		};
		return Is;
	}

	/** A system as the list names it, from Unreal's name of it: Windows, Win64, Linux, Mac. */
	static FString SystemOf(const FString& Unreal)
	{
		return Unreal.StartsWith(TEXT("Win")) ? FString(TEXT("windows")) : Unreal == TEXT("Mac") ? FString(TEXT("macos")) : Unreal.ToLower();
	}

	/** Null for one that has none. */
	static const FPurrTarget* Find(const FString& System) { return All().FindByPredicate([&System](const FPurrTarget& One) { return One.System == System; }); }

	/** The system this editor runs on. */
	static FString Here() { return SystemOf(FPlatformProperties::IniPlatformName()); }

	bool IsBuiltHere() const { return From.Contains(Here()); }
};
`;
}

function table(targets, purr) {
    const from = (t) => (t.from.length === 3 ? "any of the three" : t.from.map((s) => NAMES[s]).join(", "));
    return ["| A game for | CPU | built on | the oldest it runs on | `purr` option | dedicated server |", "|---|---|---|---|---|---|",
        ...targets.map((t) => `| ${NAMES[t.system]} | ${CPUS[t.cpu]} | ${from(t)} | ${t.oldest} | ${t.flag ? `\`${t.flag}\`` : "none"} | ${t.server ? "yes" : "no"} |`),
        "", `purr itself, which builds them, runs on ${Object.values(purr).slice(0, -1).join(", ")} and ${Object.values(purr).at(-1)}, and newer.`].join("\n");
}

const START = "<!-- targets: written by tools/targets.mjs -->", END = "<!-- /targets -->";

/** Each file the list is written into: [path, its text as it should be] */
export function copies(targets, from = root) {
    const page = "docs/supported-systems.md";
    const text = existsSync(join(from, page)) ? readFileSync(join(from, page), "utf8").replace(/\r\n/g, "\n") : "";
    const start = text.indexOf(START), end = text.indexOf(END);
    if (start < 0 || end < start) throw new Error(`${page} has no table to write: it goes between "${START}" and "${END}"`);
    return [
        ["unity/dev.purrnet.cheetah/Editor/PurrTargets.g.cs", csharp(targets)],
        ["godot/addons/purr/build/purr_targets.gd", gdscript(targets)],
        ["web/packages/vite/src/targets.ts", typescript(targets)],
        ["unreal/Purr/Source/PurrEditor/Private/PurrTargets.g.h", cpp(targets)],
        [page, `${text.slice(0, start)}${START}\n${table(targets, loadPurr(from))}\n${text.slice(end)}`],
    ];
}

// Where a build's own file says its oldest system: what is after the number the list has
const SAID = [
    ["linux", /glibc ([\d.]+)/, "cmake/linux-toolchain.cmake", /set\(PURR_LINUX_VERSION ([\d.]+)-/],
    ["macos", /macOS (\d+)/, "cmake/clang-toolchain.cmake", /CMAKE_OSX_DEPLOYMENT_TARGET (\d+)/],
    ["macos", /macOS (\d+)/, "compiler/cli/build.c", /-mmacosx-version-min=(\d+)/],
    ["android", /API (\d+)/, "cmake/android-toolchain.cmake", /PURR_ANDROID_API (\d+)/],
    ["ios", /iOS (\d+)/, "cmake/ios-toolchain.cmake", /CMAKE_OSX_DEPLOYMENT_TARGET (\d+)/],
];

/** What isn't the list's: sentences, none where everything agrees */
export function problems(from = root) {
    const targets = loadTargets(from), found = [];
    for (const [path, want] of copies(targets, from)) {
        const full = join(from, path);
        const has = existsSync(full) ? readFileSync(full, "utf8").replace(/\r\n/g, "\n") : null;
        if (has !== want) found.push(`${path} isn't what ${LIST} says: run node tools/targets.mjs`);
    }
    for (const [system, inList, path, inFile] of SAID) {
        const listed = targets.find((t) => t.system === system)?.oldest.match(inList)?.[1];
        const built = readFileSync(join(from, path), "utf8").match(inFile)?.[1];
        if (listed !== built) found.push(`${LIST} says ${NAMES[system]} games run from ${listed} on, and ${path} builds them for ${built ?? "nothing it says"}: make them one`);
    }
    const macos = loadPurr(from).macos.match(/macOS (\d+)/)?.[1];
    const built = readFileSync(join(from, "cmake/LLVM.cmake"), "utf8").match(/PURR_LLVM_MACOS (\d+)/)?.[1];
    if (macos !== built) found.push(`${LIST} says purr itself runs from macOS ${macos} on, and cmake/LLVM.cmake links it for ${built}: make them one`);
    return found;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
    const args = process.argv.slice(2);
    if (args.some((a) => a !== "--check")) {
        console.error("usage: node tools/targets.mjs [--check]");
        process.exit(2);
    }
    if (!args.length) {
        for (const [path, text] of copies(loadTargets())) {
            const full = join(root, path);
            if (existsSync(full) && readFileSync(full, "utf8").replace(/\r\n/g, "\n") === text) continue;
            writeFileSync(full, text);
            console.log(`wrote ${path}`);
        }
    }
    const found = problems();
    for (const p of found) console.error(p);
    if (found.length) process.exit(1);
    console.log(`Targets check passed (${loadTargets().length} targets, 4 front ends' copies and the page's table).`);
}
