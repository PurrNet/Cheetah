/** Its page calls it every 150 ms, and the match each tick. */
export class Snake {
  x = 0;

  tick(): void {
    this.x += 1;
  }
}

/** In a frame's turn, eight times a second. */
export class Grid {
  turn = 0;

  update(): void {
    this.turn += 1;
  }
}

/** Every tenth frame. */
export class Torch {
  lit = false;

  update(): void {
    this.lit = !this.lit;
  }
}

/** When a key goes down. */
export class Rogue {
  turns = 0;

  tick(): void {
    this.turns += 1;
  }
}

/** Each frame, by a timer. */
export class Steady {
  age = 0;

  update(): void {
    this.age += 1;
  }
}

/** It reads how long it has been, so how often it's called changes nothing. */
export class Slow {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}
