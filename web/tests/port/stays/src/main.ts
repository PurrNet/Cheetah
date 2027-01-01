import { Clock } from "three";
import { Player, pool } from "./game";

const clock = new Clock(), player = new Player();
function frame(): void {
  player.update(clock.getDelta());
  pool.update();
  requestAnimationFrame(frame);
}
frame();
