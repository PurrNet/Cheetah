export class Rock {
  y = 0;

  update(dt: number): void {
    this.y += 9 * dt;
  }
}
