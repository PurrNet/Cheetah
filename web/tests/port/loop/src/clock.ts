// The loop has a tick's name itself: what it calls is the match's, and it stays the page's
export class Clock {
  seconds = 0;
  private last = performance.now();

  tick(): void {
    const now = performance.now();
    this.update((now - this.last) / 1000);
    this.last = now;
    requestAnimationFrame(() => this.tick());
  }

  update(dt: number): void {
    this.seconds += dt;
  }
}
