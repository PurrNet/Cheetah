import Phaser from "phaser";
import { Barrel, Crate } from "./crate";
import { Boss, Ghost } from "./ghost";
import { Buoy } from "./buoy";
import { Lamp } from "./lamp";

export class Harbor extends Phaser.Scene {
  buoy!: Buoy;
  ghosts: Ghost[] = [];
  barrel!: Barrel;

  create(): void {
    this.buoy = new Buoy({ scene: this, x: 100, y: 60, texture: "buoy" });
    this.ghosts.push(new Ghost(this, 20, 40), new Boss(this, 60, 40));
    this.add.existing(new Lamp(this, 10, 10, "lamp"));
    this.physics.add.existing(new Crate(this, 90, 90, "crate"));
    this.barrel = this.add.existing(new Barrel(this, 90, 90, "barrel"));
    this.barrel.body.setVelocity(20, 0);
    this.cameras.main.startFollow(this.buoy);
  }

  update(time: number, delta: number): void {
    this.buoy.update();
    for (const ghost of this.ghosts) {
      ghost.update(time, delta);
      if (Phaser.Geom.Intersects.RectangleToRectangle(this.buoy.getBounds(), ghost.getBounds())) ghost.hit();
    }
  }
}
