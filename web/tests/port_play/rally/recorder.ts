// What the match has after each tick, and the keys it was played with (web/tests/port_play.mjs). The test puts it beside the game.
import { simulate, Simulated, type f32, type i32, type Vec3 } from "@purrnet/cheetah";
import { Car } from "./car";
import { Coin } from "./coin";
import { Ghost } from "./ghost";
import type { Keys } from "./keys";

export class Recorder extends Simulated {
    static early: i32 = 0; // Ticks before there was a car
    static keys: i32[] = [];
    static cars: Vec3[] = [];
    static scores: f32[] = [];
    static coins: Vec3[] = [];
    static taken: boolean[] = [];
    static ghosts: Vec3[] = [];

    @simulate static wait() {
        for (const _ of Car.findAll()) return;
        Recorder.early++;
    }

    @simulate static note(car: Car, keys: Keys) {
        if (Recorder.keys.length >= 300) return;
        Recorder.keys.push((keys.forward ? 1 : 0) + (keys.back ? 2 : 0) + (keys.left ? 4 : 0) + (keys.right ? 8 : 0));
        Recorder.cars.push(car.position);
        Recorder.scores.push(car.score);
        for (const coin of Coin.findAll()) {
            Recorder.coins.push(coin.position);
            Recorder.taken.push(coin.taken);
        }
        for (const ghost of Ghost.findAll()) Recorder.ghosts.push(ghost.position);
    }
}
