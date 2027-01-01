export class Hud {
  shown = 0;

  update(points: number): void {
    this.shown = points;
  }
}
