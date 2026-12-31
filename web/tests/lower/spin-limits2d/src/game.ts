// How fast 2D bodies spin at most, which is one limit for all of them.
import { defineEntity, Events, on, Physics2D, simulate, Simulated, type f32 } from "@purrnet/cheetah";

export class Wheel extends Simulated {
    most: f32 = 0;

    @simulate tire() {
        this.most = Physics2D.maxSpin;
        if (this.most > 1) Physics2D.maxSpin -= 1;
    }

    @on(Events.Started) static start() {
        Physics2D.maxSpin = 40;
        Top.spawn();
    }
}

export const Top = defineEntity({ wheel: Wheel, body: new Physics2D.Body(), round: new Physics2D.CircleCollider() });
