import Phaser from "phaser";
import type { Keys } from "./keys";

export class Fish extends Phaser.GameObjects.Image {
    score = 0;
    private stunned = 0;

    constructor(scene: Phaser.Scene, x: number, y: number, private keys: Keys) {
        super(scene, x, y, "fish");
        this.setDepth(2).setTint(0xffb347);
        scene.add.existing(this);
    }

    update(time: number, delta: number): void {
        if (this.stunned > 0) {
            this.stunned -= delta;
            if (this.stunned <= 0) this.setAlpha(1);
            return;
        }
        if (this.keys.left) this.angle -= 4;
        if (this.keys.right) this.angle += 4;
        if (this.keys.forward) {
            this.x += Math.cos(this.rotation) * 6;
            this.y += Math.sin(this.rotation) * 6;
        }
        this.setFlipY(Math.abs(this.angle) > 90);
    }

    eat(): void {
        this.score++;
        this.setScale(1 + this.score * 0.1);
    }

    bitten(): void {
        if (this.stunned > 0) return;
        this.score--;
        this.stunned = 510;
        this.setAlpha(0.4).setScale(1);
        this.x -= 40;
    }
}
