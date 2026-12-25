import { Input, type Devices, type f32 } from "@purrnet/cheetah";

/** A player's input each tick, from A and D or the arrow keys, and W, Up or Space to jump. Read on their machine and sent to the match. */
export class Controls extends Input {
    run: f32 = 0;
    jump = false;

    sample(devices: Devices) {
        const k = devices.keyboard;
        this.run = (k.d.pressed || k.rightArrow.pressed ? 1 : 0) - (k.a.pressed || k.leftArrow.pressed ? 1 : 0);
        this.jump = k.w.down || k.upArrow.down || k.space.down;
    }
}
