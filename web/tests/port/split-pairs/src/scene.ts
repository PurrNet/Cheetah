import Phaser from "phaser";
import { Cloud, Gem, Mine, Shelf, Ship, Star } from "./things";

export class Space extends Phaser.Scene {
  ship!: Ship;
  mine!: Mine;
  stars!: Phaser.Physics.Arcade.Group;
  shelf!: Shelf;
  clouds: Cloud[] = [];
  score = 0;

  preload(): void {
    this.load.image("bomb", "bomb.png");
    this.load.image("crate", "crate.png");
  }

  create(): void {
    this.ship = new Ship(this, 100, 100);
    this.mine = new Mine(this, 200, 100);
    this.shelf = new Shelf(this, 50, 300);
    this.stars = this.physics.add.group({ classType: Star });
    for (let i = 0; i < 12; i++) this.stars.add(new Star(this, 12 + i * 70, 0));
    const gems = this.physics.add.group([new Gem(this, 50, 0), new Gem(this, 90, 0)]);
    const rocks = this.physics.add.staticGroup();
    rocks.create(400, 568, "crate");
    const ground = this.make.tilemap({ key: "map" }).createLayer("ground", "tiles")!;
    this.physics.add.overlap(this.ship, this.stars, (_ship, star) => { this.score += (star as Star).worth; star.destroy(); });
    this.physics.add.collider(this.stars, this.shelf);
    this.physics.add.collider(this.clouds, this.clouds);
    this.physics.add.overlap(this.ship, gems, (_ship, gem) => gem.destroy());
    this.physics.add.collider(this.ship, gems);
    this.physics.add.overlap(this.ship, rocks, () => this.scene.restart());
    this.physics.add.overlap(this.ship, ground, () => this.scene.restart());
    this.physics.add.overlap(this.ship, this.mine, () => this.scene.restart());
  }

  override update(): void {
    this.ship.update();
    this.mine.update();
  }
}
