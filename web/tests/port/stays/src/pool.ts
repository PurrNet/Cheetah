export class Pool<T> {
  free: T[] = [];

  constructor(private readonly make: () => T) {}

  update(): void {
    if (!this.free.length) this.free.push(this.make());
  }
}
