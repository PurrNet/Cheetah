// What a dev server keeps on disk for the next one (packages/vite/src/cache.ts): a start on a project as the last
// server left it builds nothing, also when the last save changed only this page's own code, and a file saved while the
// build ran is never taken for the one that was built. It knows that build as its own: an edit after it is shared.
//
//   node web/tests/restart.mjs --purr <an installed purr with the web platform>
import assert from "node:assert/strict";
import childProcess from "node:child_process";
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { syncBuiltinESMExports } from "node:module";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const cli = resolve(process.argv[process.argv.indexOf("--purr") + 1]);
const tests = fileURLToPath(new URL(".", import.meta.url));
process.env.PURR_HIDDEN = "1";

// Each `purr web`, and what to do as one starts
let builds = 0, asBuilding = null;
const spawn = childProcess.spawn;
childProcess.spawn = (command, words, options) => {
    if (words?.[0] === "web") {
        builds++;
        asBuilding?.();
        asBuilding = null;
    }
    return spawn(command, words, options);
};
syncBuiltinESMExports();
const { Frontend } = await import("../packages/vite/dist/lower/index.js");
let lowered = 0;
const lower = Frontend.prototype.lower;
Frontend.prototype.lower = function (...given) { lowered++; return lower.apply(this, given); };
const { default: purr } = await import("../packages/vite/dist/index.js");

mkdirSync(join(tests, ".out"), { recursive: true });
const root = mkdtempSync(join(tests, ".out/restart-"));
const file = join(root, "src/counter.ts");
const game = (step, shown) => `import { Events, on, Simulated, simulate, view } from "@purrnet/cheetah";
export class Counter extends Simulated {
    n = 0;
    @on(Events.Started) static start() { Counter.spawn(); }
    @simulate tick() { this.n += ${step}; }
    @view show() { document.title = "${shown}" + this.n; }
}
`;

const rules = join(root, "src/rules.ts"), readsRules = text => `import { RULES } from "./rules";\n${text.replace("+= 1", "+= RULES.step")}`;

/** The files whose modules the plugin had Vite make again. */
const made = [];
/** What Vite gives a plugin as its server, with one page: what the page says is `says`, and what it hears `page.heard`. */
const page = { heard: [], socket: { once() {} }, send(_event, { line }) { page.heard.push(line); } };
const says = new Map(), nothing = { on() {}, off() {} };
const server = {
    middlewares: { use() {} }, watcher: nothing, httpServer: null, config: {}, moduleGraph: { getModulesByFile: file => [file], invalidateModule: file => made.push(file.split("/").at(-1)) },
    ws: { on: (event, heard) => says.set(event, heard), send() {} },
};
let last = null;

/** A dev server's plugin with no server: started, and told of a save as Vite tells it. */
async function start() {
    const plugin = last = purr({ title: "Restart", purr: cli });
    const failed = text => { throw new Error(text); };
    await plugin.configResolved({ command: "serve", root: root.replaceAll("\\", "/"), logger: { warn: failed, error: failed, info() {} } });
    await plugin.configureServer(server);
    await plugin.buildStart();
    return async text => {
        writeFileSync(file, text);
        await plugin.handleHotUpdate({ file: file.replaceAll("\\", "/"), modules: [], read: () => text });
    };
}
/** What `work` cost: lowerings and purr webs. */
async function cost(work) {
    builds = lowered = 0;
    const value = await work();
    return { builds, lowered, value };
}
const built = () => readFileSync(join(root, "node_modules/.purr/game/game.purr"), "utf8");

try {
    mkdirSync(join(root, "src"));
    copyFileSync(join(tests, "lower/arena/tsconfig.json"), join(root, "tsconfig.json"));
    writeFileSync(file, game(1, "a"));
    writeFileSync(rules, "export const RULES = { step: 1, name: 'a' };\n");
    const first = await cost(start);
    assert.equal(first.builds, 1, "the first start builds");

    const save = await cost(() => first.value(game(1, "b")));
    assert.equal(save.builds, 0, "a save of a @view leaves the game as it was");
    // The page's bundle locks what the match reads of a constant: its file didn't change, and its module does
    for (const [text, locked] of [[readsRules(game(1, "b")), '/* @__PURE__ */ __purrLock({ step: 1, name: \'a\' }, [["step"]], "RULES")'], [game(1, "b"), undefined]]) {
        made.length = 0;
        await first.value(text);
        assert.ok(made.includes("rules.ts"), `its module is made again (${made})`);
        const code = (await last.transform.call({ meta: {} }, readFileSync(rules, "utf8"), rules))?.code;
        assert.ok(locked ? code.includes(locked) : code === undefined, code);
    }
    let again = await cost(start);
    assert.deepEqual([again.lowered, again.builds], [0, 0], "a start after a @view's save has nothing to lower or build");

    // Saved as purr web runs: the server is closed before it builds again, and the next has to
    asBuilding = () => writeFileSync(file, game(3, "b"));
    await again.value(game(2, "b"));
    assert.match(built(), /\+= 2/);
    again = await cost(start);
    assert.match(built(), /\+= 3/, "a file saved while the game was built is lowered by the next start");
    assert.equal(again.builds, 1);
    again = await cost(start);
    assert.deepEqual([again.lowered, again.builds], [0, 0]);

    // The page's match has another player: what's saved next is a change of the build this server only found on disk
    const tell = line => says.get("purr:edits")({ line }, page);
    const [, runs] = /^ {4}simulation: "([0-9a-f]{64})",$/m.exec(readFileSync(join(root, "src/game/game.js"), "utf8"));
    tell("begin");
    tell(`hold\t${runs}\thost`);
    await again.value(game(4, "b"));
    const heard = async line => {
        const said = () => page.heard.find(l => line.test(l) || l.startsWith("warn\t"));
        for (const end = Date.now() + 30_000; !said() && Date.now() < end;) await new Promise(done => setTimeout(done, 20));
        assert.match(said() ?? `nothing but ${page.heard}`, line, "the server knows the build it began with");
        return said();
    };
    // The page starts it beside the one it runs, and then it's offered
    tell(`loaded\t${(await heard(/^load\t/)).split("\t")[1]}`);
    await heard(/^say\toffer\t/);
    console.log("restart: OK");
} finally {
    await last?.closeBundle();
    rmSync(root, { recursive: true, force: true });
}
