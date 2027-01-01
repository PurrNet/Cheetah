// The karts of a page that draws with Three.js: what its loop hands over is in seconds.

export type Lane = "left" | "middle" | "right";

export class Kart {
  x = 0;
  speed = 0;
  lane: Lane = "middle";
  private boost = 0;

  constructor(private readonly top: number) {
    this.speed = top / 2;
  }

  /** Each frame, with the seconds since the last. */
  update(dt: number): void {
    dt = Math.min(dt, 0.1);
    this.speed = Math.min(this.top, this.speed + 4 * dt);
    if (this.boost > 0) this.boost -= dt;
    this.x += this.speed * (this.boost > 0 ? 2 : 1) * dt;
  }

  push(seconds: number): void {
    this.boost = seconds;
  }
}

export class Coin { angle = 0; update(time: number, dt: number) { this.angle += 2 * dt; } }
