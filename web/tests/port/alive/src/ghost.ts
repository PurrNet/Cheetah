// A constructor's parameter that is a field, and a method of another name of Simulated's, which stays for the developer
export class Ghost {
  seen = 0;

  constructor(public alive: boolean) {
    if (alive) this.seen = 1;
  }

  update(dt: number): void {
    if (this.alive) this.seen += dt;
  }

  destroy(): void {
    this.alive = false;
  }
}
