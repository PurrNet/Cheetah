import { absolute, dontExtrapolate, Events, Input, on, simulate, Simulated, Vec3, type Devices } from '@purrnet/cheetah';

/** What a late player's guessed input does with each field. */
export class Aim extends Input {
    @absolute at = Vec3.zero;      // kept for as long as the guess goes on
    @dontExtrapolate jump = false;     // at its default from the guess's first tick
    move = 0;                      // kept for 0.15 s, then at its default

    sample(devices: Devices) {
        this.jump = devices.keyboard.space.pressed;
        this.move = devices.gamepad.leftStick.x;
    }
}

export class Walker extends Simulated {
    target = Vec3.zero;
    jumps = 0;
    speed = 0;

    @on(Events.PlayerJoined)
    static joined(e: Events.PlayerJoined) {
        Walker.spawn({ position: Vec3.zero, owner: e.player });
    }

    @simulate
    step(aim: Aim) {
        this.target = aim.at;
        if (aim.jump) this.jumps += 1;
        this.speed = aim.move;
    }
}
