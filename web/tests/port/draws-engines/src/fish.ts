import type { AnimatedSprite, Container, Sprite, Text, Ticker } from 'pixi.js';

export class Fish {
    size = 1;
    private tired = 0;
    declare view: Container;
    declare eye: Sprite;
    declare swims: AnimatedSprite;
    declare name: Text;

    update(ticker: Ticker) {
        this.tired += ticker.deltaMS / 1000;
        this.view.x += this.size;
        this.eye.y = Math.sin(this.tired);
        this.eye.tint = 0xff0000;
        this.swims.animationSpeed = this.size;
        this.name.text = `${this.size}`;
        if (this.tired > 3) {
            this.swims.stop();
            this.view.alpha = 0.5;
            this.tired = 0;
        }
    }
}

export function show(fish: Fish) {
    fish.view.addChild(fish.eye, fish.swims);
}
