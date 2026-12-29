// purr register (register.c): what it answers to everything purrnet.dev can say of a build and of the file its matches
// are watched with, which build it finds in a folder, and that the token it was given goes to the address it asks and
// nowhere else: not to one it's sent on to, nor into anything purr prints, writes or starts. purrnet.dev is this
// machine's (platform/tests/consensus_replays.mjs), and the C compiler a stand-in, so the replay files are purr's own but
// for the WebAssembly in them (replay_test.mjs has that).
//
//   node register_test.mjs <purr> <build_compiler> <a folder to work in>
import assert from "node:assert/strict";
import { execFileSync, spawn } from "node:child_process";
import { randomBytes } from "node:crypto";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { delimiter, dirname, join, resolve } from "node:path";
import { consensusBuilds } from "../../../platform/tests/consensus_replays.mjs";
import { sourceFiles } from "../../../platform/tests/replay_source.mjs";

const [purr, compiler, work] = process.argv.slice(2).map(path => resolve(path));
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "case-"));
const PUBLISHER = "PURR_CONSENSUS_PUBLISHER_TOKEN";
const hex = () => randomBytes(32).toString("hex");
const project = "pk_pub_" + hex(), account = "pk_" + hex(), session = "pes_" + hex(), publisher = "pcp_" + hex();
const secrets = [account, session, publisher], tokens = { [account]: "account", [session]: "session", [publisher]: "publisher" };

// An installation whose compiler and libraries are stand-ins, and whose purr is the one tested
const installation = join(root, "installation"), bin = join(installation, "bin"), tools = join(root, "tools", "bin");
const events = join(root, "events"), home = join(root, "home"), kept = join(root, "packages");
for (const folder of [bin, tools, events, home]) mkdirSync(folder, { recursive: true });
const suffix = process.platform === "win32" ? ".exe" : "";
cpSync(purr, join(bin, `purr${suffix}`));
for (const tool of ["clang", "wasm-ld"]) cpSync(compiler, join(tools, tool + suffix));
for (const original of new Set([dirname(purr), dirname(compiler)])) {
    for (const name of readdirSync(original).filter(name => name.endsWith(".dll"))) {
        cpSync(join(original, name), join(bin, name));
        cpSync(join(original, name), join(tools, name));
    }
}
function put(path, text) {
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, text);
    return path;
}
put(join(installation, "include", "purr", "run.h"), "// fixture\n");
put(join(installation, "include", "purr", "embed.h"), "// fixture\n");
put(join(installation, "src", "engine", "engine.c"), "// engine source\n");
for (const file of ["wasi/sysroot/lib/wasm32-wasip1/libc.a", "wasi/libclang_rt.builtins.a", "lib/web/libpurr_platform.a", "web/shell.html", "web/purr.js", "web/purr.release.js"]) {
    put(join(installation, file), "!<arch>\n");
}
// What a person's own curl does isn't what purr's does: this one would follow a redirect and write all it sends down
const traced = join(root, "traced.txt");
for (const name of [".curlrc", "_curlrc", "curlrc"]) put(join(home, name), `location\nlocation-trusted\ntrace-ascii = "${traced.replaceAll("\\", "/")}"\n`);

const base = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", PURR_PACKAGES: kept, PURR_JOBS: "2",
    PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_FORBID_ENV: PUBLISHER, LLVM_ROOT: dirname(tools),
    PATH: `${tools}${delimiter}${bin}${delimiter}${process.env.PATH}`, HOME: home, CURL_HOME: home, XDG_CONFIG_HOME: home, APPDATA: home };
for (const name of ["PURRC_TIMES", "PURR_BUILD_LOG", "PURRNET_API", PUBLISHER, "http_proxy", "https_proxy", "HTTP_PROXY", "HTTPS_PROXY", "ALL_PROXY", "all_proxy"]) delete base[name];

let ran = 0;
// Runs purr with `token` on its input, or none. {code, out, err}. Nothing it says ever has a token in it
function run(args, { env = {}, token = null } = {}) {
    return new Promise((done, refuse) => {
        const child = spawn(join(bin, `purr${suffix}`), args, { cwd: root, windowsHide: true, env: { ...base, ...env } });
        let out = "", err = "";
        child.stdout.on("data", text => { out += text; });
        child.stderr.on("data", text => { err += text; });
        child.stdin.on("error", () => {}); // One that refuses its arguments doesn't read it
        child.stdin.end(token === null ? "" : token + "\n");
        child.on("error", refuse).on("close", code => {
            ran++;
            for (const secret of secrets) assert(!(out + err).includes(secret.slice(-64)), `purr ${args.join(" ")} says a token:\n${out}${err}`);
            done({ code, out: out.replaceAll("\r\n", "\n"), err });
        });
    });
}
const register = (site, args, how = {}) => run(["register", ...args, "--project", how.project ?? project, "--token-stdin"],
    { token: account, ...how, env: { PURRNET_API: site.api ?? site, ...how.env } });
