// The game as it was, tick by tick with the keys that the match was played with (web/tests/port_play.mjs)
import * as THREE from "three";
import { Car } from "./car";
import { Coin } from "./coin";
import { Ghost } from "./ghost";
import { Keys } from "./keys";

const CODES = ["KeyW", "KeyS", "KeyA", "KeyD"], DELTA = 1 / 60;

function replay(early: number, keys: readonly number[]) {
    const scene = new THREE.Scene(), car = new Car(scene, new Keys()); // As main.ts has them
    const coins = [new Coin(scene, 0, 5), new Coin(scene, 4, 9), new Coin(scene, -3, 12)];
    const ghosts = [new Ghost(scene, 1, 18, car), new Ghost(scene, -15, 3, car)];
    const places: [number, number, number][][] = [[], [], []], scores: number[] = [], taken: boolean[] = [];
    for (let i = 0; i < early; i++) for (const coin of coins) coin.update(DELTA, car);
    for (const held of keys) {
        CODES.forEach((code, i) => dispatchEvent(new KeyboardEvent((held >> i) & 1 ? "keydown" : "keyup", { code })));
        car.update(DELTA);
        for (const coin of coins) coin.update(DELTA, car);
        ghosts.forEach((ghost) => ghost.update(DELTA));
        [[car], coins, ghosts].forEach((all, i) => places[i]!.push(...all.map(({ mesh }) => mesh.position.toArray())));
        scores.push(car.score);
        taken.push(...coins.map((coin) => coin.taken));
    }
    return { scores, taken, places };
}

Object.assign(window, { replay });
