import Phaser from "phaser";
import { Bomb, Comet, Hail, Leaf, Shell, Sparks, Stone } from "./things";

const shells = { maxSize: 10, runChildUpdate: true };

export class Level extends Phaser.Scene {
  bombs!: Phaser.GameObjects.Group;
  shells!: Phaser.GameObjects.Group;
  leaves!: Phaser.GameObjects.Group;
  comet!: Comet;

  create(): void {
    this.bombs = this.add.group({ classType: Bomb, runChildUpdate: true });
    this.bombs.get(10, 10, "bomb");
    this.shells = this.add.group(shells);
    this.shells.add(new Shell(this, 0, 90, "shell"));
    this.add.group([new Hail(this, 5, 0, "drop"), new Hail(this, 9, 0, "drop")], { runChildUpdate: true });
    new Sparks(this).get(0, 0, "spark");
    this.leaves = this.add.group();
    this.leaves.addMultiple([new Leaf(this, 0, 0, "leaf"), new Leaf(this, 0, 9, "leaf")]);
    this.leaves.runChildUpdate = true;
    this.comet = new Comet(this, 0, 50, "comet");
    this.add.group({ runChildUpdate: true }).add(this.comet);
    this.add.group({ classType: Stone, runChildUpdate: false }).get(0, 0, "stone");
  }

  override update(time: number, delta: number): void {
    this.comet.update(time / 1000, delta / 1000);
  }
}
