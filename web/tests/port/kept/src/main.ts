import { Game } from "./game.js";

const game = new Game();
let last = 0;
requestAnimationFrame(function frame(now: number): void {
  const dt = (now - last) / 1000;
  last = now;
  game.update(dt);
  for (const rock of game.rocks) rock.update(dt);
  game.hud?.update(game.score.points);
  requestAnimationFrame(frame);
});
