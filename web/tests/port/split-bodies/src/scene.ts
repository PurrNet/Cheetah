import Phaser from "phaser";
import { Ace, Bomber } from "./bomber";
import { GRAVITY } from "./sizes";
import { Bomb, Hawk, Lift, Rock, Sled, Wall } from "./things";

export class Sky extends Phaser.Scene {
  bomber!: Bomber;
  ace!: Ace;
  sled!: Sled;
  lift!: Lift;
  hawk!: Hawk;
  bombs!: Phaser.Physics.Arcade.Group;
  rocks: Rock[] = [];
  walls!: Phaser.GameObjects.Group;
  stars!: Phaser.Physics.Arcade.StaticGroup;

  preload(): void {
    this.load.image("bomb", "bomb.png");
    this.load.image("crate", "crate.png");
    this.load.spritesheet("bomber", "bomber.png", { frameWidth: 24, frameHeight: 16 });
  }

  create(): void {
    this.bomber = new Bomber(this, 50, 50);
    this.ace = new Ace(this, 80, 50);
    this.sled = new Sled(this, 10, 10, "sled");
    this.lift = new Lift(this, 200, 100);
    this.hawk = new Hawk(this, 5, 5, this.bomber);
    this.bombs = this.physics.add.group();
    this.walls = this.add.group({ runChildUpdate: true });
    this.stars = this.physics.add.staticGroup();
    this.stars.create(10, 20, "star");
    for (let i = 0; i < 4; i++) this.rocks.push(new Rock(this, i * 60, -20, i));
    this.walls.add(new Wall(this, 0, 0, 300));

    const ground = this.make.tilemap({ key: "map" }).createLayer("ground", "tiles")!;
    this.physics.add.collider(this.bomber, ground);
    this.physics.add.collider([this.bomber, this.ace], this.walls);
    this.physics.add.collider(this.bomber, this.lift);
    this.physics.add.collider(this.bomber, this.sled);
    this.physics.add.collider(this.rocks, this.walls);
    this.physics.add.overlap(this.bomber, this.stars, (_, star) => star.destroy());
    this.physics.add.overlap(this.bombs, this.rocks, (bomb, rock) => { bomb.destroy(); (rock as Rock).destroy(); });
    this.physics.add.overlap(this.bombs, this.bomber, () => this.bomber.hit(1));
    this.physics.add.overlap(this.bombs, this.bombs, (one, other) => { one.destroy(); other.destroy(); });
  }

  override update(): void {
    if (this.input.activePointer.isDown) this.bombs.add(new Bomb(this, this.bomber.x, this.bomber.y, this.bomber.rotation));
  }
}

export const config: Phaser.Types.Core.GameConfig = {
  scene: Sky,
  physics: { default: "arcade", arcade: { gravity: { x: 0, y: GRAVITY } } },
};
