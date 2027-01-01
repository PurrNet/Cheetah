import { Clock, Snake } from "./snake";

const snake = new Snake(), clock = new Clock();
let last = performance.now();

function frame(now: number): void {
  const delta = now - last;
  last = now;
  snake.update(now, delta);
  clock.tick(delta / 1000);
  requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
