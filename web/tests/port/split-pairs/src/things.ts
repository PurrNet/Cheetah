import Phaser from "phaser";

/** Shown as it flies, and turned by its keys. */
export class Ship extends Phaser.Physics.Arcade.Sprite {
  declare body: Phaser.Physics.Arcade.Body;
  private cursors: Phaser.Types.Input.Keyboard.CursorKeys;
  private way = { x: 1, y: 0 };

  constructor(scene: Phaser.Scene, x: number, y: number) {
    super(scene, x, y, "crate");
    scene.add.existing(this);
    scene.physics.add.existing(this);
    this.cursors = scene.input.keyboard!.createCursorKeys();
  }

  update(): void {
    if (this.cursors.left.isDown) { this.setVelocityX(-50); this.flipX = true; }
    else { this.setVelocityX(50); this.flipX = false; }
    this.setAngle(this.angle + 2);
    if (this.cursors.up.isDown) this.scene.physics.velocityFromRotation(this.rotation, 200, this.body.velocity);
    if (this.cursors.down.isDown) this.body.velocity.copy(this.way).scale(20);
    if (this.body.velocity.length() > 80) this.body.velocity.subtract(this.way).add(new Phaser.Math.Vector2(0, 2));
    if (this.x > 800) this.body.velocity = new Phaser.Math.Vector2(-5, this.way.y);
  }
}

/** Its turn is asked for: within half a turn, as Phaser has it. */
export class Mine extends Phaser.Physics.Arcade.Image {
  constructor(scene: Phaser.Scene, x: number, y: number) {
    super(scene, x, y, "bomb");
    scene.add.existing(this);
    scene.physics.add.existing(this);
    this.setRotation(1);
  }

  update(): void {
    this.rotation += 0.1;
    if (this.rotation < 0) this.setVisible(false);
  }
}

/** It has nothing but what it is, and the scene pairs it with the ship: it's split with it. */
export class Star extends Phaser.Physics.Arcade.Image {
  worth = 10;

  constructor(scene: Phaser.Scene, x: number, y: number) {
    super(scene, x, y, "bomb");
    scene.add.existing(this);
    scene.physics.add.existing(this);
    this.setCircle(4);
  }
}

/** ...and this with the star. */
export class Shelf extends Phaser.Physics.Arcade.Image {
  constructor(scene: Phaser.Scene, x: number, y: number) {
    super(scene, x, y, "crate");
    scene.physics.add.existing(this, true);
  }
}

/** Nothing pairs it with one that is split. */
export class Cloud extends Phaser.Physics.Arcade.Image {
  constructor(scene: Phaser.Scene, x: number, y: number) {
    super(scene, x, y, "crate");
    scene.physics.add.existing(this);
  }
}

/** Paired with the ship, and it stays whole. */
export class Gem extends Phaser.GameObjects.Sprite {
  declare body: Phaser.Physics.Arcade.Body;

  constructor(scene: Phaser.Scene, x: number, y: number) {
    super(scene, x, y, "bomb");
    scene.physics.world.enable(this);
    this.body.setMaxVelocity(70, 70);
  }
}

/** A class on one line, and one that extends it. */
export class Coin extends Phaser.Physics.Arcade.Sprite { protected speed = 20; update() { this.setVelocityX(this.speed); this.angle += 3; } }
export class Ruby extends Coin { readonly worth = 50; } // here
