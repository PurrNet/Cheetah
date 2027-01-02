import Phaser from "phaser";

/** The classType of its group. */
export class Bomb extends Phaser.GameObjects.Image {
  private age = 0;

  update(_time: number, delta: number): void {
    this.age += delta / 1000;
    if (this.age > 5) this.destroy();
  }
}

/** Put in its group, whose settings have a name. */
export class Shell extends Phaser.GameObjects.Image {
  private until = 0;

  update(time: number, delta: number): void {
    if (!this.until) this.until = time + 500;
    this.y -= delta * 0.2;
    if (time > this.until) this.destroy();
  }
}

/** Its update is the one of the class above it. */
export class Drop extends Phaser.GameObjects.Image {
  protected speed = 0.1;

  update(_time: number, delta: number): void {
    this.y += delta * this.speed;
  }
}
export class Hail extends Drop {
  protected speed = 0.3;
}

/** A group of the game's own. */
export class Sparks extends Phaser.GameObjects.Group {
  constructor(scene: Phaser.Scene) {
    super(scene, { classType: Spark, runChildUpdate: true });
  }
}
export class Spark extends Phaser.GameObjects.Image {
  update(_time: number, delta: number): void {
    this.x += delta * 0.5;
  }
}

/** Its group is told later. */
export class Leaf extends Phaser.GameObjects.Image {
  update(_time: number, delta: number): void {
    this.x += delta * 0.05;
  }
}

/** The scene hands it seconds, beside its group's milliseconds. */
export class Comet extends Phaser.GameObjects.Image {
  update(_time: number, delta: number): void {
    this.x += delta * 50;
  }
}

/** Its group calls nothing. */
export class Stone extends Phaser.GameObjects.Image {
  update(_time: number, delta: number): void {
    this.x += delta * 50;
  }
}
