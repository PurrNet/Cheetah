import Phaser from "phaser";

export class Crate extends Phaser.Physics.Arcade.Sprite {
  update(): void {
    if (this.x > 200) this.setVelocityX(-50);
  }
}

/** Nothing here moves it by its body, and the scene does. */
export class Barrel extends Phaser.GameObjects.Image {
  body!: Phaser.Physics.Arcade.Body;

  update(): void {
    this.angle += 1;
  }
}
