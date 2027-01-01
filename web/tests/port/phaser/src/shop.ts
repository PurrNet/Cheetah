export class Shop {
  open = 0;
  sold = 0;

  update(time: number, delta: number): void {
    this.open += delta;
    if (this.open > 5000) this.sold += 1;
  }
}
