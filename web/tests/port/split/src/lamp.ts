import Phaser from "phaser";

// It has a sprite of its own already, and no constructor
export class Lamp extends Phaser.GameObjects.Sprite {
  sprite = "lamp";
  private age = 0;

  preUpdate(time: number, delta: number): void {
    super.preUpdate(time, delta);
    this.age += delta;
    if (this.age > 500) this.turnOn();
  }

  turnOn() {
    this.age = 0;
    this.setPosition(Phaser.Math.Between(0, 200), this.y);
    this.setFrame(this.sprite === "lamp" ? 1 : 0);
  }
}
