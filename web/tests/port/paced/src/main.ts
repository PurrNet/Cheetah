import { Grid, Rogue, Slow, Snake, Steady, Torch } from "./snake";

const snake = new Snake(), grid = new Grid(), torch = new Torch(), rogue = new Rogue(), steady = new Steady(), slow = new Slow();

function step(): void {
  snake.tick();
}
setInterval(step, 150);

let last = 0, frames = 0;
function frame(now: number): void {
  requestAnimationFrame(frame);
  if (++frames % 10 === 0) torch.update();
  const passed = now - last;
  if (passed < 1000 / 8) return;
  last = now;
  grid.update();
  slow.update(passed / 1000);
}
requestAnimationFrame(frame);

addEventListener("keydown", () => rogue.tick());
setInterval(() => steady.update(), 16);
