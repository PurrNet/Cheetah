import Phaser from "phaser";

export class Pearl extends Phaser.GameObjects.Image {
    taken = false;
    private age = 0;
    private wait = 0;

    constructor(scene: Phaser.Scene, x: number, private floor: number) {
        super(scene, x, floor, "pearl");
        scene.add.existing(this);
    }

    update(time: number, delta: number): void {
        this.age += delta;
        this.y = this.floor + Math.sin(this.age / 500) * 8;
        if (!this.taken) return;
        this.wait -= delta;
        if (this.wait > 0) return;
        this.taken = false;
        this.setVisible(true);
    }

    take(): void {
        this.taken = true;
        this.wait = 2010;
        this.setVisible(false);
    }
}
