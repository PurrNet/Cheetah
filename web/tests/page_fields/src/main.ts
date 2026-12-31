// A page of web/tests/page_fields.mjs: opens a room, or joins the one it's given, and says how it goes. The one that opened it holds the key.
import * as THREE from "three";
import { Session, Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import { Ghost, heard, Keys, Lamp, Player } from "./game.js";

const asked = new URLSearchParams(location.search), room = asked.get("room");
const scene = new THREE.Scene(), sim = await Simulation.load(game, { scene, relay: asked.get("relay")!, hosting: "player-hosted" });
let made = 0;
sim.models(Lamp, lamp => {
    made += 1;
    const model = new THREE.Group();
    lamp.bulb = new THREE.Object3D();
    return model.add(lamp.bulb);
});
sim.models(Ghost, () => new THREE.Mesh());
if (room) Session.join(room);
else Session.open();

const keys = new Keys();
let cycle = 0, frames = 0, most = 0, missed: number | null = null; // The ghosts that had come and gone before this page saw the match
setInterval(() => {
    sim.frame();
    const own = sim.entities(Player).find(p => p.isOwner), lamp = sim.entities(Lamp)[0];
    const ghosts = sim.entities(Ghost).length, ghostsMade = sim.entities(Player).reduce((all, p) => all + p.ghosts, 0);
    if (lamp) missed ??= ghostsMade - ghosts;
    if (!room && own) { // Lets go just before the 20th tick, and each third time only after it
        const until = cycle % 3 === 2 ? 26 : 16;
        if (keys.held && own.held >= until) {
            keys.held = false;
            cycle += 1;
        } else if (!keys.held && own.held === 0 && frames % 40 === 0) keys.held = true;
        sim.setInput(keys);
    }
    frames += 1;
    most = Math.max(most, scene.children.length);
    if (frames % 12) return;
    (window as unknown as { report(body: unknown): void }).report({ who: room ? "joiner" : "host", ...sim.status, heard, made, most, now: scene.children.length,
        ghosts, came: ghostsMade - (missed ?? 0),
        lamp: lamp && { lit: lamp.lit, marked: !!lamp.mark, bulb: lamp.bulb?.userData.lit ?? null } });
}, 16);
