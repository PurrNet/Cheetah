<!-- Written by the framework's docs tool from its shared page testing.md: edit that page and write it again, not this file. -->

# Testing your game

A test plays the match as a player would: it starts the match, presses keys, lets ticks run and reads what the match
did. The match runs the same way in a test as in Play, so what a test reads is what a player gets.
The web examples use the starter's `Runner`. The other examples play [the arena shooter](shooter.md).

A web game's match runs in its page. A test plays the game the way a player does: the built page in a real browser,
with no window, real key presses, and the match read back on the page through the `Simulation` that `Simulation.load`
returned, as the page's HUD reads it. There is no separate simulator to drive from Node: the page's own loop calls
`sim.frame()`, the match ticks by the clock, and a test waits for the state it expects.

The examples use the starter's (`npm create purr`) `Runner`, one per player, moved with WASD, and
[Playwright](https://playwright.dev); any tool that drives Chrome headless works the same way.

## 1. Let the test read the match

Add a few lines to the page: the URL says what this page does, and `window.check()` gives the test plain values.

```ts
import * as THREE from "three";
import { Session } from "@purrnet/cheetah";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import { Runner } from "./runner.js";

const canvas = document.querySelector<HTMLCanvasElement>("#game")!;
const renderer = new THREE.WebGLRenderer({ canvas });
renderer.setSize(canvas.clientWidth, canvas.clientHeight, false);
const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(50, canvas.clientWidth / canvas.clientHeight, 0.1, 100);

// Test hooks: ?desync checks every tick, ?host opens a room, ?join=CODE joins one, ?relay=ws://... meets on that relay
const params = new URLSearchParams(location.search);
const relay = params.get("relay");
export const sim = await Simulation.load(game, {
    scene,
    canvas,
    start: true,                       // a match of this page's own, unless ?join joins one
    desyncCheck: params.has("desync"),
    timeTravel: { keepSeconds: 10 },   // the last ten seconds kept for time travel, from the first tick
    ...(relay ? { relay, hosting: "player-hosted" } : {}),
});
// Simulation.load handles ?host and ?join=CODE. Only a custom invite needs a manual join.
const invite = params.get("invite");
if (invite && !params.has("join") && !params.has("host")) Session.join(invite);

// What a test reads: plain values, as of the last frame
let frames = 0;
Object.assign(window, {
    // Test build only. A test can inspect an agreed past tick while frames keep running.
    sim,
    check: () => ({
        frames,
        status: sim.status,
        runners: sim.entities(Runner).map((r) => ({ x: r.position.x, z: r.position.z, mine: r.isOwner })),
        joined: Runner.joined,
    }),
});

renderer.setAnimationLoop(() => {
    sim.frame();
    frames++;
    renderer.render(scene, camera);
});
```

- `sim.entities(Runner)` gives each runner's fields, `position`, `owner` and `isOwner`, as of the last frame.
- A class's `static` fields are read through the class: `Runner.joined`.
- `sim.status` says whether this machine is in a match (`state`), which player it is (`player`, from 1), whether it is
  the host (`server`) and the room's code (`room`). Check `state` first. A connected player can
  have `reason === "left"`. Use `Session.onDisconnected` to catch a departure or a refused open,
  which can leave the host playing solo.
- `desyncCheck: true` runs every tick twice and reports a field that comes out differently as an error in the console.
  A test that fails on console errors (below) then fails on code that isn't the same on every machine.

## 2. Build and serve it

```bash
npm install -D playwright
npx playwright install chromium
```

The test starts Vite's dev server itself, the one `npm run dev` runs, which builds the game. A new project's rooms open
on that server's pages. On a built page (`npm run build`, then `vite preview`) they need a
[linked project](link-project.md) or [a relay of your own](#two-machines).

If a test calls an `@dev` command, use a debug simulation on every peer. `vite build --mode test`
sets Vite's environment, but Cheetah still defaults to a distribution build. The call can pass
TypeScript checks and then fail with “is not a function” in the browser. In the test configuration,
set `mode: "debug"` in the existing `purr({ ... })` options. Keep the normal build separate.
See [developer commands](dev.md#which-builds-have-the-console).

## 3. Drive it with real keys

`tests/play.mjs`: two machines in one room, the guest holds D, and the host sees its runner move.

```js
// node tests/play.mjs: two machines, a real key, the match checked on both
import { chromium } from "playwright";
import { createServer } from "vite";

const server = await createServer({ server: { host: "127.0.0.1", port: 4173, strictPort: true } });
await server.listen();
const url = "http://127.0.0.1:4173/";
const launch = () => chromium.launch({ args: ["--mute-audio", "--enable-unsafe-swiftshader"] });
const errors = [];

async function open(browser, query) {
    const page = await browser.newPage();
    page.on("console", (m) => { if (m.type() === "error") errors.push(m.text()); });
    page.on("pageerror", (e) => errors.push(String(e)));
    await page.goto(url + query);
    await page.waitForFunction(() => typeof window.check === "function");
    return page;
}
const read = (page) => page.evaluate(() => window.check());

// One browser per machine: a tab in the background stops its frames, and with them its input
const one = await launch(), two = await launch();
try {
    const host = await open(one, "?host&desync");
    await host.waitForFunction(() => window.check().status.room !== "", null, { timeout: 30000 });
    const code = (await read(host)).status.room;
    const guest = await open(two, `?join=${code}&desync`);
    await guest.waitForFunction(() => window.check().status.state === "connected" && !window.check().status.server, null, { timeout: 30000 });
    for (const page of [host, guest]) {
        await page.waitForFunction(() => window.check().runners.length === 2 && window.check().runners.some((r) => r.mine));
    }

    // The guest holds D for half a second: its runner goes right on both machines
    const start = (await read(guest)).runners.find((r) => r.mine).x;
    await guest.keyboard.down("KeyD");
    await guest.waitForTimeout(500);
    await guest.keyboard.up("KeyD");
    await host.waitForFunction((x) => window.check().runners.some((r) => !r.mine && r.x > x + 1), start);

    if (errors.length) throw new Error(`the pages logged errors:\n${errors.join("\n")}`);
    console.log("ok: two machines, one room, the guest's move seen by the host");
} finally {
    await one.close();
    await two.close();
    await server.close();
}
```

- **Keys** are named as `KeyboardEvent.code` names them (`KeyW`, `ArrowLeft`, `Space`, `ShiftLeft`), which is how
  the game's `devices.keyboard` reads them. A key held across frames moves for as long as it's held; a press and
  release between two frames (`page.keyboard.press("Space")`) still gives the next local sample a `down`.
  On a guest, that sample can reach the server after its tick. The press then counts a few ticks later.
  Check the result on the host as well as the guest. For a discrete request such as loading cargo, use
  an [owner-only command](commands.md) and check the boat is still at the dock when the command runs.
- **The mouse**: `page.mouse.move(x, y)`, `page.mouse.down()`, `page.mouse.up()`, in the page's pixels. The game
  reads `devices.mouse.position` on the canvas, from its bottom left.
- **Wait for state, not for time.** Ticks run by the clock, so a slow machine runs fewer frames in a second:
  `page.waitForFunction(...)` until the value is there, with a time limit, rather than a fixed sleep and a check.
- **One page alone** is a match of one player (no `?host`): enough for most of a game's rules.

## Two machines

- **One browser per machine.** Launch the browser once per machine, as above. Two tabs of one browser are two
  machines only while both are in front: a tab in the background stops `requestAnimationFrame`, so its `sim.frame()`,
  its ticks and its input stop with it.
- **The relay.** Rooms go through PurrLay, PurrNet's relay. Without a `projectKey` in `Simulation.load`, rooms
  work on the dev server's pages and a [temporary link](share-link.md) only, and the test needs the internet. A test with no internet, or of a built page with
  no project, runs a relay of its own, where matches are Player Hosted: start `npx purr-relay` (it comes with `@purrnet/vite`, and prints its address first, like
  `ws://192.168.1.20:5280`), and give both pages that address, `?host&relay=ws://...` and `?join=CODE&relay=ws://...`
  with the hooks above. With `PURR_HIDDEN=1` it listens on this machine alone and prints `ws://127.0.0.1:5280`;
  `PORT=0` gives it any free port. It only introduces players, who then connect straight to each other and can see each
  other's IP address.
- **Keep the local relay out of the game.** `relay` and `hosting: "player-hosted"` are for a test, a LAN or no
  internet. Pass them only when the page's address asks for them, as the hooks above do. Written into the game, they
  keep everyone off PurrLay: players on other networks can't join, and the match ends when its host leaves or freezes.
- **Measure the first WebRTC join separately.** Start measuring host frame intervals before opening
  the room. Keep recording while the guest joins. Some browsers pause the page the first time they
  construct an `RTCPeerConnection`. Cheetah creates and closes a temporary peer when the host
  first opens a WebRTC room. Open the room in the lobby so the pause happens before gameplay,
  even if nobody joins. Compare the first and second joins, then repeat in a fresh browser.
  Guests, offline games and PurrLay rooms skip this warmup.
- **The guest joins with the host's code**: wait until the host's `status.room` isn't empty, then open the guest with
  it. Use either `?join=CODE` or the page's own `?invite=CODE` above. A manual join can run immediately after
  load. A solo page also reports `"connected"`, so check `!status.server` on the guest. The player number can
  arrive before the owned entity. Wait for `runners.some(r => r.mine)` before reading that runner.
- **Simulate a slower connection.** Append `&latency=80&jitter=10&loss=2` to the guest URL, for example
  `?join=CODE&latency=80&jitter=10&loss=2`. Each direction adds 80 ms plus up to 10 ms at random and drops
  2% of packets on average. Start with latency alone and check `sim.status.ping` after several exchanges.
  Expect at least 160 ms of round-trip delay. Compare a confirmed tick on both pages before judging a
  mismatch. A late frame or a smoothed position alone does not tell you how often the match rolled back.
  Web's `sim.status` has no rollback counter. Log predicted and verified events separately to see
  which actions survived correction. Match events by player and action sequence number. A predicted
  milestone can repeat or disappear, so the verified list can be shorter. The difference in counts
  does not measure rollback frequency.
- **Wait for the displayed result.** A discrete finish flag can change while a float or position is still
  interpolating. For a race that stops four runners at 300 m, wait for both conditions on each page.

```js
await page.waitForFunction(() => {
    const { finished, runners } = window.check(); // expose the finish count and each distance in the hook
    return finished === 4 && runners.length === 4 && runners.every(r => Math.abs(r.distance - 300) < 0.001);
});
```

When teleporting a runner, call `this.snap()`. After a checkpoint load the entity list can be empty until the next frame,
so guard early reads with `runners[0]?.x` or wait for the runner again.

### Test a host change mid-turn

Enable [host migration](network.md#when-the-host-leaves) and start a room with just two players.
Suppose player 1 holds the amber seat and player 2 holds jade. The board clears a seat to zero on
`PlayerLeft` and keeps orders already accepted for the turn. Expose both seat numbers, the turn and
the first order in `window.check()` alongside `sim.status.server` and `sim.status.state`.

On turn 4, have amber choose tile 14. Wait for the guest to see that order on a verified tick
before the host leaves. Keep jade's move pending. On the guest, wait for the seat to clear as well
as for the connection to recover. The page can become the server before the game handles `PlayerLeft`.

```js
await guest.waitForFunction(() => {
    const { server, state, amber, jade, turn, first } = window.check();
    return server && state === "connected" && amber === 0 && jade === 2 && turn === 4 && first === 14;
});
```

Now send jade's move and check that turn 5 reflects both orders. If the game lets the remaining
player control the vacant seat, test that permission on turn 5.

### Run a relay for one test

For a project installed with npm, run this helper from the project root. Wrap the room test above in
`await withRelay(async suffix => { ... })` and append `suffix` to **both** queries in `open`, for example
`await open(one, "?host&desync" + suffix)`. Each run gets a free loopback port and stops its own relay
even when an assertion fails.

```js
import { spawn } from "node:child_process";
import { once } from "node:events";
import { createInterface } from "node:readline";

async function withRelay(play) {
    const child = spawn(process.execPath, ["node_modules/@purrnet/vite/bin/purr-relay.mjs"], {
        env: { ...process.env, PURR_HIDDEN: "1", PORT: "0" },
        stdio: ["ignore", "pipe", "inherit"], windowsHide: true
    });
    const lines = createInterface({ input: child.stdout });
    try {
        const [address] = await once(lines, "line", { signal: AbortSignal.timeout(10000) });
        await play("&relay=" + encodeURIComponent(address));
    } finally {
        lines.close();
        child.kill();
    }
}
```

### Join a local dedicated server

Build the page with `npm run build` and the server with `npx purr-server build --release --out server-build` from the same
project. Use the same game settings in both builds. In the relay helper above, use the address from the
first line for both browsers and for the server. Keep the server running through the last assertion.

1. Launch the executable from `server-build` with `--port 7777 --frames 120000`, setting `PURR_HIDDEN=1`
   and `PURR_RELAY` to the relay address in the child process. Choose a free UDP port. Keep room support
   enabled for browsers. For a game without an authenticator, pass `--anonymous` to the executable.
   The `npx purr-server run` wrapper adds it automatically for such games unless you pass `--no-anonymous`.
2. Read stderr until a line starts with `purr: server room`. Take the code before the semicolon.
   Fail on early exit or a startup timeout and include the server log.
3. Request a match once. Give the second browser the allocated room, including the match number.
   For an authenticated game, set up each player's credentials before joining. The server runs
   the authenticator in a separate process. Give it its own configuration there. A password set
   by the page's menu only changes that browser's copy.

```js
// Inside withRelay, with two browsers and serverCode from the server log
const first = await open(one, "?desync&join=" + encodeURIComponent(serverCode + "/0") + suffix);
await first.waitForFunction(() => {
    const { state, server, room } = window.check().status;
    return state === "connected" && !server && /\/[1-9]\d*$/.test(room);
});
const room = (await read(first)).status.room;
const second = await open(two, "?desync&join=" + encodeURIComponent(room) + suffix);
await second.waitForFunction(code => window.check().status.room === code &&
    window.check().runners.some(r => r.mine), room);
```

Check each player's private state from the other browser as soon as it joins and again after the first
command. Stop the server in `finally` and wait for it to exit before releasing the relay.
`--frames` counts passes through the server loop, including idle updates. Each pass requests a 1 ms
wait and can take longer. Use a separate wall-clock deadline for the test. The match tick rate controls
game time independently.

For a clean disconnect test, call `Session.leave()` through the page's controls and keep both pages
running. Wait for the leaving page to go offline and for the remaining player to see the roster change
from `Events.PlayerLeft`. Give each wait a timeout. Then close the first browser and reconnect with the
same credentials. Test abrupt loss separately by closing a browser without calling `Session.leave()`.

### Two players grab the same item

Two pages pressing a button together can send inputs for different ticks. Each page samples on
its own frames, and a guest's input has to reach the host. A host winning repeated races on
loopback doesn't establish a host priority rule. There's no fixed head start to give a guest.

Test the rule and the network separately.

1. In a test match, put both hands in reach of one free parcel. Have one simulated method try
   both grabs in the same tick. Check that the first successful grab sets the holder before
   the second attempt reads it. Try both orders. If the game needs another tie-breaker, gather
   both requests and choose the winner explicitly.
2. In two browsers, hold the grab button on both pages. Have the match announce the winning
   hand and parcel in an [event](events.md). Wait for the same verified result on both pages.
   Check that exactly one hand holds the parcel and the parcel names that hand. Repeat with
   guest latency and with each player pressing first. A predicted grab can be corrected.

### Compare a full-world snapshot

Enable history on both pages with `timeTravel: { keepSeconds: 10 }` in `Simulation.load` and expose
`window.sim` in the test build as above. Wait for the guest to join before choosing a tick. It can't
inspect ticks before its own history starts. If the test times out, print each page's `sim.status`
and `sim.travel` together to distinguish a failed join from missing history.

While live, `sim.travel.last` advances but `sim.travel.hash` can stay `"0000000000000000"`. Two such
values prove nothing. Pause, select the same retained tick, and require a usable hash on each page.

Wait until both pages have heard the same verified milestone, such as a delivery. Then compare a
snapshot **after** it. Pick a tick beyond both pages' current histories and wait for both pages to
record it. A tick from `Match.tick` in the event is a game clock reading. Passing it directly to
`showTick` can select the wrong snapshot, especially after [host migration](network.md#when-the-host-leaves).

```js
async function hashAt(page, tick) {
    try {
        await page.evaluate((t) => {
            const s = window.sim;
            if (t < s.travel.kept || t > s.travel.last || !s.pause() || !s.showTick(t))
                throw new Error(`Cannot inspect tick ${t} (kept ${s.travel.kept}, last ${s.travel.last})`);
        }, tick);
        const result = await page.waitForFunction((t) => {
            const { state, shown, hash } = window.sim.travel;
            return state === "paused" && shown === t && /^[0-9a-f]{16}$/.test(hash)
                && hash !== "0000000000000000" && hash;
        }, tick, { timeout: 5000 });
        return await result.jsonValue();
    } finally {
        // resume() switches the history cursor immediately. The next frame refreshes game fields.
        const frame = await page.evaluate(() => {
            if (!window.sim.travel.paused) return null;
            if (!window.sim.resume()) throw new Error("Cannot resume after inspecting a tick");
            return window.check().frames;
        });
        if (frame !== null)
            await page.waitForFunction(f => window.check().frames > f, frame, { timeout: 5000 });
    }
}

async function compare(host, guest) {
    const ends = await Promise.all([host, guest].map(page => page.evaluate(() => {
        const { state, last } = window.sim.travel;
        if (state !== "live") throw new Error(`Expected live history, got ${state}`);
        return last;
    })));
    const tick = Math.max(...ends) + 1;
    await Promise.all([host, guest].map(page => page.waitForFunction(t => {
        const { state, last } = window.sim.travel;
        return state === "live" && last >= t;
    }, tick, { timeout: 10000 })));
    const [a, b] = await Promise.all([hashAt(host, tick), hashAt(guest, tick)]);
    if (!a || a !== b) throw new Error(`Tick ${tick}: host ${a}, guest ${b}`);
}
```

For games with hidden state, check the shared fields and what each player is allowed to see instead.

### After the host leaves

With `purr({ hostMigration: true })`, the new host starts a fresh history at tick zero from
the last verified world. The world's `Match.tick` and your scores continue. A guest might start
its new history at tick 13, for example. Only compare ticks from the same handover that both
pages retain, between the larger `kept` and the smaller `last`, inclusive. Discard any tick you
picked before the handover. If the event itself matters, compare its verified payload on both
pages. The helper above checks the world slightly later.

In the Playwright script, put the following inside the `try` block after the movement check.
Use the `Runner` leave handler above so both survivors can observe the old host's removal.
Keep frames running. Detecting a closed browser can take several seconds.

```js
const three = await launch();
try {
    const late = await open(three, `?join=${code}&desync`);
    const survivors = [guest, late];
    const roster = (page, count) => page.waitForFunction(n => {
        const { status, runners } = window.check();
        return status.state === "connected" && runners.length === n && runners.some(r => r.mine);
    }, count, { timeout: 30000 });
    await Promise.all([host, ...survivors].map(page => roster(page, 3)));
    await one.close(); // Drop the host. For a graceful leave, call Session.leave() on its page instead.
    await Promise.all(survivors.map(page => roster(page, 2)));
    const roles = await Promise.all(survivors.map(read));
    if (roles.filter(r => r.status.server).length !== 1) throw new Error("Expected one new host");
    const i = roles.findIndex(r => r.status.server);
    await compare(survivors[i], survivors[1 - i]);
} finally {
    await three.close();
}
```

## What a test may run headless

You can test the game, its input, rooms on the relay, Three.js drawing and screenshots (`page.screenshot()`).
If your browser already provides WebGL, omit the software rendering flag in the example. Pass `--mute-audio`
so a test makes no sound. A test never needs a visible window, and on a machine that builds other things it shouldn't
open one.

A way to run the match from Node without a browser isn't built, nor two players on one machine: each machine is one
player.

The calls below are on `sim`, and `Simulation.load` takes two of them as options at the start (`desyncCheck` and
`timeTravel`, above).

## Find what doesn't agree: the desync check

Two machines that disagree are corrected by the server, which a player sees as a jump. The desync check runs every
tick twice and names the field that came out otherwise. A game whose simulated code is right has none. It costs time,
so turn it on to look for something, or in a test: code that isn't the same on every machine shows up there
before it shows up between two.

```ts
sim.setDesyncCheck(true);
```

## Save and restore the match

A checkpoint saves the host's world as bytes. Loading it starts a new session on this machine with that
world and the player who saved it. **Session ticks start at zero.** For example, a timer stored in the
world keeps its saved value, even if the session has only run for two ticks since loading.

```ts
const saved = sim.saveCheckpoint();          // null when it can't
// ... the match goes on ...
const restored = saved !== null && sim.loadCheckpoint(saved);
```

After a code change, the loader matches fields by name. Check the return value before testing the restored world.

For a direct connection, loading on the host ends the old connection. Test that the guest disconnects,
open the restored match again, then reconnect the guest. Compare a saved field on both machines after
the guest joins.

**One boat per player number**

Save with two players and one boat each. Load on the host and check **before reopening**.
Only the saving player is in the new session, but both boats and their owner numbers are
still in the world. The load sends no `PlayerLeft` for the absent guest. Counting boats
cannot tell you who is connected.

A new guest can get the old number, and their join has `e.rejoined` true whoever they are
([Who comes back to a saved match](saved.md#who-comes-back-to-a-saved-match)). If every join spawns a boat, both
peers can now see three boats with owners 1, 2 and 2. For shared boats that anyone in the same slot may
use, check for that slot's boat before spawning. If the guest gets a different number,
the old boat stays in the world until your game retires or reassigns it.

When number 2 joins again, check on both peers that there are two boats, one per owner,
and that boat 2 kept its saved seat. For private characters or inventory, keep the match
closed until you have removed guest control of saved objects. Verify a stable account ID
before granting control again. A reused player number cannot identify a returning person.

After `loadCheckpoint`, read fields at the next `sim.frame()`.

## Recording, replaying and going back in time

On the machine that runs the match, the runner can record every tick, show an earlier one again, and replay a
recording while it checks that each tick comes out the same: the world after each replayed tick has the hash it had
when it was played.

To pause gameplay for everyone, use the [match time scale](time-scale.md). Time Travel controls
only this machine. A guest inspecting an earlier tick can fall behind while the host keeps playing.

Compare hashes across machines only for the same verified tick of the same full world. With visibility filtering,
the server holds private state and each player can have a different world. Compare the public fields that should
agree and check separately that private data stays hidden. A zero live hash is insufficient evidence of agreement.
Pause and select a tick kept by both machines before reading the hash.

A test does it through `sim`:

```ts
sim.setTimeTravel(10);                       // keep the last ten seconds (or `timeTravel` in Simulation.load)
// ... play something ...
sim.pause();
const recording = sim.recording()!;          // the match from its start, null with nothing recorded
if (!sim.showTick(sim.travel.last)) throw new Error("Cannot select the last tick");
sim.frame();
const played = sim.travel.hash;              // the world after the last tick
if (played === "0000000000000000") throw new Error("No snapshot hash available");

sim.replay(recording);
sim.showTick(sim.travel.last);               // every tick up to it is made again and checked
sim.frame();
const travel = sim.travel;
// travel.differs: the first tick that came out otherwise, 0 for none
// travel.unreadable: the first tick this build couldn't replay, 0 for none
// travel.hash === played

sim.endReplay();                             // back to the match, paused where it was
sim.resume();
```

| Call | What it does |
|---|---|
| `sim.setTimeTravel(seconds)` | how many seconds of the latest ticks are kept, 0 for none |
| `sim.pause()`, `sim.resume()` | stops the match at its latest tick, and lets it go on. While a recording shows: stops and plays it |
| `sim.step()` | one tick on |
| `sim.showTick(tick)` | selects the world after `tick` ticks for the next frame |
| `sim.continueFromHere()` | the match goes on from the tick shown, and the ticks after it are gone |
| `sim.recording()` | the match's recording (`.purrrec`) as bytes, `null` with nothing recorded |
| `sim.replay(bytes)` | shows a recording from its first tick, paused; the match waits |
| `sim.endReplay()` | back to the match, paused where it was |

Each that returns a `boolean` returns `false` when it can't be done. `sim.travel` says where it is: `state` (`"off"`,
`"none"`, `"live"`, `"paused"` or `"replay"`), `first`, `kept`, `last`, `shown`, `hash` (the selected snapshot), and while replaying `checked`, `differs` (with `expected` and `got`), `unreadable`
and `otherBuild`. `why` says why the match can't pause, and `refused` why the last recording wasn't taken.

After `sim.showTick(tick)` succeeds, you can read `sim.travel.shown` and `sim.travel.hash` immediately.
Fields on objects returned by `sim.entities(...)` still describe the previous frame. Keep the match paused
and let the page run its next `sim.frame()` before checking those fields. If your test drives the frame
loop itself, call `sim.frame()` once. In a browser test, waiting only for `sim.travel.shown === tick`
can return before the page displays the selected state.

### Continue from an earlier tick

Continuing cuts off later history and resumes play from the selected world. The server keeps counting
ticks it has already processed. The verified tick can therefore be ahead of the latest tick in the
history, even in a solo test. Use the history's own range when selecting a snapshot.

When the host continues from an earlier tick, guests receive the replacement world and start a new
history there. If both machines see the whole world, compare hashes at the same history tick after
the jump, once both machines have confirmed it.

For a two-peer race test, have the host cut back to before the finish. Wait for the connected
guest to show the unfinished race before finishing again. Check that each peer shows one trophy
even if its verified handler has run twice. Rejoin from a fresh client and check the trophy in
match state without waiting for a past event. If the players have different visibility, compare
the public result and check each player's private fields separately.

To test this without exporting a recording, start a solo match with history enabled from the start.
Use a section with no player input or commands.

1. Pause at history tick 295. Show tick 270, wait for that snapshot and save its nonzero hash.
2. Show tick 175, wait for it to appear and continue from there. Check that the old future is gone.
3. When the history reaches 295 again, pause and compare the hash at 270. With identical inputs and
   no intervening edits it should match. The server can now report verified tick 415 because it also
   processed the 120 discarded ticks.

With players of other machines in the match, pausing stops only what this machine shows: the match goes on behind it,
and resuming shows its latest tick.

While it does, `background` is true.
