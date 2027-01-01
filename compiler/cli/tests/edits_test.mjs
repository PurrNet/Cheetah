// Edits shared with everyone in a match, through every machine's `purr edits` (edits.c) and the
// match's own messages (purr/share.h). edits_bench.c has the match, and stands in for purr. Each machine has a project
// of its own, as its editor builds it, and this carries the lines between the three, as an editor and its game do.
// Usage: edits_test.mjs <purr> <edits_bench> <folder> [part of a scenario's name, or an engine's]
import assert from "node:assert/strict";
import { spawn, spawnSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";

const [purr, bench, work, only = ""] = process.argv.slice(2);
if (!work) {
    console.error("usage: edits_test.mjs <purr> <edits_bench> <folder> [name]");
    process.exit(2);
}
const ENGINES = {
    unity: { files: { a: "Assets/Rooms.Game.purr", b: "Library/Purr/csharp/Player.purr", more: "Assets/More.purr" }, home: "Library/Purr/edits",
             out: "Library/Purr", data: "a field, type, scene or prefab changed" },
    godot: { files: { a: "src/game.purr", b: "src/player.purr", more: "src/more.purr" }, home: "play", out: "out",
             data: "the game's data changed (a field or a type)" },
    unreal: { files: { a: "PurrSource/game.purr", b: "PurrSource/player.purr", more: "PurrSource/more.purr" }, home: "play", out: "out",
              data: "the game's data changed (a UPROPERTY, a class, or an ON or COMMAND method)" },
    web: { files: { a: "game/game.purr", b: "game/player.purr", more: "game/more.purr" }, home: "play", out: "out",
           data: "the game's data changed (a field or a type)" },
};
const LINES = Array.from({ length: 12 }, (_, i) => `line ${i + 1}`);
const text = (changes = {}) => LINES.map((line, i) => changes[i + 1] ?? line).join("\n") + "\n";
const env = { ...process.env, PURR_HIDDEN: "1" };
delete env.PURR_PLAY_INPUTS;
const running = new Set();
const alive = pid => { try { process.kill(pid, 0); return true; } catch { return false; } };

async function until(what, is, seconds = 120) { // Limits, which no machine that only is busy comes to
    for (const last = Date.now() + seconds * 1000; ;) {
        const found = is();
        if (found) return found;
        assert(Date.now() < last, typeof what === "function" ? what() : what);
        await new Promise(done => setTimeout(done, 5));
    }
}

function lines(program, heard) {
    let rest = "";
    program.stdout.setEncoding("utf8");
    program.stdout.on("data", some => {
        const all = (rest + some).split("\n");
        rest = all.pop();
        for (const line of all) heard(line.replace(/\r$/, ""));
    });
    program.stderr.setEncoding("utf8");
    program.said = "";
    program.stderr.on("data", some => { program.said += some; });
    program.stdin.on("error", () => { });
    running.add(program);
    program.ended = new Promise(done => program.on("close", code => { running.delete(program); done(code); }));
    return program;
}

/** A machine's project, and its editor: what builds it, and shows its person what `purr edits` says. */
class Machine {
    constructor(folder, engine, { args = [], home = null } = {}) {
        Object.assign(this, { folder, engine, args, is: ENGINES[engine], asked: [], matches: new Map() });
        this.home = home ?? join(folder, this.is.home);
        this.always = join(folder, "new here", "take-host-edits"); // In a folder no one made yet
        this.hangs = join(folder, "hangs");
        this.saves = join(folder, "saves");
        this.write("a", text());
        this.write("b", text());
        writeFileSync(join(folder, "package"), "1");
        this.build();
    }

    path(name) { return join(this.folder, this.is.files[name]); }

    write(name, text) {
        mkdirSync(dirname(this.path(name)), { recursive: true });
        writeFileSync(this.path(name), text);
    }

    get source() { return this.engine === "unity" ? this.folder : dirname(this.path("a")); }
    get flags() { return [...(this.engine === "unity" ? ["--assets", "Assets"] : []), "--package", join(this.folder, "package"), "--hangs", this.hangs]; }

    /** Saved as the next of the project's builds runs, once that has read its sources. */
    saveMeanwhile(name, text) { writeFileSync(this.saves, `${this.path(name)}\n${text}`); }

    /** The editor's own build of the project, of which this gives the simulation. */
    build() {
        this.make();
        this.built();
        return this.identity;
    }

    make() {
        const kind = this.engine === "web" ? "web" : "unity", out = join(this.folder, this.is.out);
        const from = this.engine === "unity" ? join(this.folder, "Assets") : this.source;
        const made = spawnSync(bench, [kind, from, "-o", out, "--dev", "--saves", this.saves, ...this.flags.filter((f, i, all) => f !== "--hangs" && all[i - 1] !== "--hangs")],
            { cwd: this.folder, env, encoding: "utf8", windowsHide: true });
        assert.equal(made.status, 0, `the project builds: ${made.stderr}`);
        this.identity = this.engine === "web" ? /simulation: "(\w{64})"/.exec(readFileSync(join(out, "game.js"), "utf8"))[1]
            : /"(\w{64})"/.exec(readFileSync(join(out, "gen", "game_identity.c"), "utf8"))[1];
    }

    built() { this.tell("built", this.source, join(this.folder, this.is.out), ...this.flags); }

    save(name, text) {
        this.write(name, text);
        return this.build();
    }

    tell(...fields) { this.tool?.stdin.write(`\t${fields.join("\t")}\n`); }

    start() {
        if (this.tool) return this.tool;
        const always = this.engine === "unity" ? [] : ["--always", this.always];
        this.tool = lines(spawn(purr, ["edits", this.home, `--${this.engine}`, "--builder", bench, ...always, ...this.args],
            { cwd: this.folder, env, windowsHide: true }), line => {
            const [match, ...rest] = line.split("\t");
            if (match) this.matches.get(match).told(rest.join("\t"));
            else this.asked.push(rest.join("\t"));
        });
        this.starting?.(); // What the person does before it has read a line
        this.built();
        return this.tool;
    }

    answer(what) { this.tell("answer", what); }

    async stop() {
        const { tool } = this;
        this.tool = null;
        tool?.stdin.end();
        return tool?.ended;
    }
}

/** A player's end of a match: their game, which a machine's editor plays. */
class Player {
    constructor(match, number, machine) {
        Object.assign(this, { match, number, machine, name: `${match.name}-${number}`, heard: [], runs: match.first });
        machine.matches.set(this.name, this);
    }

    say(line) { this.match.program.stdin.write(`${this.number}\t${line}\n`); }
    tool(line) { this.machine.start().stdin.write(`${this.name}\t${line}\n`); }

    // From the match
    game(line) {
        if (/^in\t/.test(line)) this.runs = line.slice(3);
        if (/^(here|gone|in)\b/.test(line)) this.heard.push(line);
        else this.tool(line);
    }

    // From `purr edits`
    told(line) {
        this.heard.push(line);
        const [what, identity, folder] = line.split("\t");
        const page = this.machine.engine === "web";
        if (["share", "say", "look"].includes(what) || (what === "from" && !page)) this.say(line);
        if (what === "load") {
            const all = existsSync(folder) ? readdirSync(folder).sort() : [];
            assert.deepEqual(all.filter(f => f !== ".built-of"), ["game-1.pack", "game-1a.wasm", "game.js", "purr-1a.js"], "a page's build is all there");
            assert.equal(/simulation: "(\w{64})"/.exec(readFileSync(join(folder, "game.js"), "utf8"))[1], identity, "...and is the one it's told");
            this.tool(this.cantLoad ? `unloaded\t${identity}\t${this.cantLoad}` : `loaded\t${identity}`);
        }
        if (what === "swap") this.say(line + (this.leavesAtSwap ? `\n${this.number}\tleave` : "")); // Before the next page has a frame
    }

    /** The first of its lines from `mark` on that is one like this. */
    hears(like, seconds) {
        const found = () => this.heard.slice(this.mark ?? 0).find(line => like.test(line));
        return until(() => `${this.name} never heard ${like}, but:\n${this.heard.slice(this.mark ?? 0).join("\n").slice(0, 6000)}\n${this.machine.tool?.said ?? ""}${this.match.program.said}`,
            found, seconds);
    }

    get asked() { return this.machine.engine === "web" ? this.heard.filter(l => l.startsWith("ask\t")) : this.machine.asked.filter(l => l.startsWith("ask\t")); }
    async answers(what) {
        await until(`${this.name} is asked`, () => this.asked.length);
        if (this.machine.engine === "web") this.tool(`answer\t${what}`);
        else this.machine.answer(what);
    }
}

let matches = 0;
class Match {
    constructor(kind, machines) {
        this.name = `match${++matches}`;
        this.kind = kind;
        this.first = machines[0].identity;
        for (const { identity } of machines) assert.equal(identity, this.first, "a match lets in only what runs the same");
        this.players = machines.map((machine, i) => new Player(this, i, machine));
        this.program = lines(spawn(bench, ["match", kind, String(machines.length), this.first], { env, windowsHide: true }), line => {
            this.players[Number(line[0])].game(line.slice(2));
        });
    }

    async held() {
        await until(() => `everyone is in ${this.name}: ${this.players.map(p => p.heard.join(" | ")).join("\n")}\n${this.program.said}`,
            () => this.players.every(p => p.heard.some(l => l.startsWith("share\t"))));
        for (const p of this.players) if (p.machine.engine !== "web") await p.hears(/^from\t./);
        return this;
    }

    /** Everyone's game runs this. */
    async runs(identity, seconds) {
        await until(() => `everyone runs ${identity.slice(0, 8)}:\n${this.players.map(p => `${p.name} runs ${p.runs.slice(0, 8)}\n  ${p.heard.join("\n  ").slice(0, 5000)}\n${p.machine.tool?.said ?? ""}`).join("\n")}${this.program.said}`,
            () => this.players.every(p => p.runs === identity), seconds);
    }

    async end() {
        this.program.stdin.end();
        await this.program.ended;
        for (const p of this.players) if (p.machine.tool) p.tool("over");
    }
}

// ---- What happens ----

const scenarios = [];
const HOSTED = Object.keys(ENGINES), ROOMS = ["unity", "godot", "unreal"]; // A page's next build is another program, which can't go on in a room
const scenario = (name, engines, run) => { for (const engine of engines) scenarios.push({ name: `${engine}: ${name}`, engine, run }); };
const warned = (...players) => players.flatMap(p => p.heard.filter(l => l.startsWith("warn\t")));

scenario("the host's edit goes in on every machine, once each person said yes", HOSTED, async machine => {
    const host = machine(), guest = machine();
    const match = await new Match("hosted", [host, guest]).held(), [one, two] = match.players;
    const second = host.save("a", text({ 2: "line two" }));
    await until("the guest is asked", () => two.asked.length);
    assert.match(two.asked[0], /^ask\tThe host's edits\tThe host changed the game's code\. Run their edits on this machine\?\tOnly accept .*\tThis match\tAlways in this project\tNo\t/);
    await one.hears(/^note\tWaiting for Player 2 to accept your edits/);
    assert.equal(one.runs, match.first, "it waits for everyone");
    await two.answers("yes");
    await match.runs(second);
    await one.hears(/^note\tYour edit is in the match/);
    await two.hears(/^note\tThe host's edit is in the match/);
    // The next asks nobody, one after it is taken in too, and one that's undone goes back
    const third = host.save("b", text({ 5: "five" }));
    await match.runs(third);
    assert.equal(host.save("a", text()) === third, false);
    await match.runs(host.identity);
    host.save("b", text());
    await match.runs(match.first);
    assert.equal(two.asked.length, 1);
    assert.deepEqual(warned(one, two), []);
    // The guest's own aren't anyone's
    guest.save("a", text({ 1: "mine" }));
    await match.runs(host.save("b", text({ 9: "nine" })));
    assert.deepEqual(warned(one, two), []);
    await match.end();
});

scenario("an edit that isn't code inside methods waits, and its person hears why", HOSTED, async machine => {
    const host = machine(), match = await new Match("hosted", [host, machine()]).held(), [one, two] = match.players;
    const waits = async why => {
        const line = await one.hears(/^warn\t/);
        assert.equal(line, `warn\tYour edit waits and the match plays on without it: ${why}. It goes in once you are alone in the match, or in the next one.`);
        one.mark = one.heard.length;
    };
    const only = "and only the code inside methods can change while others are in the match";
    host.save("a", text({ 3: "field health" }));
    await waits(`${host.is.data}, ${only}`);
    host.write("a", text());
    host.save("more", text());
    await waits(`${host.engine === "unity" ? "Assets/More.purr" : "more.purr"} is new, ${only}`);
    rmSync(host.path("more"));
    rmSync(host.path("b"));
    host.build();
    await waits(`${host.engine === "unity" ? "Library/Purr/csharp/Player.purr" : "player.purr"} is gone, ${only}`);
    // A package's code is no file of the project's: said by every engine, which Unity's own tool didn't
    host.write("b", text());
    writeFileSync(join(host.folder, "package"), "2");
    host.build();
    await waits("a shared package's code changed, and only the project's own can while others are in the match");
    writeFileSync(join(host.folder, "package"), "1");
    const back = host.save("a", text({ 4: "four" }));
    await two.answers("yes");
    await match.runs(back);
    assert.deepEqual(warned(one, two), warned(one).slice(0, 4));
    await match.end();
});

scenario("what the engine's editor authored goes in as code does, and an asset waits", ["godot", "unreal", "web"], async machine => {
    const both = [machine(), machine()];
    for (const m of both) {
        writeFileSync(join(m.source, "animators.purrbake"), text());
        writeFileSync(join(m.source, "walk.clip"), "one");
        m.build();
    }
    const [host] = both, match = await new Match("hosted", both).held(), [one, two] = match.players;
    // Where it was made says nothing of the match, nor what C++ asks of an Animation Blueprint, with the line it's at
    writeFileSync(join(host.source, "animators.purrbake.map"), "1\tres://hero.tscn\t0\t0\n");
    if (host.engine === "unreal") writeFileSync(join(host.source, "game.asks"), "animator\tAHero\tstate\tWalk\t0\tHero.cpp:12\n");
    writeFileSync(join(host.source, "animators.purrbake"), text({ 7: "exitTime 0.5" }));
    const next = host.build();
    await two.answers("yes");
    await match.runs(next);
    assert.deepEqual(warned(one, two), []);
    writeFileSync(join(host.source, "walk.clip"), "two");
    host.build();
    assert.match(await one.hears(/^warn\t/), /walk\.clip, an asset the match reads, changed/);
    await match.end();
});

scenario("no is no until the match ends, and always asks nobody again", HOSTED, async machine => {
    const host = machine(), guest = machine();
    let match = await new Match("hosted", [host, guest]).held(), [one, two] = match.players;
    host.save("a", text({ 2: "2" }));
    await two.answers("no");
    await one.hears(/^warn\tYour edit waits and the match plays on without it: Player 2 said no to your edits/);
    assert.equal(two.runs, match.first);
    await match.end();
    guest.save("a", text({ 2: "2" })); // Pulled, to be in the next one
    match = await new Match("hosted", [host, guest]).held();
    [one, two] = match.players;
    guest.asked.length = 0;
    const next = host.save("a", text({ 2: "2", 3: "3" }));
    await until("asked again in the next", () => two.asked.length);
    await two.answers("always");
    await match.runs(next);
    await match.end();
    if (guest.engine !== "unity") assert.match(readFileSync(guest.always, "utf8"), /Delete this file to be asked again/);
    guest.asked.length = 0;
    guest.save("a", text({ 2: "2", 3: "3" }));
    match = await new Match("hosted", [host, guest]).held();
    await match.runs(host.save("a", text({ 2: "2", 3: "3", 4: "4" })));
    assert.equal(match.players[1].asked.length, 0);
    await match.end();
});

scenario("an edit saved while a build hangs takes its place, and stops all that build started", HOSTED, async machine => {
    const host = machine(), guest = machine();
    const match = await new Match("hosted", [host, guest]).held(), [one, two] = match.players;
    writeFileSync(guest.hangs, "");
    host.save("a", text({ 2: "hangs" }));
    await two.answers("yes");
    await until("the build hangs", () => existsSync(`${guest.hangs}.other`) && Number(readFileSync(`${guest.hangs}.other`, "utf8")));
    const other = Number(readFileSync(`${guest.hangs}.other`, "utf8"));
    rmSync(guest.hangs);
    await match.runs(host.save("a", text({ 2: "doesn't" })));
    await until("what the build started is stopped with it", () => !alive(other));
    assert.deepEqual(warned(one, two), []);
    await match.end();
});

scenario("a build that never ends is stopped in time for the match to hear of it, and the next one runs", HOSTED, async machine => {
    const host = machine(), guest = machine({ args: ["--limit", "1"] });
    const match = await new Match("hosted", [host, guest]).held(), [one, two] = match.players;
    writeFileSync(guest.hangs, "");
    const stopped = /^warn\tYour edit isn't taken in, .*Player 2 can't take it: the edit didn't build: it didn't end in 1 seconds and was stopped/;
    host.save("a", text({ 2: "hangs" }));
    await two.answers("yes");
    await one.hears(stopped);
    one.mark = one.heard.length;
    host.save("a", text({ 2: "hangs too" }));
    await one.hears(stopped);
    await match.end();
});

scenario("an edit that doesn't build elsewhere, or comes to another simulation, is dropped with why", HOSTED, async machine => {
    const host = machine(), guest = machine();
    const match = await new Match("hosted", [host, guest]).held(), [one, two] = match.players;
    writeFileSync(join(guest.folder, "package"), "another");
    host.save("a", text({ 2: "two" }));
    await two.answers("yes");
    await one.hears(/^warn\t.*Player 2 can't take it: the edit builds another simulation here: sync both projects/);
    await two.hears(/^warn\tThe host's edit isn't taken in/);
    assert.equal(one.runs, match.first);
    writeFileSync(join(guest.folder, "package"), "1");
    await match.runs(host.save("a", text({ 2: "three" })));
    await match.end();
});

scenario("everyone's edits go into a room, joined with what the others changed", ROOMS, async machine => {
    const all = [machine(), machine(), machine()], [a, b, c] = all;
    const match = await new Match("room", all).held(), [one, two, three] = match.players;
    const mine = a.save("a", text({ 2: "of a" }));
    await two.answers("yes");
    assert.match(two.asked[0], /^ask\tPlayers' edits\tAnother player changed the game's code\./);
    await three.answers("yes");
    await match.runs(mine);
    // Another's of the project it had: the match has both, though no project does
    const together = machine();
    together.write("a", text({ 2: "of a", 8: "of b" }));
    b.save("a", text({ 8: "of b" }));
    await one.answers("yes");
    await match.runs(together.build());
    // Two at once: one goes first, and then the other
    c.save("b", text({ 3: "of c" }));
    a.save("a", text({ 2: "of a", 11: "more of a" }));
    together.write("a", text({ 2: "of a", 8: "of b", 11: "more of a" }));
    together.write("b", text({ 3: "of c" }));
    await match.runs(together.build());
    assert.deepEqual(warned(one, two, three), []);
    // The same line of both: the last to save it has it, and is told
    c.save("a", text({ 2: "of c" }));
    await three.hears(/^warn\tYou and another player changed the same lines of (game|Rooms\.Game), and the match takes yours\. To have both, get their change/);
    together.write("a", text({ 2: "of c", 8: "of b", 11: "more of a" }));
    await match.runs(together.build());
    await match.end();
});

scenario("more than code goes into a room once everyone has it by themselves", ROOMS, async machine => {
    const all = [machine(), machine()], [a, b] = all;
    const match = await new Match("room", all).held(), [one, two] = match.players;
    const wide = a.save("b", text({ 3: "field health" }));
    await one.hears(/^warn\tYour change waits and the match plays on without it: only code inside methods is sent/);
    await two.hears(/^warn\tPlayer 1 changed more of the game than code inside methods/);
    assert.equal(b.save("b", text({ 3: "field health" })), wide);
    await match.runs(wide);
    assert.equal(one.asked.length + two.asked.length, 0, "nothing was sent");
    await match.end();
});

scenario("a room says so where only a shared package's code changed", ROOMS, async machine => {
    const all = [machine(), machine()], match = await new Match("room", all).held(), [one, two] = match.players;
    const edit = all[0].save("a", text({ 2: "of a" }));
    await two.answers("yes");
    await match.runs(edit);
    // Another's edit is in the match, and this project's files are as they were
    writeFileSync(join(all[1].folder, "package"), "2");
    all[1].build();
    await two.hears(/^warn\tYour edit waits .*: a shared package's code changed/);
    await match.end();
});

scenario("a build that starts the match over on one machine is said to both", ["godot"], async machine => {
    const host = machine(), match = await new Match("hosted", [host, machine()]).held(), [one, two] = match.players;
    host.save("a", text({ 2: "STARTS OVER" }));
    await two.answers("yes");
    await one.hears(/^warn\t.*STARTS OVER/);
    await match.end();
});

scenario("one editor's games, and another editor of the same project, take its builds with nobody asked", HOSTED, async machine => {
    const host = machine(), beside = machine({ home: host.home, folder: host.folder }), far = machine();
    const match = await new Match("hosted", [host, host, beside, far]).held(), [one, two, three, four] = match.players;
    const next = host.save("a", text({ 2: "two" }));
    await four.answers("yes");
    await match.runs(next);
    assert.equal(host.asked.length + beside.asked.length + two.asked.length + three.asked.length, 0);
    assert.equal(two.heard.concat(three.heard).filter(l => l.startsWith("say\tready")).length, 2);
    assert.deepEqual(warned(one, two, three, four), []);
    await match.end();
});

scenario("editors of a project that start together are one machine", ["unity"], async machine => {
    const { folder } = machine();
    for (let i = 0; i < 12; i++) {
        const home = join(folder, `together-${i}`), names = [];
        const tools = [0, 1, 2].map(() => lines(spawn(purr, ["edits", home, "--unity", "--builder", bench], { cwd: folder, env, windowsHide: true }),
            line => names.push(/^game\tshare\t(\w{32})\t/.exec(line)?.[1])));
        for (const tool of tools) tool.stdin.write("game\tbegin\n");
        await until(() => `each says its machine's name: ${names} ${tools.map(tool => tool.said)}`, () => names.length === tools.length);
        assert.equal(new Set(names).size, 1, names.join(" "));
        assert.equal(readdirSync(home).filter(name => name.startsWith("run-")).length, tools.length, "each has its folder still");
        for (const tool of tools) tool.stdin.end();
        for (const tool of tools) assert.equal(await tool.ended, 0, tool.said);
    }
});

// An editor starts it as Play starts, and on a busy machine it reads its first line seconds later. What the match runs is
// known by what it was built from, and not by the project's files as they are by then
scenario("a file saved after the build and before the tool is there is an edit of what the match runs", HOSTED, async machine => {
    const host = machine(), guest = machine();
    guest.write("b", text({ 7: "of the guest" })); // Before the program is started...
    host.starting = () => host.write("a", text({ 2: "two" })); // ...and before it reads its first line
    const match = await new Match("hosted", [host, guest]).held(), [one, two] = match.players;
    const next = host.build();
    await two.answers("yes");
    await match.runs(next);
    await match.runs(host.save("a", text({ 2: "two", 4: "four" })));
    assert.deepEqual(warned(one, two), []);
    await match.end();
});

scenario("a build made before the tool is there is an edit of the one the match runs", HOSTED, async machine => {
    const host = machine(), guest = machine();
    host.starting = () => {
        for (const line of ["two", "2"]) {
            host.write("a", text({ 2: line }));
            host.make();
            host.built();
        }
    };
    guest.starting = () => {
        guest.write("a", text({ 9: "of the guest" }));
        guest.make();
    };
    const match = await new Match("hosted", [host, guest]).held(), [one, two] = match.players;
    await two.answers("yes");
    await match.runs(host.identity);
    await match.runs(host.save("b", text({ 4: "four" })));
    assert.deepEqual(warned(one, two), []);
    await match.end();
});

scenario("a file saved while the build runs is no part of that build", HOSTED, async machine => {
    const host = machine(), guest = machine();
    const both = text({ 2: "two" });
    for (const m of [host, guest]) m.saveMeanwhile("a", text({ 2: "two", 5: m === host ? "of the host" : "of the guest" }));
    assert.equal(host.save("a", both), guest.save("a", both));
    const match = await new Match("hosted", [host, guest]).held(), [one, two] = match.players;
    const next = host.build();
    await two.answers("yes");
    await match.runs(next);
    // ...and while the program hears of it
    host.saveMeanwhile("b", text({ 6: "six", 7: "seven" }));
    await match.runs(host.save("b", text({ 6: "six" })));
    await match.runs(host.build());
    assert.deepEqual(warned(one, two), []);
    await match.end();
});

scenario("a build that an asset was saved during is the next one's to say", ["godot", "unreal", "web"], async machine => {
    const host = machine(), guest = machine(), asset = join(host.source, "walk.clip");
    for (const m of [host, guest]) {
        writeFileSync(join(m.source, "walk.clip"), "one");
        m.build();
    }
    const match = await new Match("hosted", [host, guest]).held(), [one, two] = match.players;
    writeFileSync(host.saves, `${asset}\none`); // The same text, which nobody knows as it's read
    const next = host.save("a", text({ 2: "two" }));
    await new Promise(done => setTimeout(done, 300));
    assert.equal(two.asked.length, 0, "it isn't known what it was made of");
    assert.equal(host.build(), next);
    await two.answers("yes");
    await match.runs(next);
    assert.deepEqual(warned(one, two), []);
    await match.end();
});

scenario("a build whose folder was deleted since is said to be unknown", HOSTED, async machine => {
    const host = machine();
    host.starting = () => {
        // (All but the program's own folder, which is in there in Unity: it has files open in that as long as it runs)
        const out = join(host.folder, host.is.out);
        for (const name of readdirSync(out)) if (join(out, name) !== host.home) rmSync(join(out, name), { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
        host.write("a", text({ 2: "two" }));
        host.write("b", text());
        host.make();
    };
    const match = await new Match("hosted", [host, machine()]).held(), [one] = match.players;
    const again = { unity: "editor didn't build what the match runs: stop Play and press it again", godot: "editor didn't build what the match runs: stop the game and play again",
        unreal: "editor didn't build what the match runs: stop Play and press it again", web: "dev server didn't build what the match runs: reload the page and start the match again" };
    assert.equal(await one.hears(/^warn\t/), `warn\tYour edit waits and the match plays on without it: this ${again[host.engine]}. It goes in once you are alone in the match, or in the next one.`);
    assert.equal(one.runs, match.first);
    await match.end();
});

scenario("an edit that's taken back goes back where the guest has built its own project since", HOSTED, async machine => {
    const host = machine(), guest = machine();
    const match = await new Match("hosted", [host, guest]).held(), [one, two] = match.players;
    guest.save("a", text({ 9: "of the guest" }));
    const next = host.save("a", text({ 2: "two" }));
    await two.answers("yes");
    await match.runs(next);
    host.save("a", text());
    await match.runs(match.first);
    assert.deepEqual(warned(one, two), []);
    await match.end();
});

// Elsewhere a file can be read whoever has it open. The project's own aren't read, so an IDE can have them as long as it likes
if (process.platform === "win32") scenario("what the build says it was made of is waited for while a virus scanner has it to itself", HOSTED, async machine => {
    const host = machine(), match = await new Match("hosted", [host, machine()]).held(), [one, two] = match.players;
    host.write("a", text({ 2: "two" }));
    host.make();
    const [source, record] = [host.path("a"), join(host.folder, host.is.out, ".built-of", "builds")].map(path => {
        const has = lines(spawn(bench, ["has", path], { env, windowsHide: true }), line => { has.has = line === "has"; });
        return has;
    });
    await until("the files are held", () => source.has && record.has);
    host.built();
    await new Promise(done => setTimeout(done, 300));
    assert.equal(two.asked.length, 0, "it is held");
    record.stdin.end();
    await two.answers("yes");
    await match.runs(host.identity);
    source.stdin.end();
    assert.deepEqual(warned(one, two), []);
    await match.end();
});

// Also at once, when the machines' tools haven't met again since a page began on its next build
scenario("whoever leaves runs their own project again, and is asked anew in the next match", HOSTED, async machine => {
    const host = machine(), guest = machine();
    const match = await new Match("hosted", [host, guest]).held(), [, two] = match.players;
    guest.save("a", text({ 7: "of the guest" }));
    const next = host.save("a", text({ 2: "two" }));
    await two.answers("yes");
    await match.runs(next);
    two.mark = two.heard.length;
    two.say("leave");
    await two.hears(/^from\t$/);
    await match.end();
});

// ...where its next page never was in the match, and whoever it is changed nothing or something of their own
for (const changed of [false, true]) {
    scenario(`whoever leaves as their page goes on in an edit runs their own project again${changed ? ", which they changed" : ""}`, ["web"], async machine => {
        const host = machine(), guest = machine();
        const match = await new Match("hosted", [host, guest]).held(), [, two] = match.players;
        if (changed) guest.save("a", text({ 7: "of the guest" }));
        const next = host.save("a", text({ 2: "two" }));
        two.leavesAtSwap = true;
        await two.answers("yes");
        await match.runs(next);
        await two.hears(/^from\t$/);
        assert(!two.heard.includes("here", two.heard.indexOf(`in\t${next}`)), "its next page was never in the match");
        await match.end();
    });
}

scenario("what an editor leaves behind goes, and so does what its build started", ["godot"], async machine => {
    const host = machine(), guest = machine();
    const match = await new Match("hosted", [host, guest]).held(), [, two] = match.players;
    const runs = () => readdirSync(guest.home).filter(name => name.startsWith("run-")).length;
    assert.equal(runs(), 1);
    writeFileSync(guest.hangs, "");
    host.save("a", text({ 2: "hangs" }));
    await two.answers("yes");
    const other = await until("the build hangs", () => existsSync(`${guest.hangs}.other`) && Number(readFileSync(`${guest.hangs}.other`, "utf8")));
    const { tool } = guest;
    guest.tool = null;
    tool.stdin.end();
    assert.equal(await tool.ended, 0);
    await until("what the build started ends", () => !alive(other));
    assert.equal(runs(), 0);
    // One that was ended without a word: the next start clears up after it
    guest.start().kill("SIGKILL");
    await guest.tool.ended;
    guest.tool = null;
    guest.start();
    await until("the last one's folder goes", () => runs() === 1);
    match.program.kill();
});

// What another machine sent, straight to the program: names it looks up and bytes it reads
scenario("nothing another machine sends is written outside the edit's folder, or read past its end", ["unity", "godot"], async machine => {
    const sender = machine(), other = machine();
    sender.write("more", text());
    sender.build();
    const heard = { from: [], to: [] };
    const beside = (m, name, to) => { m.matches.set(name, { told: line => to.push(line), heard: to }); m.start(); };
    beside(sender, "s", heard.from);
    beside(other, "o", heard.to);
    const say = (m, name, line) => m.tool.stdin.write(`${name}\t${line}\n`);
    const answer = async line => {
        const at = heard.to.length;
        say(other, "o", line);
        return until(`an answer to ${line.slice(0, 40)}`, () => heard.to.slice(at).find(l => /^say\t(ready|failed)/.test(l)));
    };
    say(sender, "s", "begin");
    say(sender, "s", `hold\t${sender.identity}\troom`);
    await until("it has the project's build", () => heard.from.some(l => l.startsWith("from\t")));
    say(other, "o", "begin");
    say(other, "o", `hold\t${other.identity}\troom`);
    const id = "ab".repeat(32);
    const unread = /^say\tfailed\tthe edit can't be read: use the same version of/;
    for (const bytes of ["AAAA", "not base64", Buffer.from("PURREDT1").toString("base64"), Buffer.alloc(3000, 0xff).toString("base64"),
        Buffer.concat([Buffer.from("PURREDT1"), Buffer.alloc(200, 0xff)]).toString("base64")]) assert.match(await answer(`build\t${id}\t${bytes}`), unread);
    // One of a file this project doesn't have
    sender.save("more", text({ 1: "changed" }));
    const offer = await until(() => `an offer: ${heard.from.join("\n").slice(0, 3000)}\n${sender.tool.said}`, () => heard.from.find(l => l.startsWith("say\toffer\t")));
    const packed = offer.split("\t")[4];
    assert.match(await answer(`build\t${id}\t${packed}`), /^say\tfailed\tthe edit changes a file this project doesn't have: sync both projects/);
    const bytes = Buffer.from(packed, "base64");
    for (let cut = 9; cut < bytes.length; cut += 7) assert.match(await answer(`build\t${id}\t${bytes.subarray(0, cut).toString("base64")}`), unread);
    for (const line of ["", "nothing", "o", "o\t", "o\tbuild", "o\tbuild\tshort", "o\tswap\tshort", "o\tsaid", "nobody\tover", "\tbuilt", "\tanswer"]) other.tool.stdin.write(line + "\n");
    assert.match(await answer(`build\t${id}\tAAAA`), unread, "it goes on");
});

// ---- Their run ----

rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
const chosen = scenarios.filter(s => s.name.includes(only)), failed = [];
let folders = 0;
async function run({ name, engine, run }) {
    const machines = [];
    const began = Date.now();
    const machine = options => {
        const m = new Machine(options?.folder ?? join(work, `machine ${++folders}`), engine, options);
        machines.push(m);
        return m;
    };
    try {
        await run(machine);
        console.log(`ok   ${name} (${((Date.now() - began) / 1000).toFixed(1)} s)`);
    } catch (error) {
        failed.push(name);
        console.log(`FAIL ${name}\n${error.stack}`);
    } finally {
        await Promise.all(machines.map(m => m.stop()));
    }
}
const last = setTimeout(() => {
    console.log("FAIL it took longer than nine minutes");
    for (const program of running) program.kill();
    process.exit(1);
}, 540_000);
await Promise.all(Array.from({ length: 4 }, async () => { for (let s; (s = chosen.shift());) await run(s); }));
clearTimeout(last);
for (const program of running) program.kill();
assert.deepEqual(failed, [], `${failed.length} failed`);
rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
