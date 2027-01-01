import { Tree } from "./game";

export class Oak extends Tree {
  acorns = 0;

  override update(dt: number): void {
    super.update(dt);
    this.acorns += 1;
  }
}
