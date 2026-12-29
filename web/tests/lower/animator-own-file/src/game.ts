// A dancer whose controller is defined in a file of its own
import { Events, PurrAnimator, Simulated, defineEntity, on, simulate } from "@purrnet/cheetah";
import type { f32 } from "@purrnet/cheetah";
import { Rig } from "./rig.js";

export class Dancer extends Simulated {
    speed: f32 = 1;

    @simulate step(anim: PurrAnimator) {
        anim.setFloat("speed", this.speed);
    }
}

export const DancerEntity = defineEntity({ dancer: Dancer, anim: new PurrAnimator({ controller: Rig }) });

export class Game extends Simulated {
    @on(Events.Started) static begin() {
        DancerEntity.spawn({ dancer: { speed: 2 } });
    }
}
