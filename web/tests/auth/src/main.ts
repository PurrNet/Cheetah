// What each page of web/tests/auth.mjs does: ?room=<code> joins it with every word, and says what it heard; with no
// room it hosts, and says what it was asked once its guest came and left twice.
import { Session, Simulation } from "@purrnet/cheetah";
import { door } from "./auth.js";
import { game } from "./game/game.js";
import { Book } from "./book.js";

const params = new URLSearchParams(location.search);
const room = params.get("room");
const say = (word: string, body: unknown) => fetch(`/said/${word}`, { method: "POST", body: JSON.stringify(body) });

async function until(what: string, test: () => boolean): Promise<void> {
    const end = performance.now() + 60000;
    while (!test()) {
        if (performance.now() > end) throw new Error(`waited 60 seconds for ${what}: ${JSON.stringify(sim.status)}`);
        await new Promise(done => setTimeout(done, 16));
    }
}

const gone: string[] = [];
Session.onDisconnected(({ reason, message }) => { gone.push(`${reason}: ${message}`); });
Session.onDisconnected(() => { gone.push("never"); })(); // Stopped at once
const sim = await Simulation.load(game, { relay: params.get("relay")!, hosting: "player-hosted", start: !room });
setInterval(() => sim.frame(), 16);
const book = () => sim.entities(Book)[0];

try {
    if (!room) {
        await until("the solo player", () => (book()?.ticks ?? 0) > 5);
        const player = sim.status.player;
        door.word = "closed";
        Session.open();
        await until("host refusal", () => gone.length > 0);
        const denied = { heard: [...gone], state: sim.status.state, room: Session.room };
        const tick = book()!.ticks;
        await until("solo continues after refusal", () => (book()?.ticks ?? 0) > tick + 5);
        door.word = "open";
        Session.open();
        await until("a room", () => Session.room !== "");
        await say("room", Session.room);
        await until("the guest to come and leave twice", () => book()?.left === 2);
        await say("host", { asked: door.asked, joined: book()!.joined, denied, samePlayer: sim.status.player === player, gone });
    } else {
        door.name = "ann";
        const heard: string[][] = [];
        for (const word of ["sesame", "crash", "none"]) {
            door.word = word;
            gone.length = 0;
            Session.join(room);
            await until(`why ${word} isn't let in`, () => gone.some(g => g.startsWith("denied")) && sim.status.state === "offline");
            heard.push([...gone]);
        }
        door.word = "open";
        const players: number[] = [];
        for (let time = 0; time < 2; time++) {
            Session.join(params.get("again") && time ? params.get("again")! : room);
            await until("to be let in", () => sim.status.state === "connected" && !sim.status.server && (book()?.ticks ?? 0) > 5);
            players.push(sim.status.player);
            await new Promise(done => setTimeout(done, 300));
            gone.length = 0;
            Session.leave();
            await until("to have left", () => sim.status.state === "offline" && gone.length > 0);
            heard.push([...gone]);
        }
        await say("guest", { heard, players });
    }
} catch (error) {
    await say("error", String(error));
}
