// What is asked by its name as a text can't be given another
export class Rock {
  alive = true;

  update(dt: number): void {
    if (dt > 1) this.alive = false;
  }
}

export const isLiving = (one: object): boolean => "alive" in one;
