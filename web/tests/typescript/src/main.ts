// The page test (web/tests/typescript.mjs): the game's simulated class, as the page has it. Its objects stand for the
// match's entities and read their fields live; a @command method sends the command; a @view runs each frame with the
// model, keeping @local fields; statics read the match's; what's simulated code's is refused on the page.
import { Terrain } from "./terrain.js";
import { Group, Scene } from "three";
import { Input, PurrError, Session, Vec2, Vec3, Workers } from "@purrnet/cheetah";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import { Aim, Ball, Board, Hit, overlay, Seat, seen, Spark, Stride } from "./ball.js";
import { Thinker, thoughts } from "./thinker.js";
import { Doze, Flight, type Dream } from "./dreams.js";
import { Dreamer, dreamt } from "./dreamer.js";
import { Locker, lockerSeen, type Thing } from "./locker.js";
import { Blade, Forge, forged } from "./forge.js";
import { Cat, Dog, Pet, petSeen, Puppy } from "./pets.js";

declare const __TEST_DEV__: boolean;
const post = (path: string, body: string) => fetch(path, { method: "POST", body });
const log = (line: string) => post("/log", line);
let over = false;
async function end(code: number, line: string) {
    if (over) return;
    over = true;
    await log(line);
    await post("/result", String(code));
}
function check(what: string, ok: boolean, detail = "") {
    if (!ok) throw new Error(`${what}${detail ? `: ${detail}` : ""}`);
    void log(`ok: ${what}`);
}
/** A refusal, with its code, whose message names `named` (the source's class, which the built page's minifier renamed). */
function refused(what: string, code: string, run: () => unknown, named = "") {
    try {
        run();
    } catch (e) {
        check(`${what} is refused (${code})`, e instanceof PurrError && e.code === code
            && (e as Error).message.includes(named), String(e));
        void log(`   ${(e as Error).message}`);
        return;
    }
    check(`${what} is refused`, false, "it wasn't");
}

const storage = "cheetah.console.v1:" + location.pathname + ":" + game.name;
if (__TEST_DEV__) localStorage.setItem(storage, "F8 givePoints 77\nF9 setFov 22*3");
const xs = new Float32Array([0.25, -2, 1]);
Terrain.scale(xs, 2);
Terrain.scale(new Float32Array(), 3);
check("native before a match", xs.join() === "0.5,-4,2");
const ints = new Int32Array(3);
check("overlapping native buffers", Terrain.touch(ints, ints.subarray(1)) === 17 && ints[1] === 17);
refused("wrong native buffer", "PWB0020", () => Terrain.scale(ints as unknown as Float32Array, 2), "Terrain");
const scene = new Scene();
const original = [1.5, 2, 4];
const cancelled = Workers.start(Terrain.sum, {}, original);
cancelled.cancel();
const summed = Workers.start(Terrain.sum, { priority: "urgent" }, original);
original[0] = 100;
check("compiled worker before a match", await summed === 7.5);
const pending = Terrain.sum([10.25, 4]);
const told: string[] = [];
const sim = await Simulation.load(game, { scene, start: true, timeTravel: { keepSeconds: 10 }, correctionSmoothing: 0.5,
    printErr: line => { told.push(line); console.error(line); } });
sim.correctionSmoothing = -1;
check("a correction smoothing that can't be is said by the match itself", told.some(line => line.includes("can't be -1, so it stays 0.5")));
sim.correctionSmoothing = 1;
refused("a limit for late joiners that have none", "PWB0010", () => { sim.lateJoinLimit = 60; }, "lateJoiners is the game's own setting");
sim.lateJoiners = "checked";
sim.lateJoinLimit = 60;
sim.lateJoiners = "always-checked";
check("how late joiners get the match, set while it runs", sim.lateJoiners === "always-checked" && sim.lateJoinLimit === 60);
check("independent result survives starting a match", await pending === 14.25);
const models: Group[] = [];
let given: unknown = null;
sim.models(Thinker, () => new Group());
sim.models(Dreamer, () => new Group());
sim.models(Locker, () => new Group());
sim.models(Ball, (ball) => {
    given = ball;
    const model = new Group();
    models.push(model);
    return model;
});
sim.models(Pet, () => new Group());
let framed = 0;
async function frames(what: string, until: () => boolean, most = 600) {
    for (let i = 0; i < most; i++) {
        sim.frame();
        framed += 1;
        if (until()) return;
        await new Promise(next => requestAnimationFrame(next));
    }
    throw new Error(`${what}: not in ${most} frames`);
}

