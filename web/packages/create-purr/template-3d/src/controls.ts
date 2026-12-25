import { Input, Vec2, type Devices } from "@purrnet/cheetah";

/** A player's input each tick, from WASD or the arrow keys. Read on their machine and sent to the match. */
export class Controls extends Input {
    move = Vec2.zero;

    sample(devices: Devices) {
        const k = devices.keyboard;
        const x = (k.d.pressed || k.rightArrow.pressed ? 1 : 0) - (k.a.pressed || k.leftArrow.pressed ? 1 : 0);
        const y = (k.w.pressed || k.upArrow.pressed ? 1 : 0) - (k.s.pressed || k.downArrow.pressed ? 1 : 0);
        this.move = new Vec2(x, y);
    }
}
