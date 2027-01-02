// The game as it was, in the real Phaser, tick by tick with the keys that the match was played with (web/tests/port_play.mjs): a
// frame of 1/60 s at a time, by a clock of this page's own
import Phaser from "phaser";
import { Reef } from "./reef";

const CODES = ["KeyW", "KeyA", "KeyD"], STEP = 1000 / 60;

async function replay(keys: readonly number[]) {
    let now = 1_000_000;
    Date.now = performance.now = () => now;
    const game = new Phaser.Game({ type: Phaser.CANVAS, width: 640, height: 360, banner: false, physics: { default: "arcade" }, scene: Reef });
    await new Promise((ready) => game.events.once("ready", ready)); // Which has run its create(), and no update yet
    game.loop.stop();
    const places: [number, number][][] = [[], [], [], []], scores: number[] = [], taken: boolean[] = [], turns: number[] = [];
    const scene = game.scene.getScene("reef") as Reef;
    for (const held of keys) {
        CODES.forEach((code, i) => dispatchEvent(new KeyboardEvent((held >> i) & 1 ? "keydown" : "keyup", { code })));
        game.step(now += STEP, STEP);
        [[scene.fish], scene.pearls, scene.eels, [scene.crab]].forEach((all, i) => places[i]!.push(...all.map(({ x, y }): [number, number] => [x, y])));
        scores.push(scene.fish.score);
        turns.push(scene.fish.rotation);
        taken.push(...scene.pearls.map((pearl) => pearl.taken));
    }
    return { scores, taken, turns, places };
}

Object.assign(window, { replay });
