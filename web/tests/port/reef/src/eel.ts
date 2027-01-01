import Phaser from "phaser";

/** Swims from side to side, with a tail that wags. */
export class Eel extends Phaser.GameObjects.Container {
    age = 0;
    private speed = 3;
    private tail: Phaser.GameObjects.Image;

    constructor(scene: Phaser.Scene, private middle: number, y: number, private reach: number) {
        super(scene, middle, y);
        this.tail = scene.add.image(-18, 0, "tail").setOrigin(1, 0.5);
        this.add(this.tail);
        this.add(scene.add.image(0, 0, "eel"));
        scene.add.existing(this);
    }

    update(): void {
        this.age++;
        this.x += this.speed;
        if (Math.abs(this.x - this.middle) > this.reach) {
            this.speed = -this.speed;
            this.scaleX = -this.scaleX;
        }
        this.tail.rotation = Math.sin(this.age / 6) * 0.5;
    }
}
