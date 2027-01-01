// A tick that asks for itself again, with nothing else to call
export class Spinner {
  angle = 0;

  update(): void {
    this.angle += 0.1;
    requestAnimationFrame(this.update.bind(this));
  }
}
