// Written by tools/targets.mjs from frontends/targets.json: change the list, and run it.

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
    { system: "windows", cpu: "x86_64", flag: "", from: ["windows"] },
    { system: "linux", cpu: "x86_64", flag: "--linux", from: ["windows", "linux", "macos"] },
    { system: "macos", cpu: "universal", flag: "", from: ["macos"] },
];
