// An update that calls a tick is the match's, and so is the function between them. An interval of the page's calls the other one
export class Plant {
  height = 0;
  leaves = 0;

  start(): void {
    setInterval(() => this.grow(), 500);
  }

  update(dt: number): void {
    [1, 2].forEach(() => this.step(dt / 2));
  }

  private step(dt: number): void {
    this.fixedUpdate(dt);
  }

  fixedUpdate(dt: number): void {
    this.height += dt;
  }

  private grow(): void {
    this.leaves += 1;
  }
}

export class Snake {
  x = 0;

  start(): void {
    setInterval(() => this.update(), 150);
  }

  again(): void {
    this.x = 0;
    this.update();
  }

  update(): void {
    this.x += 1;
  }
}
