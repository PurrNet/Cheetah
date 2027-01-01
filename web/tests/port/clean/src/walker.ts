import { Simulated } from "@purrnet/cheetah";

/** What the page reads of it is here. */
export class Place extends Simulated {
  x = 0;
}

export class Walker {
  x = 0;
  speed = 2;

  update(): void {
    if (this.x > 10) this.speed = -2;
    this.x += this.speed;
  }
}
