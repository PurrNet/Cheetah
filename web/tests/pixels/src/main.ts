// The game drawn by Phaser, and what web/tests/pixels.mjs asks of it: everything as the page has it
import Phaser from "phaser";
import { PurrError, Simulation } from "@purrnet/phaser";
import { game } from "./game/game.js";
import { Ball, Box, Match, Plain, Thing } from "./match";
import { DOWN, METER } from "./units";

const pixels = METER / 100, drawn = new Map<Thing, Phaser.GameObjects.Rectangle>();
let refused = "";

new Phaser.Game({
    type: Phaser.CANVAS, width: 480, height: 320, banner: false, audio: { noAudio: true },
    scene: {
        async create(this: Phaser.Scene & { sim?: Simulation }) {
            if (METER > 1) {
                await Simulation.load(game, { scene: this, pixelsPerUnit: 100 }).catch((error: PurrError) => { refused = error.message; });
            }
            const sim = await Simulation.load(game, { scene: this, start: true });
            for (const [kind, width, height] of [[Plain, 100, 100], [Box, 32, 20], [Ball, 24, 24]] as const) {
                sim.models(kind, entity => {
                    const model = this.add.rectangle(0, 0, width, height, 0xffffff);
                    drawn.set((entity as unknown as { thing: Thing }).thing, model);
                    return model;
                });
            }
            this.sim = sim;
        },
        update(this: Phaser.Scene & { sim?: Simulation }) { this.sim?.frame(); },
    },
});

Object.assign(window, {
    ticks: () => Match.ticks,
    seen: () => {
        const ways: Record<number, [number, number, number][]> = {};
        Match.kinds.forEach((kind, i) => (ways[kind] ??= []).push([Match.places[i]!.x / pixels, Match.places[i]!.y / pixels * DOWN, Match.angles[i]! * DOWN]));
        return {
            ways, refused,
            normal: [Match.normal.x, Match.normal.y * DOWN],
            pointed: [Match.pointed.x / pixels, Match.pointed.y / pixels * DOWN, Match.pointed.z],
            seen: [Match.seen.x / pixels, Match.seen.y / pixels * DOWN, Match.seen.z / pixels],
            things: Object.fromEntries([...drawn].map(([thing, model]) => [thing.kind, { hits: thing.hits, slept: thing.slept, at: [model.x, model.y, model.rotation] }])),
        };
    },
});
