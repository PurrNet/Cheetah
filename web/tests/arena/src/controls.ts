// Player input for the 3D Arena conformance game (web/tests/arena.mjs): WASD / arrow movement and Space to fire.
import { Input, Vec2, type Devices } from "@purrnet/cheetah";

export class ArenaControls extends Input {
    move = Vec2.zero;
    fire = false;

    sample(devices: Devices) {
        const k = devices.keyboard;
        let x = 0;
        let y = 0;
        if (k.a.pressed || k.leftArrow.pressed) x -= 1;
        if (k.d.pressed || k.rightArrow.pressed) x += 1;
        if (k.w.pressed || k.upArrow.pressed) y += 1;
        if (k.s.pressed || k.downArrow.pressed) y -= 1;
        this.move = new Vec2(x, y);
        this.fire = k.space.down || k.space.pressed;
    }
}
