// One 2D body has no limit of its own on how fast it spins, by either name.
import { defineEntity, Events, on, Physics2D, simulate, Simulated } from "@purrnet/cheetah";

export class Wheel extends Simulated {
    @simulate slow(body: Physics2D.Body) {
        body.maxAngularVelocity = 7; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: A 2D body has no spin limit of its own. Set Physics2D.maxSpin for all of them.
    }
    @simulate slowed(body: Physics2D.Body) {
        if (body.maxSpin > 7) this.destroy(); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: A 2D body has no spin limit of its own. Set Physics2D.maxSpin for all of them.
    }
    @simulate others() {
        for (const top of Top.findAll()) top.body.maxSpin = 7; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: A 2D body has no spin limit of its own. Set Physics2D.maxSpin for all of them.
    }
    @simulate read() {
        for (const top of Top.findAll()) if (top.body.maxAngularVelocity > 7) top.destroy(); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: A 2D body has no spin limit of its own. Set Physics2D.maxSpin for all of them.
    }

    @on(Events.Started) static start() {
        Physics2D.maxAngularVelocity = 7; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: has no writable setting maxAngularVelocity
        Coin.spawn();
        Top.spawn({ body: { maxAngularVelocity: 7 } }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: A 2D body has no spin limit of its own. Set Physics2D.maxSpin for all of them.
    }
}

export const Top = defineEntity({ wheel: Wheel, body: new Physics2D.Body(), round: new Physics2D.CircleCollider() });
export const Coin = defineEntity({
    body: new Physics2D.Body({ maxSpin: 7 }), // expect: PTS0010 PTS0002 // expect: PTS0002 includes: A 2D body has no spin limit of its own. Set Physics2D.maxSpin for all of them.
    round: new Physics2D.CircleCollider(),
});
