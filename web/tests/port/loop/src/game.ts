import { Ship } from "./ship.js";

const STEP = 1 / 60;

// The page's loop in the class calls its tick
export class Game {
  readonly ship = new Ship();
  score = 0;
  private last = 0;
  private left = 0;

  constructor(private ctx: CanvasRenderingContext2D) {
    requestAnimationFrame(this.loop);
  }

  private loop = (now: number): void => {
    this.left += Math.min((now - this.last) / 1000, 0.1);
    this.last = now;
    while (this.left >= STEP) {
      this.update(STEP);
      this.left -= STEP;
    }
    this.draw();
    requestAnimationFrame(this.loop);
  };

  update(dt: number): void {
    this.ship.update(dt);
    this.score += dt;
  }

  draw(): void {
    this.ctx.fillText(`${this.score}`, 10, 20);
  }
}
