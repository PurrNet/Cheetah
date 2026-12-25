import {
    Events, Input, Simulated, Vec3,
    noPlayer, on, simulate,
    type Devices, type f32, type i32,
} from '@purrnet/cheetah';
import { START_ACTIVE, START_HP, START_SPEED, START_TAG, STEP_DELTA } from './constants';

export class Controls extends Input {
    fire = false;

    sample(devices: Devices) {
        this.fire = devices.keyboard.space.down;
    }
}

export class Fighter extends Simulated {
    hp: i32 = START_HP;
    speed: f32 = START_SPEED;
    active: boolean = START_ACTIVE;
    tag: string = START_TAG;

    @on(Events.PlayerJoined)
    static joined(e: Events.PlayerJoined) {
        Fighter.spawn({ position: new Vec3(0, 0, 0), owner: e.player });
        Fighter.spawn({ position: new Vec3(5, 0, 0), owner: noPlayer });
    }

    @simulate
    step(controls: Controls) {
        if (this.active && controls.fire && this.hp > 0) {
            this.hp -= STEP_DELTA;
        }
    }
}
