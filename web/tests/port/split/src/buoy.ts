import Phaser from "phaser";

export interface BuoyConfig {
  scene: Phaser.Scene;
  x: number;
  y: number;
  texture: string;
  frame?: string | number;
  speed?: number;
}

/** Swims from side to side, and shows how much of it is left. */
export class Buoy extends Phaser.GameObjects.Image {
  body!: Phaser.Physics.Arcade.Body;

  // what it does
  private speed: number;
  private life = 1;

  // what it looks like
  private paint = 0x66ccff;
  private bar!: Phaser.GameObjects.Graphics;

  constructor(config: BuoyConfig) {
    super(config.scene, config.x, config.y, config.texture, config.frame);

    this.speed = config.speed ?? 2;

    // its picture
    this.setOrigin(0.5, 1).setTint(this.paint);
    this.bar = config.scene.add.graphics();
    this.drawBar();

    config.scene.add.existing(this);
    config.scene.physics.add.existing(this);
    this.body.setSize(20, 20);
  }

  update(): void {
    this.x += this.speed;
    this.y += Math.sin(this.x / 20);
    this.angle += 3;
    if (this.x > 180 || this.x < 20) this.speed = -this.speed;
    this.setFlipX(this.speed < 0);
    this.bar.setPosition(this.x, this.y);
    if (this.life < 0.5) this.setScale(this.life * 2);
  }

  hit(): void {
    this.life -= 0.15;
    this.drawBar();
    if (this.life <= 0) this.setActive(false).setAlpha(0.5);
  }

  private drawBar(): void {
    this.bar.clear();
    this.bar.fillStyle(0xffffff);
    this.bar.fillRect(-this.width / 2, 4, this.width * this.life, 3);
  }
}
