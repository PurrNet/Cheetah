import { Rock } from "./rock.js";
import { Ship } from "./ship.js";
import { Hud } from "./hud.js";
import { Score } from "./score.js";

// Only this file is named. What it keeps has a tick that it calls, a tick that the page calls, or none
export class Game {
  readonly ship = new Ship();
  rocks: Rock[] = [];
  hud: Hud | null = null;
  readonly score = new Score();

  update(dt: number): void {
    this.ship.update(dt);
    this.score.points += 1;
  }
}
