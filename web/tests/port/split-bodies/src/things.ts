import Phaser from "phaser";
import type { Bomber } from "./bomber";
import { SIZES } from "./sizes";

/** Flies the way it's turned to, for a while. */
export class Bomb extends Phaser.GameObjects.Image {
  private left = 90;

  constructor(scene: Phaser.Scene, x: number, y: number, turn: number) {
    super(scene, x, y, "bomb");
    this.setRotation(turn).setScale(2);
    scene.physics.world.enable(this);
    scene.physics.velocityFromRotation(turn, 250, (this.body as Phaser.Physics.Arcade.Body).velocity);
    scene.add.existing(this);
  }

  update(): void {
    if (--this.left < 0) this.destroy();
  }
}

/** As large as it says, and drawn by hand. */
export class Rock extends Phaser.GameObjects.Graphics {
  body!: Phaser.Physics.Arcade.Body;
  private radius: number;

  constructor(scene: Phaser.Scene, x: number, y: number, size: number) {
    super(scene, { x, y });
    this.radius = size * SIZES.ROCK;
    this.fillStyle(0x888888);
    this.fillCircle(0, 0, this.radius);
    scene.physics.add.existing(this);
    this.body.setCircle(this.radius);
    this.body.setOffset(-this.radius, -this.radius);
    this.body.setVelocity(Phaser.Math.Between(-20, 20), 0);
  }

  update(): void {
    if (this.y > 260) {
      this.y = -20;
      this.body.reset(this.x, this.y);
    }
  }
}

export class Wall extends Phaser.GameObjects.Rectangle {
  constructor(scene: Phaser.Scene, x: number, y: number, high: number) {
    super(scene, x, y, SIZES.WALL.WIDE, high, 0x333333);
    this.setOrigin(0, 0);
    scene.physics.add.existing(this, true);
  }

  update(): void {}
}

/** Goes up and down, and carries who stands on it. */
export class Lift extends Phaser.Physics.Arcade.Image {
  private way = 1;

  constructor(scene: Phaser.Scene, x: number, y: number) {
    super(scene, x, y, "crate");
    scene.physics.add.existing(this);
    this.setImmovable(true);
    (this.body as Phaser.Physics.Arcade.Body).allowGravity = false;
  }

  update(): void {
    if (this.y < 50 || this.y > 250) this.way = -this.way;
    this.setVelocityY(40 * this.way);
  }
}

/** Flies after a bomber, and grows as it goes. */
export class Hawk extends Phaser.Physics.Arcade.Image {
  private age = 0;

  constructor(scene: Phaser.Scene, x: number, y: number, private prey: Bomber) {
    super(scene, x, y, "crate");
    scene.add.existing(this);
    scene.physics.add.existing(this);
    this.setCircle(8);
  }

  update(): void {
    this.age++;
    if (this.age < 60) this.scene.physics.moveTo(this, 150, 80);
    else if (this.age < 200) this.scene.physics.moveToObject(this, this.prey, 90);
    else this.scene.physics.moveToObject(this, this.scene.cameras.main.midPoint, 90);
    this.setScale(1 + this.age / 100);
  }
}

/** What Phaser's body has and the match's hasn't: it stays whole. */
export class Sled extends Phaser.Physics.Arcade.Image {
  update(): void {
    this.setDragX(40);
    this.setAccelerationX(10);
  }
}
