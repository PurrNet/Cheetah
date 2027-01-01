import { STEP } from "./rules";

export class Snake {
  x = 0;
  waited = 0;
  blink = 0;

  update(time: number, delta: number): void {
    this.waited += delta;
    this.blink = time % 1000;
    if (this.waited < STEP) return;
    this.waited -= STEP;
    this.x += 1;
  }
}

/** Its page hands it seconds, from milliseconds. */
export class Clock {
  left = 90;

  tick(seconds: number): void {
    this.left = Math.max(0, this.left - seconds);
  }
}
