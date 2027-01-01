export class Fighter {
  hp: any = 10;
  target!: string;
  name!: string;
  hits = 0;

  update(): void {
    this.hits += 1;
    if (this.target !== undefined) this.hp -= 1;
    if (this.name !== undefined) this.hits = 0;
  }

  /** It reads the name as if there always is one. */
  letters(): number {
    return this.name.length;
  }
}