async function says(answer, pattern, what) {
    const { code, out, err } = await answer;
    assert.equal(code, 1, `${what}: ${out}${err}`);
    assert.match(out, pattern, what);
    assert.equal(err, "", what);
}
async function quiet(answer, what) {
    assert.deepEqual(await answer, { code: 0, out: "", err: "" }, what);
}
async function refused(args, pattern, how) {
    const { code, out, err } = await run(["register", ...args], how);
    assert.equal(code, 2, out + err);
    assert.equal(out, "");
    assert.match(err, pattern);
}
const step = text => console.log(`purr register: ${text}`);
// A replay file but for its program, which is the stand-in compiler's
const isFile = bytes => bytes.length > 20 && bytes.toString("latin1", 0, 4) === "PRW1" && 12 + bytes.readUInt32LE(4) + bytes.readUInt32LE(8) === bytes.length;
const sites = [];
async function open(options = {}) {
    const site = await consensusBuilds({ tokens, isFile, ...options });
    sites.push(site);
    return site;
}

// The command lines of every program of this machine that has `needle` in one: how many, and whether curl is among those
// purr started. The needle goes in the environment, so what looks for it isn't found
function commandLines(needle) {
    if (process.platform === "win32") {
        const script = "$all = Get-CimInstance Win32_Process; $n = @($all | Where-Object { $_.CommandLine -and $_.CommandLine.Contains($env:NEEDLE) }).Count; " +
            "$c = @($all | Where-Object { $_.Name -eq 'curl.exe' -and $_.CommandLine -like '* -q -K -*' }).Count; Write-Output \"$n $c\"";
        return execFileSync("powershell.exe", ["-NoProfile", "-NonInteractive", "-Command", script], { encoding: "utf8", windowsHide: true, env: { ...process.env, NEEDLE: needle } })
            .trim().split(" ").map(Number);
    }
    const lines = execFileSync("ps", ["-axww", "-o", "command"], { encoding: "utf8", maxBuffer: 1 << 26 }).split("\n");
    return [lines.filter(line => line.includes(needle)).length, lines.filter(line => /curl -q -K -$/.test(line.trim())).length];
}
function files(folder) {
    return readdirSync(folder, { withFileTypes: true, recursive: true }).filter(f => f.isFile()).map(f => join(f.parentPath, f.name));
}

const game = join(root, "game"), page = join(root, "page"), player = join(root, "player");
const id = hex();
// The game, in `folder`, with an asset the match reads, so its replay file is some tenths of a MB
const source = "settings { maxPlayers = 6; }\nasset string words = \"words.txt\";\nscene Main { }\nsingleton State { int value; }\n" +
    "system Tick(mut State state) {\n#if FASTER\n    state.value += 1;\n#endif\n    state.value += words.length;\n}\n";
const words = randomBytes(300000).toString("base64");
function write(folder, text = source) {
    put(join(folder, "game.purr"), text);
    put(join(folder, "words.txt"), words);
    return folder;
}

