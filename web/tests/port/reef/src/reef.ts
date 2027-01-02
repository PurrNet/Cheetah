import Phaser from "phaser";
import { Crab, Rock } from "./crab";
import { Eel } from "./eel";
import { Fish } from "./fish";
import { Keys } from "./keys";
import { Pearl } from "./pearl";

export class Reef extends Phaser.Scene {
    fish!: Fish;
    pearls: Pearl[] = [];
    eels: Eel[] = [];
    crab!: Crab;
    private score!: Phaser.GameObjects.Text;

    constructor() {
        super("reef");
    }

    create(): void {
        this.draw("fish", 32, 16);
        this.draw("pearl", 12, 12);
        this.draw("eel", 36, 10);
        this.draw("tail", 20, 6);
        this.draw("crab", 24, 14);
        this.draw("rock", 20, 40);
        this.fish = new Fish(this, 100, 300, new Keys());
        for (const x of [400, 700, 1000]) this.pearls.push(new Pearl(this, x, 300));
        this.eels.push(new Eel(this, 600, 300, 100), new Eel(this, 2000, 300, 100));
        this.crab = new Crab(this, 1200, 60);
        this.physics.add.collider(this.crab, [new Rock(this, 1100, 60), new Rock(this, 1300, 60)], () => this.crab.turn());
        this.score = this.add.text(10, 10, "0").setScrollFactor(0);
        this.cameras.main.startFollow(this.fish);
    }

    update(time: number, delta: number): void {
        this.fish.update(time, delta);
        for (const pearl of this.pearls) {
            pearl.update(time, delta);
            if (pearl.taken || Phaser.Math.Distance.BetweenPoints(this.fish, pearl) > 30) continue;
            pearl.take();
            this.fish.eat();
        }
        for (const eel of this.eels) {
            eel.update();
            if (Phaser.Math.Distance.BetweenPoints(this.fish, eel) < 30) this.fish.bitten();
        }
        this.crab.update();
        this.score.setText(`${this.fish.score}`);
    }

    /** A texture with no file: a light ellipse. */
    private draw(name: string, width: number, height: number): void {
        this.make.graphics().fillStyle(0xffffff).fillEllipse(width / 2, height / 2, width, height).generateTexture(name, width, height).destroy();
    }
}
