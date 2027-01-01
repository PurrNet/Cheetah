import { Simulated, type i32 } from "@purrnet/cheetah";

export class Board extends Simulated {
  turned: i32 = 0;
}

export class Hint {
  waited = 0;

  update(dt: number) {
    this.waited += dt;
  }
}