try {
    await frames("the ball is spawned", () => sim.entities(Ball).length === 1);
    const ball = sim.entities(Ball)[0]!;
    const thinker = sim.entities(Thinker)[0]!;
    await frames("the match changed the objects of a plain class it keeps", () => thinker.ticks === 9 && thoughts.sent.length === 1);
    check("a plain class's objects in the match: two fields, a list's and a Map's", thinker.swings === 5
        && thinker.left.changes === 2 && thinker.right.changes === 1 && thinker.more[0]!.changes === 2 && thinker.named.get("gone")!.changes === 3,
        JSON.stringify([thinker.swings, thinker.left, thinker.right, thinker.more, [...thinker.named]]));
    check("the page reads them with their methods", thinker.left.said() === "left is calm after 2" && !thinker.right.cross
        && thinker.more[0]!.said() === "first is calm after 2" && thinker.named.get("gone")!.said() === "kept is calm after 3", thinker.left.said());
    await frames("a plain class's getter reads a # field of the match's", () => thinker.left.heat === 0.5 && thinker.right.heat === 0.5); // (A page's fractions go there from tick to tick)
    check("a simulated class's getters on the page, and what a View reads of one is as it was at its line", thinker.done && thinker.most === 9 && Thinker.kinds === 3
        && thoughts.left === "9 of 9, 9", JSON.stringify([thinker.done, thinker.most, thoughts]));
    check("a reference that is undefined until it's set is so for the page", thinker.rival === thinker && thinker.absent === undefined
        && typeof thinker.rival !== "undefined", JSON.stringify([thinker.rival === thinker, thinker.absent === undefined]));
    const loose = thinker as unknown as Record<string, unknown>; // (By its type it's refused as it's built: PTS0007)
    refused("a getter that changes the match", "PWB0015", () => loose.next, "can't read Thinker's next");
    refused("a setter that does", "PWB0015", () => { loose.most = 3; }, "can't set Thinker's most");
    check("so do a @view and a View(() => ...)", thoughts.shown === "left is calm after 2, right is calm after 1"
        && thoughts.sent[0] === "left is calm after 2", JSON.stringify(thoughts));
    const warm = { between: 0, wrong: 0 };
    await frames("a field's decimals are shown between two ticks", () => {
        const now = thinker.more[0]!.warmth, shown = thinker.left.warmth;
        if (shown < now && shown > now - 1) warm.between++;
        if (shown > now || shown < now - 1 || now % 1 !== 0 || thinker.named.get("gone")!.warmth !== now) warm.wrong++;
        return warm.between >= 10;
    });
    check("...and those in a list and a Map are the last tick's", warm.wrong === 0, JSON.stringify([warm, thinker.left, thinker.more, [...thinker.named]]));
    const dreamer = sim.entities(Dreamer)[0]!;
    await frames("the match ran the states of a base class", () => dreamer.ticks === 9 && dreamt.sent.length === 2);
    const [doze, flight] = dreamer.all as [Doze, Flight], last = dreamer.named.get("last")!;
    check("each is run by its own class's methods, and null by none", dreamer.dream === null && dreamer.ends === 11
        && dreamt.sent.join() === "flying at 2, 2 in, 1 beats,awake", JSON.stringify([dreamer.ends, dreamt.sent]));
    check("the page reads each as one of its class, with the fields it has", dreamer.kept instanceof Flight && doze instanceof Doze && !(doze instanceof Flight)
        && Object.keys(doze).join() === "age" && flight instanceof Flight && flight.age === 80 && last instanceof Flight && last.speed === 2 && last.at.y === 9,
        JSON.stringify([dreamer.kept, dreamer.all, last]));
    check("...and with its methods, in a @view too", doze.said() === "9 in" && doze.depth === 1 && flight.said() === "flying at 0, 80 in, 0 beats"
        && dreamt.shown === "awake/flying at 5, 9 in, 0 beats!", JSON.stringify([doze.said(), flight.said(), dreamt.shown]));
    dreamer.tell(new Flight(new Vec3(1, 2, 3), 3));
    await frames("a command took one the page made", () => dreamer.told !== null);
    check("a command is given one of its class", dreamer.told instanceof Flight && dreamer.told.age === 100 && dreamer.told.speed === 3 && dreamer.told.at.z === 3,
        JSON.stringify(dreamer.told));
    dreamer.tell(new Doze());
    await frames("...and one of another", () => dreamer.told instanceof Doze);
    check("...with nothing of the last one", dreamer.told!.age === 1000 && Object.keys(dreamer.told!).join() === "age", JSON.stringify(dreamer.told));
    dreamer.tell(null);
    await frames("...and null", () => dreamer.told === null);
    refused("...and refuses what is of none", "PWB0013", () => dreamer.tell({ age: 1, depth: 1 } as Dream), "Dream");
    // What may be missing: undefined where its type says so, and null where it says null
    const locker = sim.entities(Locker)[0]!;
    const same = (a: unknown[], b: unknown[]) => a.length === b.length && a.every((x, i) => x === b[i]);
    const shown = (all: unknown[]) => all.map(String).join();
    check("a field with no value is undefined or null, as its type says", same([locker.best, locker.none, locker.held, locker.other, locker.friend, Locker.opened, Locker.last],
        [undefined, null, undefined, undefined, null, undefined, null]), shown([locker.best, locker.none, locker.held, locker.other, locker.friend, Locker.opened, Locker.last]));
    const [key, coin] = locker.things as [Thing, Thing];
    check("...and so is a struct's", same([key.count, key.from, key.by, coin.count, coin.from!.y], [undefined, null, undefined, 5, 1]), JSON.stringify(locker.things));
    check("sim.get reads the same", sim.get(locker, Locker, "best") === undefined && sim.get(locker, Locker, "none") === null);
    locker.put("rope");
    await frames("a command with values left out", () => lockerSeen.views.length === 1);
    check("a command's values left out are none, and a default is the match's", locker.said === "undefined true 2" && locker.held!.by === locker && locker.held!.count === undefined,
        `${locker.said} ${String(locker.held!.count)}`);
    check("a View copies each as its type says", same(lockerSeen.views[0]!, [undefined, null, undefined, null, undefined, null]), shown(lockerSeen.views[0]!));
    check("a @viewCall is handed each as its type says", same(lockerSeen.called[0]!, [undefined, null]) && lockerSeen.called[1]![0] === 2 && (lockerSeen.called[1]![1] as Vec3).x === 1,
        shown(lockerSeen.called.flat()));
    locker.put("rope", 4, new Vec3(1, 2, 3), 9);
    await frames("...and with all given", () => lockerSeen.views.length === 2);
    check("each value given arrives", locker.said === "4 false 9" && locker.best === 4 && locker.held!.from!.z === 3 && same(lockerSeen.changed[0]!, [undefined, 4]),
        `${locker.said} ${shown(lockerSeen.changed.flat())}`);
    locker.keep({ name: "map", from: null });
    await frames("a struct with fields left out", () => Locker.last === "map");
    check("a struct's fields may be left out", locker.held!.count === undefined && locker.held!.by === undefined && Locker.opened === 1);
    check("a static set to undefined isn't its starting value", Locker.until === undefined, String(Locker.until));
    locker.keep();
    await frames("...and the struct itself", () => Locker.last === null);
    check("...as may the whole", locker.held === undefined && Locker.opened === 2);
    let worked: unknown[] | null = null;
    void Promise.all([Locker.half(), Locker.half(8), Locker.third(null), Locker.third(4), Locker.third(4, 5)]).then(all => { worked = all; }, e => { worked = [e]; });
    await frames("workers with values left out", () => worked !== null);
    check("a @worker takes and gives none too", same(worked!, [undefined, 4, null, 12, 20]), shown(worked!));
    // What a constructor made: the match ran it
    const forge = sim.entities(Forge)[0]!;
    forge.make(4);
    await frames("a command that makes a new one", () => !!forge.blade && forged.views.length > 0);
    const blade = forge.blade!;
    check("the page has the object the constructor made", blade instanceof Blade && sim.entities(Blade).length === 1 && blade.edge === 7 && blade.keen === 6 && blade.by === 4 && blade.reach() === 3
        && blade.swings === 5, `${blade.edge} ${blade.keen} ${blade.by} ${blade.reach()} ${blade.swings}`);
    check("a View in the constructor runs once on the page", forged.views.join() === "7 4 5", forged.views.join());
    refused("new Blade(4) on the page", "PWB0015", () => new Blade(4), "make a Blade. Make it in a @simulate");
    function press(code: string, extra: KeyboardEventInit = {}) {
        window.dispatchEvent(new KeyboardEvent("keydown", { code, key: code, bubbles: true, ...extra }));
    }
    if (__TEST_DEV__) {
        check("loading a shortcut did not execute it", ball.lifted === 0);
        press("F9");
        check("a saved local shortcut works before opening the console", ball.fov === 66);
        press("F8");
        await frames("a saved shortcut works before opening the console", () => ball.lifted === 77);
    }
    press("Backquote");
    const consoleHost = Array.from(document.body.children).find(el => el.shadowRoot?.querySelector("input"));
    if (__TEST_DEV__) {
        const input = consoleHost!.shadowRoot!.querySelector("input")!;
        input.value = "unbind F9";
        press("Enter");
        input.value = "setFo";
        press("Tab");
        check("Tab completes a local command", input.value === "setFov ");
        input.value = "setFov 4*15";
        press("Enter");
        check("a local command runs synchronously", ball.fov === 60);
        input.value = 'labelHud "my label" 1';
        press("Enter");
        check("an ordinary page method ran", overlay.label === "my label");
        input.value = "unbind F8";
        press("Enter");
        input.value = "h";
        press("Tab");
        press("Tab");
        check("Tab cycles ambiguous names", input.value === "hash ");
        press("Tab", { shiftKey: true });
        check("Shift Tab cycles back", input.value === "help ");
        input.value = "giveP 20";
        input.setSelectionRange(5, 5);
        press("Tab");
        check("completion keeps the arguments", input.value === "givePoints 20" && input.selectionStart === 11);
        input.value = "giveP";
        press("Tab");
        check("Tab completes a dev command", input.value === "givePoints ");
        check("the active argument has a type", consoleHost!.shadowRoot!.querySelector("pre")!.textContent.includes("int amount"));
        input.value += "1/0";
        press("Enter");
        check("a bad value stays editable", input.value === "givePoints 1/0");
        input.value = "givePoints (5 * 3 + 2)";
        press("Enter");
        input.value = "draft";
        press("ArrowUp");
        check("the console keeps history", input.value === "givePoints (5 * 3 + 2)");
        press("ArrowDown");
        check("Down restores the draft", input.value === "draft");
        input.value = "bind F6 givePoints 6*7";
        press("Enter");
        check("the shortcut is saved for this game", localStorage.getItem(storage) === "F6 givePoints 6*7");
        press("Escape");
        await frames("the console command arrived", () => ball.lifted === 17);
        press("F6");
        await frames("a shortcut ran while the console was closed", () => ball.lifted === 42);
        press("Backquote");
        input.value = "unbind F6";
        press("Enter");
        check("unbind removes the saved shortcut", !localStorage.getItem(storage));
        press("Escape");
        ball.givePoints(0);
        await frames("calling the dev command also works", () => ball.lifted === 0);
    } else check("a release has no dev console", !consoleHost);
    check("sim.entities(Ball) gives Ball objects", ball instanceof Ball);
    check("...the one models' function was given", given === ball);
    check("its fields are the match's", ball.speed === 3 && ball.hits === 0 && ball.offset === 0.5,
        `speed ${ball.speed}, hits ${ball.hits}, offset ${ball.offset}`);
    check("it's no one's", ball.owner === 0 && !ball.isOwner && ball.alive);
    check("this machine started showing it, once (@on(Events.Shown) @local)", seen.ballShown === 1, String(seen.ballShown));
    check("static Shown binds the actual ball", seen.staticShown.length === 1 && seen.staticShown[0] === ball);
    const staticFrom = seen.staticFrames;
    const x = ball.position.x, viewed = ball.frames, from = framed;
    await frames("it rolls", () => ball.position.x > x + 0.5);
    check("its position is read live", ball.position.x > x + 0.5, `${x} to ${ball.position.x}`);
    check("the same object each frame", sim.entities(Ball)[0] === ball);
    check("static views run once per matching entity", seen.staticFrames - staticFrom === framed - from);
    check("its view ran each frame, keeping its @local field", ball.frames - viewed === framed - from && framed > from,
        `${ball.frames - viewed} views in ${framed - from} frames`);
    check("...with its model", models[0]!.userData.hits === 0 && sim.modelOf(ball) === models[0]);
    check("sim.get reads it too", sim.get(ball, Ball)?.speed === 3);
    const speed: number | undefined = sim.get(ball, Ball, "speed");
    check("...and one field by its name", speed === 3 && sim.get(ball, Ball, "sortedNames") === ball.sortedNames, String(speed));
    // @ts-expect-error A method isn't a field
    const notRead = () => sim.get(ball, Ball, "hit");
    // @ts-expect-error Nor is what every object has: ball.position
    const readFromIt = () => sim.get(ball, Ball, "position");
    for (const ask of [notRead, readFromIt]) {
        let said = "";
        try { ask(); } catch (error) { said = String(error); }
        check("sim.get refuses what isn't a field, naming those there are", said.includes("It has ") && said.includes("sim.entities(Ball)"), said);
    }
    check("a static is the match's", Ball.bounces === 0, String(Ball.bounces));
    check("@before and @after ran its methods in their order, not as written", ball.ran === 1234, String(ball.ran));
    check("Math.random() is the match's random number", ball.wobble >= 0.25 && ball.wobble < 0.75, String(ball.wobble));

    ball.hit(1);
    await frames("the command ran", () => ball.hits === 1);
    check("a @command method sends the command, and the match ran it", ball.hits === 1 && Ball.bounces === 1,
        `hits ${ball.hits}, bounces ${Ball.bounces}`);
    await frames("the view saw it", () => models[0]!.userData.hits === 1);
    check("static change receives the changed entity and both values",
        seen.changed.some(c => c.ball === ball && c.old === 0 && c.value === 1));
    check("the view sees what the match changed", models[0]!.userData.hits === 1);
    check("the event the match sent was heard here, once (@on(Hit) @local)", seen.hits.length === 1
        && seen.hits[0]!.by === 1 && seen.hits[0]!.ball === ball && seen.hits[0]!.at.y === 1, JSON.stringify(seen.hits));
    check("...as an object of its class, its fields read only", seen.hits[0] instanceof Hit && Object.isFrozen(seen.hits[0]));
    check("an event carries text", seen.hits[0]!.why === "hit 1 by a player", JSON.stringify(seen.hits[0]!.why));
    check("a View copies text and a list", seen.views[0]?.said === "hit 1 by a player!" && seen.views[0]!.ticks.length === 1
        && seen.views[0]!.ticks[0] === ball.hitTicks[0], JSON.stringify(seen.views[0] && { ...seen.views[0], ball: 0 }));
    check("a list field of the match is read on the page", ball.hitTicks.length === 1 && ball.hitTicks[0]! > 0,
        JSON.stringify(ball.hitTicks));
    // This solo match has one host from tick zero. The snapshot follows the tick that sent Hit.
    const firstHit = ball.hitTicks[0]! + 1;
    check("text of the match is read on the page", ball.name === "ball" && Ball.names.length === 1 && Ball.names[0] === "first",
        `${ball.name}, ${JSON.stringify(Ball.names)}`);
    check("a list of references reads as the page's objects", Ball.all.length === 1 && Ball.all[0] === ball,
        String(Ball.all.length));
    // Check the 20-tick Spark spawned by ball.hit(1) before running later commands/pauses that outlive it
    await frames("the spark is made", () => sim.entities(Spark).length === 1);
    check("a Spark the hit made was heard made here (@on(Events.Spawned) @local)", seen.spawned === 1, String(seen.spawned));
    check("...and shown here (@on(Events.Shown) @local)", seen.sparkShown === 1, String(seen.sparkShown));
    const spark = sim.entities(Spark)[0]!;
    await frames("the spark read the ball", () => !spark.alive || spark.left !== 0);
    check("a method of another entity's gives its value (this.ball.remaining())", spark.left === 2, String(spark.left));
    await frames("the spark is gone", () => sim.entities(Spark).length === 0);
    check("...and destroyed (@on(Events.Destroyed) @local)", seen.destroyed === 1, String(seen.destroyed));
    check("...which isn't a hiding (@on(Events.Hidden) @local not heard)", seen.sparkHidden === 0, String(seen.sparkHidden));
    check("...having called its ball's lift each of its 20 ticks, the ball's own move kept too",
        ball.lifted === 20 && ball.position.y > 1.19 && ball.position.y < 1.21 && ball.position.x > x + 0.5,
        `lifted ${ball.lifted}, at ${ball.position.x}, ${ball.position.y}`);

    ball.rename("Bällchen der Große");
    await frames("the rename ran", () => ball.name !== "ball");
    check("a command takes text, and the match's slice, length and template make the new name",
        ball.name === "Bällchen d (18)" && Ball.names.length === 2 && Ball.names[1] === "Bällchen der Große",
        `${ball.name}, ${JSON.stringify(Ball.names)}`);
    check("string[].sort() sorts ordinally", JSON.stringify(ball.sortedNames) === '["a","b","c"]',
        JSON.stringify(ball.sortedNames));
    check("a list of lists reads as one", JSON.stringify(ball.named) === '[["a","b","c"],["none"]]', JSON.stringify(ball.named));
    check("Map and Set preserve insertion order and read live on the page",
        ball.scores instanceof Map && JSON.stringify([...ball.scores.entries()]) === '[["second",2],["first",1]]'
        && ball.opened instanceof Set && JSON.stringify([...ball.opened.values()]) === '[30,10,20]',
        `scores=${JSON.stringify([...ball.scores.entries()])}, opened=${JSON.stringify([...ball.opened.values()])}`);
    check("Match.send sent a match-wide event heard in the match and on this machine",
        Ball.roundNumber === 2 && seen.rounds.length === 1 && seen.rounds[0] === 2,
        `round=${Ball.roundNumber}, seen=${JSON.stringify(seen.rounds)}`);
    check("View(() => ...) ran once, with what it read copied at its line", seen.views.length === 1
        && seen.views[0]!.left === 2 && seen.views[0]!.speed === 3 && seen.views[0]!.ball === ball
        && seen.views[0]!.kind === "first", JSON.stringify(seen.views.map(v => ({ ...v, ball: v.ball === ball }))));
    check("a @viewCall ran once on the ball's object with the call's values and its default, and a static one with none",
        seen.rang.length === 1 && seen.rang[0]!.ball === ball && seen.rang[0]!.left === 2
        && seen.rang[0]!.said === "hit 1 by a player!" && seen.rang[0]!.loud === false
        && seen.tolled.length === 1 && seen.tolled[0] === 1, JSON.stringify([seen.rang.map(r => ({ ...r, ball: r.ball === ball })), seen.tolled]));
    await frames("the server confirmed the hit", () => seen.verifiedHits.length > 0 && seen.verifiedViews.length > 0
        && seen.verifiedTolls.length > 0);
    check("@viewCall({ verified: true }) ran once the server confirmed it", seen.verifiedTolls.length === 1
        && seen.verifiedTolls[0] === 1 && seen.tolled.length === 1, JSON.stringify(seen.verifiedTolls));
    check("the hit was heard again once the server confirmed it (@on(Hit) @local @verified)",
        seen.verifiedHits.length === 1 && seen.verifiedHits[0]!.by === 1 && seen.verifiedHits[0]!.ball === ball
        && seen.verifiedHits[0]!.why === "hit 1 by a player" && seen.hits.length === 1, JSON.stringify(seen.verifiedHits));
    check("View({ verified: true }, () => ...) ran once the server confirmed it, with its copy",
        seen.verifiedViews.length === 1 && seen.verifiedViews[0] === 2 && seen.views.length === 1,
        JSON.stringify(seen.verifiedViews));

    // Ownership transfer + @withOwnership
    ball.bumpOwned(); // Ignored: ball has no owner yet
    ball.claim();
    await frames("claim gave ownership to this machine", () => ball.isOwner && ball.owner > 0);
    check("giveOwnership transferred ownership and flipped isOwner", ball.isOwner && ball.owner > 0 && ball.ownerBumps === 0,
        `owner=${ball.owner}, isOwner=${ball.isOwner}, bumps=${ball.ownerBumps}`);
    ball.bumpOwned();
    await frames("@withOwnership command ran for owner", () => ball.ownerBumps === 1);
    check("@command @withOwnership ran once owned", ball.ownerBumps === 1, String(ball.ownerBumps));

    // The input a page sets: what its owner's ticks read, the last one set till another is
    const aim = new Aim();
    check("an input's object has its declared defaults", aim.weapon === 1 && aim.yaw === 0 && !aim.fire);
    aim.yaw = 1.5;
    aim.stick = new Vec2(0.25, -1);
    aim.weapon = 7;
    aim.in = 3;
    sim.setInput(aim);
    aim.yaw = 99; // Copied as it was set
    await frames("the simulation read the input the page set", () => ball.aimWeapon === 7 && ball.aimYaw === 1.5); // (shown blended between ticks)
    check("every field is what the page set", ball.aimYaw === 1.5 && ball.aimStick.x === 0.25 && ball.aimStick.y === -1 && ball.aimIn === 3,
        JSON.stringify([ball.aimYaw, ball.aimStick, ball.aimIn]));
    check("a boolean it left false is", ball.shots === 0, String(ball.shots));
    // Pressed and let go before the next tick
    aim.yaw = 2;
    aim.fire = true;
    sim.setInput(aim);
    aim.fire = false;
    sim.setInput(aim);
    await frames("the press between two ticks got there", () => ball.shots > 0);
    for (let i = 0; i < 20; i++) { sim.frame(); framed += 1; await new Promise(next => requestAnimationFrame(next)); }
    check("...for one tick, and the rest is as last set", ball.shots === 1 && ball.aimYaw === 2, `${ball.shots} ${ball.aimYaw}`);
    // @accumulate: added to as events come, set each frame, and each in one tick
    let kept = 0;
    for (let i = 0; i < 24; i++) {
        aim.nudge = aim.nudge.add(new Vec2(1, 0)).add(new Vec2(0, -0.5));
        if (i === 9) aim.tap = true;
        sim.setInput(aim);
        if (aim.nudge.x !== 0 || aim.nudge.y !== 0 || aim.tap) kept += 1;
        sim.frame();
        framed += 1;
        await new Promise(next => requestAnimationFrame(next));
    }
    check("setInput took what added up from the page's object, and nothing else", kept === 0 && aim.yaw === 2 && aim.weapon === 7, `${kept} ${aim.yaw} ${aim.weapon}`);
    await frames("the simulation took all that added up", () => ball.nudged.x === 24 && ball.taps > 0); // (shown blended between ticks)
    for (let i = 0; i < 20; i++) { sim.frame(); framed += 1; await new Promise(next => requestAnimationFrame(next)); }
    check("...each in one tick", ball.nudged.x === 24 && ball.nudged.y === -12 && ball.taps === 1, `${ball.nudged.x} ${ball.nudged.y} ${ball.taps}`);
    // A game's other input, set apart from the first
    const stride = new Stride();
    stride.forward = 4;
    stride.hop = true;
    sim.setInput(stride);
    stride.hop = false;
    sim.setInput(stride);
    await frames("the simulation read the second input the page set", () => ball.strode === 4 && ball.hops > 0);
    check("...and setting one leaves the other as it was", ball.strodeAt === 2 && ball.aimWeapon === 7 && ball.hops === 1,
        JSON.stringify([ball.strodeAt, ball.aimWeapon, ball.hops]));
    aim.yaw = 5;
    sim.setInput(aim);
    await frames("the first is set again", () => ball.aimYaw === 5);
    check("...with the second as it was", ball.strode === 4 && ball.strodeAt === 5, JSON.stringify([ball.strode, ball.strodeAt]));
    refused("an input that isn't an object of one", "PWB0013", () => sim.setInput({ fire: true } as unknown as Aim), "new Aim()");
    refused("an input of a class outside the game", "PWB0016", () => sim.setInput(Object.create(Input.prototype) as Aim), "export class");
    refused("an input with a wrong value", "PWB0013", () => {
        const bad = new Aim();
        bad.yaw = NaN;
        sim.setInput(bad);
    }, "takes a finite number for `yaw`, not NaN");

    ball.release();
    await frames("release removed ownership", () => !ball.isOwner && ball.owner === 0);
    check("removeOwnership cleared ownership", !ball.isOwner && ball.owner === 0,
        `owner=${ball.owner}, isOwner=${ball.isOwner}`);

    // Match.timeScale + async Match.wait / Match.nextTick
    ball.setScale(0);
    ball.startWait();
    await frames("async wait reached Match.wait while paused", () => ball.waitSteps === 2);
    const pausedX = ball.position.x;
    for (let i = 0; i < 15; i++) {
        sim.frame();
        await new Promise(next => requestAnimationFrame(next));
    }
    check("Match.timeScale = 0 holds Match.deltaTime and Match.wait",
        ball.waitSteps === 2 && Math.abs(ball.position.x - pausedX) < 1e-4,
        `steps=${ball.waitSteps}, dx=${ball.position.x - pausedX}`);
    ball.setScale(1);
    await frames("Match.timeScale = 1 resumed and finished Match.wait", () => ball.waitSteps === 3);
    check("async Match.wait completed after unpausing", ball.waitSteps === 3, String(ball.waitSteps));
    await frames("this machine's player joined", () => seen.joined.length > 0);
    check("this machine's player joining was heard (a static @local)", seen.joined.length === 1 && seen.joined[0]! > 0,
        JSON.stringify(seen.joined));

    // Reef Four reads the incremented player count in the very next spawn.
    for (const side of [1, 2]) {
        ball.takeSeat();
        await frames("a seat was assigned", () => sim.entities(Seat).length === side);
        check("spawn and read-only helper see the increment", sim.entities(Seat).some(s =>
            s.side === side && s.observed === side), sim.entities(Seat).map(s => s.side + "/" + s.observed).join(", "));
        check("list growth, assignment and a mutating helper are visible", Board.last === side + 10, String(Board.last));
    }
    for (const first of [1, 2]) {
        ball.contest(first, 3 - first);
        await frames("both contenders ran", () => Seat.claims >= first);
        const seats = sim.entities(Seat);
        check("the next query sees the winning claim made through a saved handle",
            Seat.claims === first && seats.find(s => s.side === 1)?.claimedBy === first &&
            seats.find(s => s.side === 2)?.claimedBy === 0);
    }
    ball.repeat();
    await frames("both score increments ran", () => sim.entities(Board)[0]?.score === 14);
    check("the next inner iteration reads the previous write", Board.sum === 25, String(Board.sum));
    ball.countSeats();
    await frames("the nested helper visited both seats", () => sim.entities(Board)[0]?.score === 17);
    Ball.addSum(-5);
    await frames("the static command ran", () => Board.sum === 20);
    check("a static @command is called on its class", Board.sum === 20, String(Board.sum));
    check("a helper on another entity sees seats in spawn order", Board.order === 12, String(Board.order));
    check("the outer query sees the nested helper's writes", Board.observed === 1417, String(Board.observed));
    const board = sim.entities(Board)[0]!;
    check("a reference that was never set equals null", board.empty === 101 && board.kept === null, String(board.empty));
    ball.keepSeat();
    await frames("a seat is kept", () => board.empty === 10);
    check("...and one to a seat reads as its object", board.kept === sim.entities(Seat).at(-1), String(board.kept));
    ball.clearSeats();
    await frames("a helper cleared the seats", () => sim.entities(Seat).length === 0);
    await frames("the reference to the seat destroyed equals null in the match", () => board.empty === 101);
    check("...and on the page", board.kept === null, String(board.kept));
    ball.countSeats();
    await frames("the next query saw no seats", () => Board.order === 0);
    check("destroyed seats no longer score", Board.observed === 1717, String(Board.observed));

    // Classes under classes (pets.ts)
    await frames("the pets lived a while", () => sim.entities(Pet).length === 3 && sim.entities(Pet).every(p => p.ticks >= 8));
    const pets = sim.entities(Pet);
    const cat = pets.find(p => p instanceof Cat)!;
    const dog = pets.find((p): p is Dog => p instanceof Dog && !(p instanceof Puppy))!;
    const puppy = pets.find((p): p is Puppy => p instanceof Puppy)!;
    check("sim.entities(Pet) gives each pet as an object of its own class", !!cat && !!dog && !!puppy
        && pets.every(p => p instanceof Pet), String(pets.length));
    check("...the same objects sim.entities(Dog) gives, a Puppy among them", sim.entities(Dog).length === 2
        && sim.entities(Dog).includes(dog) && sim.entities(Dog).includes(puppy));
    check("the entity's class picks the body: a system a class's kind (Cat 1, Dog 2), a Puppy's override after super (23)",
        cat.ran === 1 && dog.ran === 2 && puppy.ran === 23, `${cat.ran}, ${dog.ran}, ${puppy.ran}`);
    check("a call through a reference runs the body of the entity's class (Pet's hurt for the Cat, Dog's for the Dog)",
        cat.hp === 90 && dog.hp === 80 && dog.barks === 1 && puppy.hp === 50,
        `${cat.hp}, ${dog.hp} (${dog.barks} barks), ${puppy.hp}`);
    check("instanceof asks the entity's class, and reads the Dog's field then", puppy.sawDog === 1 && dog.sawDog === -1
        && cat.sawDog === -1, `${puppy.sawDog}, ${dog.sawDog}, ${cat.sawDog}`);
    check("a reference of the class above reads as the object of the entity's class", puppy.friend === dog
        && dog.friend === cat && cat.friend === null);
    check("a static of the class above, read through a class under it", Dog.made === 3 && Pet.made === 3, String(Dog.made));
    check("Pet's @on(Events.Shown) @local was heard for the Cat, Dog's override for the Dog and the Puppy",
        petSeen.petShown === 1 && petSeen.dogShown === 2, `${petSeen.petShown}, ${petSeen.dogShown}`);
    check("Pet's @view ran for each pet, on its object", petSeen.viewed.size === 3
        && sim.modelOf(puppy)?.userData.ran === 23);
    check("a View in Pet's hurt ran for the Cat, and for the Dog through its super.hurt", petSeen.hurts.length === 2
        && petSeen.hurts.some(h => h.pet === cat && h.left === 90) && petSeen.hurts.some(h => h.pet === dog && h.left === 80),
        JSON.stringify(petSeen.hurts.map(h => h.left)));
    check("a @viewCall of Pet's ran for the Cat as Pet wrote it, and for the Dog as Dog overrides it",
        petSeen.yelps.length === 2 && petSeen.yelps.some(y => y.pet === cat && y.left === 90 && y.as === "pet")
        && petSeen.yelps.some(y => y.pet === dog && y.left === 80 && y.as === "dog"),
        JSON.stringify(petSeen.yelps.map(y => `${y.as} ${y.left}`)));
    puppy.pat();
    await frames("the pat ran", () => puppy.hp === 51);
    check("a command declared in Pet, sent for a Puppy", puppy.hp === 51, String(puppy.hp));

    refused("new Ball()", "PWB0015", () => new Ball(), "make a Ball");
    refused("setting a field of the match's", "PWB0015", () => { ball.speed = 1; }, "Ball's speed");
    refused("setting its position", "PWB0015", () => { ball.position = ball.position; });
    refused("Ball.spawn on the page", "PWB0015", () => Ball.spawn({}), "Ball.spawn");
    refused("Ball.findAll on the page", "PWB0015", () => Ball.findAll(), "sim.entities(Ball)");
    refused("destroy on the page", "PWB0015", () => ball.destroy(), "Ball.destroy()");
    refused("a static set on the page", "PWB0015", () => { Ball.bounces = 4; }, "Ball.bounces");
    refused("a command given the sender", "PWB0013", () => (ball.hit as (...a: unknown[]) => void)(1, 2), "sender?: Sender");
    refused("new Hit() on the page", "PWB0015", () => new Hit(), "Hit is");
    refused("sending an event from the page", "PWB0015", () => ball.send(Hit, { by: 1 }), "Ball.send");

    ball.hit(2);
    await frames("the ball is gone", () => sim.entities(Ball).length === 0);
    check("a destroyed entity's object says so", !ball.alive && ball.hits === undefined, `alive ${ball.alive}`);
    check("its model is gone", models[0]!.parent === null);
    check("the View of the hit that destroyed it ran, on its object", seen.views.length === 2
        && seen.views[1]!.left === 0 && seen.views[1]!.ball === ball && seen.views[1]!.kind === "more",
        JSON.stringify(seen.views.map(v => ({ left: v.left, kind: v.kind }))));
    check("its Destroyed was heard here", seen.ballGone === 1, String(seen.ballGone));
    await frames("the server confirmed the last hit", () => seen.verifiedHits.length === 2 && seen.verifiedViews.length === 2);
    check("the hit that destroyed it was heard verified too, on its object", seen.verifiedHits[1]!.by === 2
        && seen.verifiedViews[1] === 0, JSON.stringify(seen.verifiedViews));

    check("select the first hit in history", sim.pause() && sim.showTick(firstHit));
    check("selecting a tick waits for the frame to deliver events", seen.verifiedHits.length === 2);
    sim.frame();
    check("a historical frame shows the ball and delivers the verified hit again",
        sim.travel.paused && seen.ballShown === 2 && seen.verifiedHits.length === 3 && seen.verifiedHits[2]!.by === 1,
        JSON.stringify({ firstHit, shown: sim.travel.shown, appearances: seen.ballShown, hits: seen.verifiedHits.map(h => h.by) }));
    sim.frame();
    check("holding that tick does not repeat the hit", seen.verifiedHits.length === 3);
    check("return to the live match", sim.resume());
    sim.frame();
    check("the live match still has no ball", sim.entities(Ball).length === 0 && seen.verifiedHits.length === 3);

    const outcome = () => JSON.stringify(Board.outcome), gone: string[] = [];
    check("the result starts as it's declared", outcome() === '{"winner":0,"score":0,"order":[],"said":""}', outcome());
    Session.onDisconnected(({ reason }) => { gone.push(reason); });
    sim.entities(Board)[0]!.finish(41);
    await frames("the match is over", () => gone.length > 0);
    check("...because it ended", gone.join() === "ended", gone.join());
    for (let i = 0; i < 3; i++) sim.frame();
    check("the page reads the result once the match is over", outcome() === '{"winner":1,"score":41,"order":[1],"said":"won with 41"}', outcome());
    sim.close();
    if (__TEST_DEV__) {
        const panel = () => Array.from(document.body.children).find(el => el.shadowRoot?.querySelector("input")) as HTMLElement | undefined;
        const field = () => panel()!.shadowRoot!.querySelector("input")!;
        // Whether the page is left with the key, which an open console's field then types
        const typed = (code: string, repeat = false) => window.dispatchEvent(new KeyboardEvent("keydown", { code, key: code, repeat, bubbles: true, cancelable: true }));
        localStorage.setItem(storage, "F10 givePoints 5");
        const own = await Simulation.load(game, { scene, consoleKey: "F10" });
        press("Backquote");
        check("with another console key, backquote opens none", !panel());
        press("F10");
        check("...and that key does, over a shortcut saved on it", panel()?.hidden === false);
        check("...where backquote is typed", typed("Backquote"));
        field().value = "bind F10 network";
        press("Enter");
        check("...and it takes no shortcut", panel()!.shadowRoot!.querySelector("[role=log]")!.textContent.includes("F10 opens the console. Choose another key."));
        press("F10");
        check("...and closes it", panel()!.hidden);
        own.close();
        localStorage.removeItem(storage);
        const letter = await Simulation.load(game, { scene, consoleKey: "KeyC" });
        press("KeyC");
        check("a letter opens the console", panel()?.hidden === false);
        check("...without being typed while it's held", !typed("KeyC", true));
        check("...and is typed from then on", typed("KeyC") && typed("KeyC", true) && !panel()!.hidden);
        press("Escape");
        check("...with Esc to close it", panel()!.hidden);
        letter.close();
        const none = await Simulation.load(game, { scene, consoleKey: null });
        press("Backquote");
        check("no key opens no console", !panel());
        none.close();
        // @ts-expect-error A key's name in KeyboardEvent.code is Backquote
        const refusal = await Simulation.load(game, { scene, consoleKey: "`" }).then(() => "", (e: Error) => e.message);
        check("a console key that is none is refused", refusal.includes('like "F10" or "Backquote"'), refusal);
    }
    await end(0, "passed");
} catch (e) {
    await end(1, `FAILED: ${(e as Error).stack ?? e}`);
}
