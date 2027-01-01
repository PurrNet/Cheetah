import { Engine } from "@babylonjs/core/Engines/engine.js";
import Phaser from "phaser";
import { Ticker } from "pixi.js";
import { WebGLRenderer } from "three";
import { Arrow, Babylon, Counted, Events, Fixed, Halved, Kept, Loop, Mixed, Pixi, PixiFrames, Scaled, Started } from "./things.js";

// PixiJS: deltaMS is in milliseconds, and deltaTime counts sixtieths of a second
const pixi = new Pixi(), frames = new PixiFrames();
Ticker.shared.add(ticker => {
  pixi.update(ticker.deltaMS);
  frames.update(ticker.deltaTime);
});

// Babylon.js: milliseconds
const engine = new Engine(null), babylon = new Babylon();
engine.runRenderLoop(() => babylon.update(engine.getDeltaTime()));

// Three.js's own loop hands the time in milliseconds, and a page makes seconds of it
const loop = new Loop(), halved = new Halved(), renderer = new WebGLRenderer();
let last = 0;
renderer.setAnimationLoop(now => {
  const seconds = Math.min((now - last) * 0.001, 0.1);
  last = now;
  loop.update(seconds);
  halved.update(seconds / 2);
});

// The time kept in a variable, and in a field
const counted = new Counted(), scaled = new Scaled();
let before = performance.now(), slow = 0.5;
function count(): void {
  const at = performance.now(), passed = at - before;
  before = at;
  counted.update(passed);
  scaled.update(passed * slow);
  slow = 1;
  requestAnimationFrame(count);
}
count();

class Page {
  private was = 0;
  private dt = 0;
  readonly kept = new Kept();

  frame = (now: number): void => {
    this.dt = (now - this.was) / 1000;
    this.was = now;
    this.kept.update(this.dt);
    requestAnimationFrame(this.frame);
  };
}
requestAnimationFrame(new Page().frame);

// Phaser's event of a frame
const events = new Events();
export class Level extends Phaser.Scene {
  create(): void {
    this.events.on("update", (_time: number, delta: number) => events.update(delta));
  }
}

// A step of a page's own, one page's two calls in two units, and a time since it started
const fixed = new Fixed(), mixed = new Mixed(), started = new Started(), arrow = new Arrow();
setInterval(() => fixed.update(1 / 60), 16);
requestAnimationFrame(now => {
  mixed.update(now - last);
  mixed.update((now - last) / 1000);
  started.update(now / 1000);
  arrow.update((now - last) / 1000);
});