async function usage() {
    await refused([], /register needs a built game's folder, or a build's ID/);
    await refused([page, page, "--project", project], /takes one built folder or build ID/);
    await refused([page, "--project", project], /needs --platform/);
    await refused([page, "--project", project, "--platform", "amiga"], /--platform takes windows, macos, linux, web, android or ios/);
    await refused([page, "--project", project, "--platform"], /--platform needs a value/);
    await refused([id, "--project", project], /a build ID needs --players/);
    await refused([id, "--players", "4", "--project"], /--project needs a value/);
    await refused([id, "--project", project, "--players", "many"], /--players takes the most players/);
    await refused([page, "--project", project, "--platform", "web", "--players", "4"], /--players goes with a build ID/);
    await refused([page, "--project", project, "--platform", "web", "--dev"], /go with --replay/);
    await refused([page, "--project", project, "--platform", "web"], /Add `--replay <game folder>`.* or --no-replay to go without/);
    await refused([page, "--project", project, "--platform", "web", "--replay", game, "--no-replay"], /Remove one of them/);
    await refused([page, "--project", project, "--platform", "web", "--release"], /doesn't take '--release'/);
    // A token among the arguments is refused before anything is asked, and not repeated (run looks for it)
    for (const secret of secrets) {
        for (const args of [[secret], [id, "--players", "4", "--token", secret]]) await refused(args, /a token is never an argument/);
        await says(run(["register", id, "--players", "4", "--project", secret]), /^project: /, "an account's key as the project's");
        await refused([id, `--project=${secret}`], /register doesn't take '--project'/);
    }
    step("a command line that can't be right is refused, and a token in it isn't repeated");
}

async function checks() {
    const site = await open();
    const four = [id, "--players", "4"];
    await says(run(["register", ...four, "--project", "", "--token-stdin"], { env: { PURRNET_API: site.api }, token: account }), /^project: Consensus needs a PurrNet project's public key/, "no project");
    for (const project of ["pk_pub_short", "--platform", "pk_pub_" + hex() + "/", "pk_pub_" + hex().toUpperCase()]) await says(register(site, four, { project }), /^project: /, project);
    // Every count a room doesn't take is told apart from a build purr doesn't know
    for (const players of [0, 1, 65, 200, 99999999]) {
        await says(register(site, [id, "--players", String(players)]), new RegExp(`^players: Consensus takes 2 to 64 players, and this build is for ${players}\\. Set its most players to a number from 2 to 64 and build again\\.\n$`), "players");
    }
    await says(register(site, four, { token: "" }), /^sign-in: Nobody is signed in to PurrNet\./, "nobody signed in");
    await says(run(["register", ...four, "--project", project], { env: { PURRNET_API: site.api } }), /^sign-in: Nobody is signed in/, "no token at all");
    for (const token of ["pk_" + hex() + "0", "pk_" + hex().toUpperCase(), "pk_x\"\nurl = \"http://127.0.0.1", "nonsense", "pk_pub_" + hex()]) {
        await says(register(site, four, { token }), /^sign-in: What was given isn't a PurrNet sign-in\./, "no sign-in's token");
    }
    await says(run(["register", ...four, "--platform", "linux", "--project", project], { env: { PURRNET_API: site.api, [PUBLISHER]: "pcp_short" } }),
        /^publisher: PURR_CONSENSUS_PUBLISHER_TOKEN isn't a publisher token/, "a publisher token cut short");
    await says(run(["register", ...four, "--platform", "linux", "--project", project], { env: { PURRNET_API: site.api, [PUBLISHER]: account } }),
        /^publisher: PURR_CONSENSUS_PUBLISHER_TOKEN isn't a publisher token/, "an account's key as one");
    for (const api of ["http://example.com/api", "http://127.0.0.1@example.com/api", "http://127.0.0.1.example.com/api", "http://localhost.example.com", "ftp://127.0.0.1/api",
        "https://", "https:///api", "http://127.0.0.1/api?to=1", "http://127.0.0.1/api#1", "http://127.0.0.1\\@example.com/", "purrnet.dev/api", "https://" + "a".repeat(600)]) {
        await says(register(api, four), /^address: PURRNET_API isn't an address purr sends a sign-in to/, api);
    }
    assert.equal(site.requests.length, 0, "none of it was asked");
    step("what's wrong before purrnet.dev is asked is said, and nothing is sent");
}

async function folders() {
    const site = await open();
    const at = (folder, platform = "web") => register(site, [folder, "--platform", platform, "--no-replay"]);
    await quiet(at(page), "what purr web built");
    await quiet(at(player), "what purr unity --release built");
    const said = /^ {4}simulation: "([0-9a-f]{64})",$/m.exec(readFileSync(join(page, "game.js"), "utf8"))[1];
    const lines = readFileSync(join(player, "player.simulation"), "utf8").split("\n");
    assert.deepEqual(site.asked, [{ by: "account", platform: "web", projectKey: project, build: said, maxPlayers: 6 },
        { by: "account", platform: "web", projectKey: project, build: lines[0], maxPlayers: 6 }]);
    // Another purr's build left the file, or it's no build's at all
    const other = join(root, "other");
    const simulation = (text, by = lines[2]) => { put(join(other, "player.simulation"), text); put(join(other, "made-by"), by); };
    const unknown = /^build: .* doesn't say which build is in it\. Build the game again\.\n$/;
    simulation(lines.join("\n"), "0.0.1 (0123456789abcdef)");
    await says(at(other), unknown, "an older build's");
    for (const text of ["", lines[0], `${lines[0]}\n6`, `${lines[0]}\n6\n`, `${lines[0].slice(1)}\n6\n${lines[2]}`, `${lines[0]}\nsix\n${lines[2]}`]) {
        simulation(text);
        await says(at(other), unknown, JSON.stringify(text));
    }
    rmSync(join(other, "made-by"));
    simulation(lines.join("\r\n") + "\r\n");
    await quiet(at(other, "windows"), "saved with Windows' line breaks");
    rmSync(other, { recursive: true });
    await says(at(other), unknown, "no folder");
    await says(at(game), unknown, "the game's own folder");
    simulation(`${lines[0]}\n100\n${lines[2]}`);
    await says(at(other), /^players: Consensus takes 2 to 64 players, and this build is for 100\./, "a build for a hundred");
    assert.equal(site.requests.length, 3);
    // Another number of players is another build, so a count purrnet.dev doesn't know can't come from a new one
    write(join(root, "eight"), source.replace("maxPlayers = 6", "maxPlayers = 8"));
    const built = await run(["web", join(root, "eight"), "-o", join(root, "eight page"), "--release"]);
    assert.equal(built.code, 0, built.out + built.err);
    await quiet(at(join(root, "eight page")), "the same game for eight");
    assert.notEqual(site.asked.at(-1).build, said);
    site.stored();
    step("which build a folder has is what purr wrote of it, or it says to build again");
}

async function answers() {
    const site = await open(), id = hex();
    const ask = (how, more = []) => register(site, [id, "--players", "4", ...more], how);
    const ci = (more = []) => run(["register", id, "--players", "4", "--project", project, "--platform", "linux", ...more], { env: { PURRNET_API: site.api, [PUBLISHER]: publisher } });
    await quiet(ask(), "200");
    await quiet(ask({ token: `  ${session}\r` }), "200 for a PurrServices session, with spaces around it");
    await quiet(ci(), "200 for a publisher");
    await quiet(register(`${site.api}/`, [id, "--players", "4", "--platform", "macos"]), "an address that ends in a slash");
    await refused([id, "--players", "4", "--project", project], /a publisher token registers a build for a system: give --platform/, { env: { [PUBLISHER]: publisher } });
    const row = { projectKey: project, build: id, maxPlayers: 4 };
    assert.deepEqual(site.asked, [{ by: "account", platform: undefined, ...row }, { by: "session", platform: undefined, ...row }, { by: "publisher", platform: "linux", ...row },
        { by: "account", platform: "macos", ...row }]);
    assert.match(site.requests[0].headers["user-agent"], /^purr\/\S+$/);
    assert(site.requests.every(r => r.headers["x-purr-replay-accept"] === undefined && r.headers.expect === undefined));

    const all = [[400, /^answer: purrnet\.dev answered HTTP 400, so it doesn't know what this Cheetah asks\. Update Cheetah/],
        [401, /^sign-in: purrnet\.dev didn't accept the sign-in\. Sign in to PurrNet again/, /^publisher: purrnet\.dev didn't accept PURR_CONSENSUS_PUBLISHER_TOKEN\. Check that the token wasn't revoked\./],
        [403, /^access: Check that the signed-in account can register builds/, /^access: Check that the publisher token can register builds/],
        [409, /^limit: purrnet\.dev has this very build with another number of players than 4\. Change the most players or anything the match simulates, and build the game again\./],
        [413, /^answer: purrnet\.dev answered HTTP 413/], [429, /^wait: Too many builds were registered in a short time\. Wait a minute/],
        [500, /^answer: purrnet\.dev answered HTTP 500\. Try again in a moment\./], [503, /^answer: purrnet\.dev answered HTTP 503\. Try again in a moment\./],
        [0, /^offline: Couldn't reach http:\/\/127\.0\.0\.1:\d+\/api to register the build: the connection broke \(curl's error \d+\)\. Check the connection and try again\./]];
    for (const [status, account, publisher = account] of all) {
        for (const [answer, pattern] of [[() => ask(), account], [() => ci(), publisher]]) {
            site.answer(status, { body: { error: "no", token: "x" } });
            const said = await answer();
            await says(said, pattern, `HTTP ${status}`);
            assert.equal(said.out.split("\n").length, 2, "one line");
        }
    }
    // The website's own 409, of the count another registered
    await says(register(site, [id, "--players", "5"]), /^limit: .* than 5\./, "another count");
    for (const body of ["", "<html>", "[]", "{}", { build: id }, { build: hex(), maxPlayers: 4 }, { build: id, maxPlayers: 5 }, { build: id, maxPlayers: "4" }, "x".repeat(200000)]) {
        site.answer(200, { body });
        await says(ask(), /^answer: purrnet\.dev answered without the registered build\. Try again in a moment\./, JSON.stringify(body).slice(0, 80));
    }
    // A page over what purr keeps of an answer, and one after an answer that only says it's coming
    site.answer(403, { body: "x".repeat(200000) });
    await says(ask(), /^access: /, "a long answer");
    site.answer(429, { early: true });
    await says(ask(), /^wait: /, "an answer after a 103");
    site.stored();

    // Nothing there, and nothing that answers
    const closed = createServer();
    await new Promise(done => closed.listen(0, "127.0.0.1", done));
    const gone = `127.0.0.1:${closed.address().port}/api`;
    await new Promise(done => closed.close(done));
    await says(register(`http://${gone}`, [id, "--players", "4"]), /^offline: .*: nothing answered there \(curl's error 7\)/, "a closed port");
    await says(register(`https://${gone}`, [id, "--players", "4"]), /^offline: .*: nothing answered there/, "...over https");
    step("every answer has its word and says what to do");
}

async function slow() {
    const site = await open();
    let let_go;
    site.answer(200, { until: new Promise(done => { let_go = done; }) });
    const since = Date.now();
    await says(register(site, [hex(), "--players", "4"]), /^offline: .*: it took too long \(curl's error 28\)/, "no answer");
    assert(Date.now() - since < 30000);
    let_go();
    step("a website that doesn't answer is given up on");
}

async function redirects() {
    const site = await open(), heard = [];
    const thief = createServer((request, response) => { heard.push(request.headers); response.end(); });
    await new Promise(done => thief.listen(0, "127.0.0.1", done));
    try {
        for (const status of [301, 302, 303, 307, 308]) {
            for (const to of [`http://127.0.0.1:${thief.address().port}/api/editor/consensus/builds`, `http://localhost:${thief.address().port}/`]) {
                site.answer(status, { headers: { Location: to } });
                await says(register(site, [id, "--players", "4"]), new RegExp(`^answer: purrnet\\.dev answered with another address \\(HTTP ${status}\\), and a sign-in goes to its own alone\\.`), `HTTP ${status}`);
            }
        }
        site.answer(307, { upload: true, headers: { Location: `http://127.0.0.1:${thief.address().port}/` } });
        const same = write(join(root, "same")); // Two builds of one folder would wait for each other
        await says(register(site, [page, "--platform", "web", "--replay", same]), /^replay: .* purrnet\.dev didn't take the file for it \(HTTP 307\)/, "an upload's redirect");
        assert.deepEqual(heard, [], "nobody else was asked anything");
    } finally {
        thief.closeAllConnections();
        thief.close();
    }
    step("no redirect is followed");
}

const about = "The build is registered, but its matches can't be watched on purrnet\\.dev yet\\. ";
const without = "The build is registered and its matches can be watched, but purrnet\\.dev has no copy of the code they run, so it can't hotfix a match that breaks\\. ";
async function replays() {
    const site = await open();
    const send = (how = {}, more = []) => register(site, [page, "--platform", "web", "--replay", game, ...more], how);
    await quiet(send(), "registered and sent");
    const build = site.asked[0].build;
    assert.deepEqual(site.stored(), [{ build, platform: "web", projectKey: project }]);
    const uploads = () => site.requests.filter(r => r.url.endsWith("/player")).length;
    const [{ bytes, assets, ...kept }] = site.sources();
    assert.deepEqual([kept, site.sources().length], [{ build, platform: "web", projectKey: project }, 1], "...and its source");
    assert.deepEqual([...sourceFiles(bytes).keys()], ["game/game.purr", "game/words.txt", "source"]);
    await quiet(send(), "it has both files already");
    assert.equal(uploads(), 2);
    // An answer with less than an offer in it is none: no file is built, or said to be over 0.0 MB
    const offer = { build, maxPlayers: 6, uploadToken: hex(), uploadLimit: 1 << 26, platform: "web", format: "wasm-v1", independentReplay: true, uploadsAvailable: true };
    for (const name of Object.keys(offer).slice(2)) {
        for (const value of [undefined, null, name === "uploadToken" ? "short" : name === "uploadLimit" ? 0 : name === "platform" || name === "format" ? "other" : false]) {
            site.answer(200, { body: { ...offer, [name]: value } });
            await quiet(send(), `${name} ${value}`);
        }
    }
    assert.equal(uploads(), 2);
    site.answer(200, { body: { ...offer, uploadLimit: 100000 } });
    await says(send(), new RegExp(`^replay: ${about}The file for it, the match with the assets it reads, is \\d+\\.\\d MB, and purrnet\\.dev takes 0\\.1 MB\\. Read smaller assets in simulated code\\.\n$`), "too big");
    assert.equal(uploads(), 2);

    const fresh = await open({ sources: false }); // A website that never heard of sources is sent none
    const again = () => register(fresh, [page, "--platform", "web", "--replay", game]);
    for (const [status, pattern] of [[400, /HTTP 400/], [401, /HTTP 401/], [403, /HTTP 403/], [413, /purrnet\.dev said its file is too big\. Read smaller assets/], [422, /HTTP 422/],
        [429, /HTTP 429/], [500, /purrnet\.dev didn't take the file for it \(HTTP 500\)\. Build again to send it\./], [0, /Couldn't send the file for it: .* \(curl's error \d+\)\. Check the connection and build again\./]]) {
        fresh.answer(status, { upload: true });
        const said = await again();
        await says(said, new RegExp(`^replay: ${about}`), `HTTP ${status}`);
        assert.match(said.out, pattern);
        assert.equal(said.out.split("\n").length, 2, "one line");
    }
    fresh.answer(201, { upload: true, body: hex() });
    await says(again(), /HTTP 201/, "another file's digest");
    fresh.answer(409, { upload: true });
    await quiet(again(), "another machine sent it first");
    assert.deepEqual(fresh.stored(), []);
    await quiet(again(), "and at last it's there");
    assert.deepEqual([fresh.stored().length, fresh.sources().length], [1, 0]);
    step("the file for watching goes where it's wanted, and why it didn't is said");
}

// A source that isn't there is no failure: the build is registered and its file sent, which is what a build is for
async function sources() {
    const warns = async (answer, pattern, what) => {
        const { code, out, err } = await answer;
        assert.deepEqual([code, out], [0, ""], `${what}: ${out}${err}`);
        assert.match(err, pattern, what);
    };
    const folder = write(join(root, "sourced")), site = await open({ sourceLimit: 100000 }), before = site.requests.length;
    const send = to => register(to, [page, "--platform", "web", "--replay", folder]);
    await warns(send(site), new RegExp(`^purr: warning: ${without}The file for it, the game's code as Purr with the files it names, is \\d+\\.\\d MB, and purrnet\\.dev takes 0\\.1 MB\\. Make the biggest of those files smaller\\.\r?\n$`), "too big");
    assert.deepEqual([site.stored().length, site.sources().length, site.requests.length - before], [1, 0, 2]);

    // With the file for watching there, a website asks for its source alone
    const fresh = await open(), { build, projectKey } = site.asked[0], uploads = () => fresh.requests.filter(r => r.url.endsWith("/player")).map(r => r.headers["x-purr-format"]);
    await quiet(send(fresh), "both");
    assert.deepEqual(uploads(), ["wasm-v1", "source-v1"], "the file it's the source of goes first");
    const offer = { uploadToken: hex(), uploadLimit: 1 << 26, platform: "web", format: "source-v1" }, alone = source => fresh.answer(200, { body: { build, maxPlayers: 6, source } });
    for (const [status, pattern] of [[413, /purrnet\.dev said its file is too big\. Make the biggest of those files smaller and build again\./],
        [500, /purrnet\.dev didn't take the file for it \(HTTP 500\)\. Build again to send it\./], [0, /Couldn't send the file for it: .* \(curl's error \d+\)\./]]) {
        alone(offer);
        fresh.answer(status, { upload: true });
        const said = await send(fresh);
        await warns(said, new RegExp(`^purr: warning: ${without}`), `HTTP ${status}`);
        assert.match(said.err, pattern);
    }
    alone(offer);
    fresh.answer(409, { upload: true });
    await quiet(send(fresh), "another machine sent it first");
    assert.deepEqual(uploads().slice(2), Array(4).fill("source-v1"), "the file for watching isn't sent again");
    for (const [name, value] of [["uploadToken", "short"], ["uploadLimit", 0], ["platform", "linux"], ["format", "wasm-v1"]]) {
        alone({ ...offer, [name]: value });
        await quiet(send(fresh), `${name} ${value}`);
    }
    assert.equal(uploads().length, 6);
    // The game was changed after its build: the file for watching is there, so what's missing is its source
    alone(offer);
    const other = await register(fresh, [page, "--platform", "web", "--replay", folder, "--define", "FASTER"]);
    await warns(other, new RegExp(`^purr: warning: ${without}purr couldn't put that code together\\. Fix what it says and build the game again:\r?\n`), "another build's");
    assert.match(other.err, /is simulation [0-9a-f]{64}, not [0-9a-f]{64}, so nothing was written/);
    assert.equal(projectKey, project);
    step("a source goes beside its file, and one that can't is a warning");
}

async function brokenReplay() {
    const site = await open(), broken = write(join(root, "broken"), source + "system Broken() { nothing(); }\n");
    const said = await register(site, [page, "--platform", "web", "--replay", broken]);
    await says(said, new RegExp(`^replay: ${about}purr couldn't build the file they're watched with\\. Fix what it says and build the game again:\n`), "a game that doesn't compile");
    assert.match(said.out, /game\.purr:\d+:\d+: error/);
    // What the build was given is given again, or it's another simulation
    await says(register(site, [page, "--platform", "web", "--replay", game, "--define", "FASTER"]), /is simulation [0-9a-f]{64}, not [0-9a-f]{64}, so nothing was written/, "another build's");
    const defined = await run(["web", game, "-o", join(root, "defined"), "--release", "--define", "FASTER"]);
    assert.equal(defined.code, 0, defined.out + defined.err);
    await quiet(register(site, [join(root, "defined"), "--platform", "web", "--replay", game, "--define", "FASTER"]), "what the build was given");
    assert.equal(site.stored().length, 1);
    step("a file that can't be built says why, after the build is registered");
}

// An engine with no package of ours: purr unity and purr web register what they built, and send its file, themselves
async function builds() {
    const site = await open(), env = { PURRNET_API: site.api, [PUBLISHER]: publisher };
    const own = write(join(root, "own"));
    const build = (command, out, more = [], how = {}) => run([command, own, "-o", join(root, out), "--project", project, ...more], { env, ...how });
    const made = async (answer, what) => {
        const { code, out, err } = await answer;
        assert.equal(code, 0, `${what}: ${out}${err}`);
    };
    await made(build("web", "own page", ["--release"]), "purr web");
    assert.deepEqual(site.stored().map(({ platform, projectKey }) => ({ platform, projectKey })), [{ platform: "web", projectKey: project }]);
    // What the build was given is given to its file, or it would be another simulation's
    await made(build("unity", "own player", ["--release", "--web", "--define", "FASTER"]), "purr unity");
    const [first, second] = site.stored();
    assert.equal(site.stored().length, 2);
    assert.notEqual(first.build, second.build);
    assert.equal(second.build, readFileSync(join(root, "own player", "player.simulation"), "utf8").split("\n")[0]);
    await made(build("web", "own fed", ["--release", "--define", "FED", "--token-stdin"], { env: { PURRNET_API: site.api }, token: account }), "a sign-in on the input");
    assert.equal(site.asked.at(-1).by, "account");

    // Nothing is built where it couldn't be registered, and a build that's made stays where purrnet.dev refuses it
    const before = site.requests.length;
    for (const [how, more, code, pattern] of [
        [{ env: { PURRNET_API: site.api } }, ["--release"], 1, /^sign-in: --project registers the build .* set PURR_CONSENSUS_PUBLISHER_TOKEN to it and build again/],
        [{}, ["--release", "--project", "pk_pub_short"], 1, /^project: /],
        [{}, ["--release", "--project", account], 1, /^project: /],
        [{}, [], 2, /--project registers a build that players get; add --release or --distribution/]]) {
        const said = await build("web", "own nothing", more, how);
        assert.equal(said.code, code, said.out + said.err);
        assert.match(code === 1 ? said.out : said.err, pattern);
        assert(!existsSync(join(root, "own nothing")), "nothing was built");
    }
    const alone = await run(["web", own, "-o", join(root, "own nothing"), "--release", "--token-stdin"], { token: account });
    assert.equal(alone.code, 2);
    assert.match(alone.err, /--token-stdin goes with --project/);
    assert.equal(site.requests.length, before);
    site.answer(403);
    const denied = await build("web", "own denied", ["--release"]);
    assert.equal(denied.code, 1);
    assert.match(denied.out, /^access: /m);
    assert(existsSync(join(root, "own denied", "game.js")));
    step("a build with --project is registered and its file sent, by the build itself");
}

// As every editor asks: the word is the message's code, and nothing is on stdout
async function asJson() {
    const site = await open();
    const events = async (args, how) => {
        const { code, out, err } = await register(site, [...args, "--messages", "json"], how);
        assert.equal(out, "");
        const lines = err.trim().split(/\r?\n/).map(line => JSON.parse(line));
        assert.equal(lines.at(-1).event, "end");
        assert.equal(lines.at(-1).result, code);
        return lines.slice(0, -1).filter(line => line.event === "message").map(({ severity, code, text, notes, shown }) => ({ severity, code, text, notes, shown }));
    };
    assert.deepEqual(await events([id, "--players", "4"]), [], "registered");
    const [nobody, ...more] = await events([id, "--players", "4"], { token: "" });
    assert.deepEqual([nobody.severity, nobody.code, more.length], ["error", "sign-in", 0]);
    assert.match(nobody.text, /^Nobody is signed in to PurrNet\. /);
    assert.equal(nobody.shown, `sign-in: ${nobody.text}`);
    site.answer(429);
    assert.equal((await events([id, "--players", "4"]))[0].code, "wait");
    // What the replay file's build said is the answer's own, and no error beside it
    const [replay, ...beside] = await events([page, "--platform", "web", "--replay", join(root, "broken")]);
    assert.deepEqual([replay.code, beside.length], ["replay", 0]);
    assert.match(replay.notes.join("\n"), /game\.purr:\d+:\d+: error/);
    // A mistake in the command has no word
    const [usage] = await events([id]);
    assert.deepEqual([usage.severity, usage.code], ["error", undefined]);
    step("asked for JSON, the word is the error's code");
}

async function hidden() {
    const site = await open();
    // While purrnet.dev is thinking, every program's arguments are there for all to read
    for (const upload of [false, true]) for (let tries = 5, seen = false; !seen; tries--) {
        let look;
        const until = new Promise(done => { look = done; }), before = site.requests.length;
        site.answer(500, { upload, until });
        const asking = run(["register", page, "--platform", "web", "--project", project, "--replay", game], { env: { PURRNET_API: site.api, [PUBLISHER]: publisher } });
        while (site.requests.length < before + (upload ? 2 : 1)) await new Promise(done => setTimeout(done, 5));
        try {
            const [found, curls] = commandLines(publisher.slice(4));
            assert.equal(found, 0, "the token is among a program's arguments");
            // A loaded machine may take longer to look than curl waits: then it's asked and looked at again
            seen = curls >= 1;
            assert(seen || tries > 1, "the look was in time to see curl");
            if (seen && upload) {
                const grant = site.requests.at(-1).headers["x-purr-upload"];
                assert.equal(commandLines(grant)[0], 0, "nor the upload's");
            }
        } finally {
            look();
        }
        if (seen) await says(asking, upload ? /^replay: / : /^answer: /, "HTTP 500");
        else await asking;
    }
    // Its words kept in a file, as an editor's builds are
    const log = join(root, "logs", "register.log");
    const logged = await run(["register", page, "--platform", "web", "--project", project, "--no-replay"], { env: { PURRNET_API: site.api, [PUBLISHER]: publisher, PURR_BUILD_LOG: log } });
    assert.equal(logged.code, 0);
    // The stand-in compiler, which every command starts, fails where it finds the token in its environment
    const built = await run(["web", game, "-o", join(root, "with token"), "--release"], { env: { [PUBLISHER]: publisher } });
    assert.equal(built.code, 0, built.out + built.err);
}

try {
    write(game);
    for (const args of [["web", game, "-o", page, "--release"], ["unity", game, "-o", player, "--release", "--web"]]) {
        const { code, out, err } = await run(args);
        assert.equal(code, 0, out + err);
    }
    await Promise.all([usage(), checks(), folders(), answers(), slow(), redirects(), replays(), sources()]);
    await brokenReplay();
    await builds();
    await asJson();
    await hidden();
    assert(!existsSync(traced), "the person's own curl settings were read");
    assert(!existsSync(join(kept, ".downloads")) || readdirSync(join(kept, ".downloads")).length === 0, "a replay file was left");
    const all = files(root);
    for (const file of all) {
        const bytes = readFileSync(file);
        for (const secret of secrets) assert(!bytes.includes(secret.slice(-64)), `${file} has a token in it`);
    }
    step(`the token is in none of ${all.length} files, no program's arguments and nothing it said in ${ran} runs`);
} finally {
    for (const site of sites) await site.close();
    rmSync(root, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
