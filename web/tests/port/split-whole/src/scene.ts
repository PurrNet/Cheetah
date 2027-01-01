import Phaser from "phaser";
import { Coin } from "./things";

export class Farm extends Phaser.Scene {
  coin!: Coin;

  create(): void {
    this.coin = new Coin(this, 0, 0, "coin");
    this.coin.body.setVelocity(30, -50);
  }
}
