import { Lamp } from "./lamp.js";
import { BigRock, Rock, type Living } from "./rock.js";
import { Ghost } from "./ghost.js";

const rocks: Rock[] = [new Rock(), new BigRock()], lamp = new Lamp(), ghost = new Ghost(false);
const isGone = ({ alive }: Living): boolean => !alive;
const count = (all: readonly Living[]): number => all.filter(one => one.alive).length;
let last = 0;
requestAnimationFrame(function frame(now: number): void {
  const dt = (now - last) / 1000;
  last = now;
  for (const rock of rocks) {
    rock.update(dt);
    const { alive: still } = rock, alive = still && !isGone(rock);
    document.title = `${alive} ${count(rocks)} ${isGone({ alive })}`;
  }
  ghost.update(dt);
  if (lamp.alive) lamp.alive = false;
  requestAnimationFrame(frame);
});
