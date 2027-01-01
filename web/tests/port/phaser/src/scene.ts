import Phaser from "phaser";
import { Shop } from "./shop";

export class Coin extends Phaser.GameObjects.Image {
  worth = 1;

  preUpdate(time: number, delta: number): void {
    this.x += delta * 0.1;
  }
}

export class Street extends Phaser.Scene {
  shop = new Shop();

  create(): void {
    this.add.existing(new Coin(this, 0, 0, "coin"));
  }

  update(time: number, delta: number): void {
    this.shop.update(time, delta);
  }
}
