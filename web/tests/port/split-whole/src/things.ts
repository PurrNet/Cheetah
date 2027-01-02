import Phaser from "phaser";

// Each of these has one line that no body of the match's has the same for.

class Thing extends Phaser.Physics.Arcade.Sprite {
  declare body: Phaser.Physics.Arcade.Body;
}

export class Sled extends Phaser.Physics.Arcade.Sprite {
  update(): void {
    this.setVelocityX(4);
    this.setDragX(40);
  }
}

export class Gem extends Phaser.Physics.Arcade.Sprite {
  constructor(scene: Phaser.Scene, x: number, y: number) {
    super(scene, x, y, "gem");
    scene.physics.add.existing(this);
    this.setVelocity(0, 50)
      .setMaxVelocity(70, 70);
  }

  update(): void {}
}

export class Leaf extends Phaser.Physics.Arcade.Sprite {
  update(): void {
    this.setGravityY(-20);
  }
}

export class Wheel extends Phaser.Physics.Arcade.Sprite {
  update(): void {
    this.setAngularVelocity(90);
  }
}

export class Cart extends Phaser.Physics.Arcade.Sprite {
  declare body: Phaser.Physics.Arcade.Body;

  update(): void {
    this.body.pushable = false;
  }
}

export class Wolf extends Phaser.Physics.Arcade.Sprite {
  constructor(scene: Phaser.Scene, private sheep: Cart) {
    super(scene, 0, 0, "wolf");
  }

  update(): void {
    this.scene.physics.accelerateToObject(this, this.sheep, 60);
  }
}

export class Kite extends Phaser.Physics.Arcade.Sprite {
  declare body: Phaser.Physics.Arcade.Body;
  private way = new Phaser.Math.Vector2(1, 0);

  update(): void {
    this.body.velocity.copy(this.way).lerp(this.way, 0.1);
  }
}

export class Dart extends Phaser.Physics.Arcade.Sprite {
  declare body: Phaser.Physics.Arcade.Body;
  private way = new Phaser.Math.Vector2(1, 0);

  update(): void {
    this.body.velocity = this.way.clone();
  }
}

export class Echo extends Phaser.Physics.Arcade.Sprite {
  declare body: Phaser.Physics.Arcade.Body;

  update(): void {
    if (this.body.velocity.clone().scale(2).x > 4) this.setVelocityX(0);
  }
}

export class Snail extends Phaser.Physics.Arcade.Sprite {
  declare body: Phaser.Physics.Arcade.Body;

  update(): void {
    if (this.body.deltaX() > 4) this.setVelocityX(0);
  }
}

export class Balloon extends Phaser.Physics.Arcade.Sprite {
  private size = 4;

  update(): void {
    this.setCircle(++this.size);
  }
}

export class Gate extends Phaser.Physics.Arcade.Sprite {
  declare body: Phaser.Physics.Arcade.Body;

  update(): void {
    this.body.immovable = this.x > 5;
  }
}

export class Ghost extends Phaser.Physics.Arcade.Sprite {
  private isGone = false;

  update(): void {
    this.isGone = this.x > 5;
    this.disableBody(true, this.isGone);
  }
}

export class Mouse extends Phaser.Physics.Arcade.Sprite {
  update(): void {
    this.run();
  }

  run(): this {
    return this.setVelocityX(5);
  }
}

export class Bird extends Phaser.Physics.Arcade.Sprite {
  declare body: Phaser.Physics.Arcade.Body;

  get isFast(): boolean {
    return this.body.velocity.x > 50;
  }

  update(): void {
    this.setVisible(this.isFast);
  }
}

export class Frog extends Phaser.Physics.Arcade.Sprite {
  private readonly jump = () => this.leap();

  update(): void {
    this.jump();
  }

  private leap(): void {
    this.setVelocityY(-50);
  }
}

export class Wide extends Phaser.Physics.Arcade.Sprite {
  constructor(scene: Phaser.Scene) {
    super(scene, 0, 0, "wide");
    scene.physics.add.existing(this);
    const slow = this.texture.key === "wide";
    this.setVelocityX(slow ? 1 : 2);
  }

  update(): void {}
}

export class Coin extends Thing {
  update(): void {}
}
