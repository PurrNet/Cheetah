export class Ship {
  x = 0;

  update(dt: number): void {
    this.x += 40 * dt;
  }
}
