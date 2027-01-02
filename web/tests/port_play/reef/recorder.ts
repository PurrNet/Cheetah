// What the match has after each tick, and the keys it was played with (web/tests/port_play.mjs). The test puts it beside the game,
// with crates that hop on a ground of their own, which the second player's fish swims along and knocks away.
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2, type f32, type i32, type Vec3 } from "@purrnet/cheetah";
import { Crab } from "./crab";
import { Eel } from "./eel";
import { Fish } from "./fish";
import type { Keys } from "./keys";
import { Pearl } from "./pearl";
import { Rules } from "./rules";

export class Recorder extends Simulated {
    static first: Fish | null = null;
    static keys: i32[] = [];
    static fish: Vec3[] = [];
    static turns: f32[] = [];
    static scores: f32[] = [];
    static pearls: Vec3[] = [];
    static taken: boolean[] = [];
    static eels: Vec3[] = [];
    static crab: Vec3[] = [];

    @on(Events.Spawned) static made(e: Events.Spawned, fish: Fish) {
        if (!Recorder.first) Recorder.first = fish;
    }

    @simulate static note(fish: Fish, keys: Keys) {
        if (fish !== Recorder.first || Recorder.keys.length >= 300) return;
        Recorder.keys.push((keys.forward ? 1 : 0) + (keys.left ? 2 : 0) + (keys.right ? 4 : 0));
        Recorder.fish.push(fish.position);
        Recorder.turns.push(fish.turn);
        Recorder.scores.push(fish.score);
        for (const pearl of Pearl.findAll()) {
            Recorder.pearls.push(pearl.position);
            Recorder.taken.push(pearl.taken);
        }
        for (const eel of Eel.findAll()) Recorder.eels.push(eel.position);
        for (const crab of Crab.findAll()) Recorder.crab.push(crab.position);
    }
}

export class Crate extends Simulated {
    /** Where each was after each of its ticks: the one near the second player's start, and the one far from it. */
    static near: Vec2[] = [];
    static far: Vec2[] = [];
    isFar = false;
    age: i32 = 0;

    @on(Events.PlayerJoined) static join() {
        if (Rules.players !== 1) return; // (The second's: Rules counts after this)
        Ground.spawn({ position: new Vec2(1500, 760) });
        Box.spawn({ position: new Vec2(500, 690) });
        Box.spawn({ crate: { isFar: true }, position: new Vec2(2000, 690) });
    }

    @simulate move(body: Physics2D.Body) {
        this.age++;
        if (this.age % 45 === 0) body.velocity = new Vec2(body.velocity.x, -300);
        for (const fish of Fish.findAll()) if (fish.position.distance(this.position) < 40) body.velocity = new Vec2(200, -250);
    }

    @simulate note(body: Physics2D.Body) {
        if (this.age > 400) return;
        if (this.isFar) Crate.far.push(body.position);
        else Crate.near.push(body.position);
    }
}

export const Ground = defineEntity({ body: new Physics2D.Body({ type: "static" }), box: new Physics2D.BoxCollider({ size: new Vec2(6000, 40) }) });
export const Box = defineEntity({ crate: Crate, body: new Physics2D.Body(), box: new Physics2D.BoxCollider({ size: new Vec2(32, 32) }) });
