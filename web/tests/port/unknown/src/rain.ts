/** No page of this project's calls its tick. */
export class Rain {
  fallen = 0;

  update(dt: number): void {
    this.fallen += dt;
  }
}

/** Its page hands it a time of its own. */
export class Snow {
  fallen = 0;

  update(delta: number): void {
    this.fallen += delta;
  }
}
