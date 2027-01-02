import Phaser from "phaser";

/** Flies from wall to wall. */
export class Bomber extends Phaser.Physics.Arcade.Sprite {
  declare body: Phaser.Physics.Arcade.Body;
  private health = 3;

  constructor(scene: Phaser.Scene, x: number, y: number, private speed = 60) {
    super(scene, x, y, "bomber", 1);
    scene.add.existing(this);
    scene.physics.add.existing(this);
    this.setOrigin(0).setBounce(0.5).setVelocityX(this.speed);
    this.body.setSize(this.width * 0.5, 10).setOffset(4, 2);
    this.setCollideWorldBounds(true);
    if (speed > 100) this.body.velocity.y = 5;
  }

  update(): void {
    const body = this.body;
    if (body.velocity.x > 0 && this.x > 300 || body.touching.left || body.blocked.left) this.turnRound();
    body.velocity.y += 2;
    body.velocity.x *= 1.01;
    this.setFlipX(body.velocity.x < 0);
    if (body.speed > 200) body.velocity.normalize().scale(200);
  }

  protected turnRound(): void {
    this.setVelocityX(-this.body.velocity.x);
  }

  hit(by: number): void {
    this.health -= by;
    this.setTint(0xff0000).setVelocity(0);
    if (this.health <= 0) this.disableBody(true, true);
  }

  revive(x: number, y: number): void {
    this.enableBody(true, x, y, true, true);
    this.health = 3;
  }

  halt(isStill: boolean): void {
    this.setVelocityX(0);
    this.setVelocityY(this.health);
    this.body.enable = !isStill;
    this.body.checkCollision.none = isStill;
  }
}

/** Faster, and nothing pulls it. */
export class Ace extends Bomber {
  constructor(scene: Phaser.Scene, x: number, y: number) {
    super(scene, x, y, 120);
    this.body.setAllowGravity(false);
    this.setVelocityY(10);
  }

  override update(): void {
    super.update();
    if (this.y > 200) this.body.setVelocityY(-20);
  }
}
