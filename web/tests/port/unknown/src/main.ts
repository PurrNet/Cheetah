import { Snow } from "./rain";

const snow = new Snow();
let last = 0, speed = 0.5;

requestAnimationFrame(function frame(now: number): void {
  snow.update((now - last) * speed);
  last = now;
  requestAnimationFrame(frame);
});
