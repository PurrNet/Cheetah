import { Clock } from "three";
import { Hint } from "./board";
import { Simulated } from "./match";

const clock = new Clock(), game = new Simulated(), hint = new Hint();
function frame(): void {
  const dt = clock.getDelta();
  game.update(dt);
  hint.update(dt);
  requestAnimationFrame(frame);
}
frame();
