import Phaser from "phaser";

/** Walks to and fro between two rocks. */
export class Crab extends Phaser.Physics.Arcade.Image {
    private speed = 120;

    constructor(scene: Phaser.Scene, x = 0, y = 0) {
        super(scene, x, y, "crab");
        scene.add.existing(this);
        scene.physics.add.existing(this);
        this.setSize(24, 14);
    }

    update(): void {
        this.setVelocityX(this.speed);
        this.setFlipX(this.speed < 0);
    }

    turn(): void {
        this.speed = -this.speed;
    }
}

export class Rock extends Phaser.Physics.Arcade.Image {
    constructor(scene: Phaser.Scene, x = 0, y = 0) {
        super(scene, x, y, "rock");
        scene.add.existing(this);
        scene.physics.add.existing(this, true);
        this.setSize(20, 40);
    }
}
