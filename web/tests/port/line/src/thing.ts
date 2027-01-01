export abstract class Thing {
  age = 0;

  constructor(readonly name: string) {
    this.age = 0;
  }

  abstract update(dt: number, time: number): void;
}
