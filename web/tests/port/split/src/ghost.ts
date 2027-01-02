import Phaser from "phaser";

export class Ghost extends Phaser.GameObjects.Image {
  protected lives = 2;
  private points: Phaser.GameObjects.Group;
  private timer: Phaser.Time.TimerEvent;
  private scene2: Phaser.Scene;

  constructor(scene: Phaser.Scene, x: number, y: number, texture = "ghost") {
    super(scene, x, y, texture);
    this.scene2 = scene;
    this.points = scene.add.group();
    this.timer = scene.time.addEvent({ delay: 1000, callback: () => this.blink(), loop: true });
    scene.add.existing(this);
    this.float();
  }

  /** It goes on while the ghost dies, whatever update does. */
  private float() {
    this.scene2.tweens.add({ targets: this, y: this.y - 20, duration: 500, yoyo: true, repeat: -1 });
  }

  update(time: number, delta: number) {
    if (this.lives > 0) {
      this.x = (this.x + delta / 10) % this.scene.scale.width;
      return;
    }
    this.scene.tweens.add({ targets: this, alpha: 0, duration: 300 });
    this.scene.registry.inc("score", 10);
    this.destroy();
  }

  hit() {
    this.lives--;
    this.timer.reset({ delay: 1000, callback: () => this.blink(), loop: true });
  }

  blink() {
    this.setVisible(!this.visible);
  }
}

export class Boss extends Ghost {
  private crown!: Phaser.GameObjects.Image;

  constructor(scene: Phaser.Scene, x: number, y: number) {
    super(scene, x, y, "boss");
    this.lives = 10;
    this.setScale(2);
    this.crown = scene.add.image(0, 0, "crown").setDepth(2);
  }

  override update(time: number, delta: number) {
    super.update(time, delta);
    this.crown.setPosition(this.x, this.y - this.displayHeight);
    if (Phaser.Math.Distance.BetweenPoints(this, { x: 0, y: 0 }) < 50) this.rotation = 0;
  }
}
