// One of Unreal's programs, run for a test with a log and a time limit, where it's ended with what it started. Its exit code.
import { readFileSync } from "node:fs";
import { join, resolve } from "node:path";

import { run as start } from "../../tools/test_program.mjs";

// Epic's Linux build accepts the commandlet and automation arguments on the editor executable itself.
export function editorProgram(engine, system) {
    const name = system === "Linux" ? "UnrealEditor" : system === "Win64" ? "UnrealEditor-Cmd.exe" : "UnrealEditor-Cmd";
    return join(engine, "Binaries", system, name);
}

// An editor's cache without Zen, Epic's cache server, which Windows' firewall asks about. Unreal 5.9 has no such cache: there
// Zen starts as it does for a developer, as an editor told not to start it has nowhere to write and ends
export function withoutZen(engine) {
    const graph = "InstalledNoZenLocalFallback";
    return new RegExp(`^${graph}=`, "m").test(readFileSync(join(engine, "Config", "BaseEngine.ini"), "utf8")) ? [`-DDC=${graph}`, "-NoZenAutoLaunch"] : [];
}

// What every build of Unreal's is told. Its log is what it prints, and run gives it a file of its own in -NoLog's place:
// with none, the header tool in it holds the account's one log until the build ends, and any other build meanwhile fails.
// The header tool run by itself keeps -NoLog: it opens a file it's given twice, and the second time fails.
// PURR_UNREAL_COMPILERS is the most compilers at a time, for a machine with little memory to spare, as each takes over 2 GB
export const building = ["-NoUBA", "-UBADisableRemote", "-NoLog",
    ...(process.env.PURR_UNREAL_COMPILERS ? [`-MaxParallelActions=${process.env.PURR_UNREAL_COMPILERS}`] : [])];

// Its output goes to a file, as a build's helpers may outlive it. Once more where Unreal's build tool ended by its own race:
// it moves the last run's trace and header tool's log away as it starts, and of two that start at once on a machine one
// finds them gone or held. An editor asks that tool too, and goes on without its answer: one that got to its checks ended
// by them, and whoever it played with has left
export async function run(what, command, words, log, seconds, env, cwd, program = start) {
    if (!words.includes("-Mode=UnrealHeaderTool")) words = words.map((word) => word === "-NoLog" ? `-Log=${resolve(`${log}.tool`)}` : word);
    for (let again = 0, crashed = false; ; again++) {
        const { code, signal, why, out } = await program(command, words, { what, seconds, log, env, cwd });
        // Unreal 5.6 crashes now and then on Linux as its engine starts, before any plugin is there: once more, and no other crash
        if (signal === "SIGSEGV" && !crashed && out.includes("LogInit: Display: Running engine") && !out.includes("LogPluginManager")) {
            console.error(`${why} before it had a plugin. It's started once more`);
            crashed = true;
            continue;
        }
        if (code === null) console.error(`${why}. Its output: ${log}`);
        if (code === 0 || again === 9 || !out.includes("BackupLogFile") || out.includes("PURR_TEST ")) return code ?? 1;
    }
}
