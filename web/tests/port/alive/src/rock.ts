// `alive` is a name of Simulated's: it gets another wherever it's known what is meant
export interface Living {
  alive: boolean;
}

export class Rock implements Living {
  alive = true;
  hp = 3;

  update(dt: number): void {
    this.hp -= dt;
    if (this.hp <= 0) this.alive = false;
  }
}

export class BigRock extends Rock {
  hit(): void {
    this.alive = this.hp > 1;
  }
}
