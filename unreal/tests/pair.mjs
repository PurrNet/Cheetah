// Editors with no window, a copy of the test's project each (as run.mjs built it), that do what a test says: shared_play.mjs's
// and shared_rooms.mjs's. PurrSharedPlayTest.cpp is the editor's side of it.
import { cpSync, existsSync, mkdirSync, readFileSync, renameSync, rmSync, writeFileSync } from "node:fs";
import { basename, join } from "node:path";
import { setTimeout as delay } from "node:timers/promises";

import { until as eventually } from "../../tools/test_program.mjs";
import { editorProgram, run } from "./program.mjs";

export function pair({ engine, purr, work, project, relay, port = 0 }) {
    const editors = {};
    const system = { win32: "Win64", darwin: "Mac", linux: "Linux" }[process.platform];
    function launch(role, change = () => {}) { // `change`: of the copy, before its editor starts
        const at = join(work, "shared", role), root = join(at, "PurrTest"), log = join(work, `shared-${role}.log`);
        rmSync(at, { recursive: true, force: true });
        mkdirSync(at, { recursive: true });
        // As it was built, less what only a build reads
        cpSync(project, root, { recursive: true, preserveTimestamps: true, filter: (file) => !["Intermediate", "Saved"].includes(basename(file)) && !file.endsWith(".pdb") });
        change(root);
        const editor = editors[role] = { at, root, log, seen: {}, done: false };
        editor.ends = run(`the ${role}'s editor`, editorProgram(engine, system), [join(root, "PurrTest.uproject"), "-ExecCmds=Automation RunTests PurrPair.SharedPlay; Quit",
            "-TestExit=Automation Test Queue Empty", "-RenderOffScreen", `-SharedPlay=${at}`, "-nullrhi", "-unattended", "-nosound", "-nosplash",
            "-DDC=InstalledNoZenLocalFallback", "-NoZenAutoLaunch", "-notraceserver", "-stdout", "-FullStdOutLogOutput"], log, 900,
        { PURR: purr, PURR_RELAY: relay }).then((code) => { editor.done = true; return code; });
        return editor;
    }
    const lines = (editor, what) => readFileSync(editor.log, "utf8").split(/\r?\n/).filter((l) => what.test(l));
    function see(editor) {
        try { editor.seen = JSON.parse(readFileSync(join(editor.at, "is.json"), "utf8")); } catch { } // Not yet, or as it is replaced
        return editor.seen;
    }
    async function tell(editor, order) {
        const file = join(editor.at, "do.json");
        writeFileSync(`${file}.part`, JSON.stringify({ port, ...order }));
        renameSync(`${file}.part`, file);
        await eventually(`the editor hears ${JSON.stringify(order)}`, () => !existsSync(file), { seconds: 900, every: 20, wrong: () => editor.done && "it ended by itself" });
        await delay(200); // ...and what it says after it
    }
    const found = () => Object.fromEntries(Object.entries(editors).map(([role, e]) => [role, see(e)]));
    // (an edit is built by both, and each build may take minutes on a busy machine: an editor that ends or says an error is
    // what ends the wait sooner)
    const until = (what, check, seconds = 900) => eventually(what, () => {
        const f = found();
        return Object.values(f).every((one) => "asks" in one) && check(f) && f;
    }, { seconds, sees: () => JSON.stringify(found()), wrong() {
        for (const [role, e] of Object.entries(editors)) {
            if (e.done) return `the ${role}'s editor ended by itself: ${e.log}`;
            const said = existsSync(e.log) ? lines(e, /LogPurr: Error/) : [];
            if (said.length) return `the ${role}'s editor said an error: ${said[0]}`;
        }
    } });
    // As it failed: what each said, and both closed
    async function end() {
        for (const [role, editor] of Object.entries(editors)) {
            console.error(`the ${role}'s: ${JSON.stringify(see(editor))}\n${existsSync(editor.log) ? lines(editor, /LogPurr|Fatal|Assertion/).slice(-12).join("\n") : ""}`);
            if (!editor.done) writeFileSync(join(editor.at, "do.json"), JSON.stringify({ do: "quit" }));
        }
        await Promise.race([Promise.all(Object.values(editors).map((e) => e.ends)), delay(60000)]);
    }
    return { editors, launch, lines, see, tell, until, end };
}
