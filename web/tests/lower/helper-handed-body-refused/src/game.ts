// A helper that may be handed another object's body has a copy of it, which it can read and not set.
import { defineEntity, Events, Match, on, Physics2D, simulate, Simulated, Vec2, View } from "@purrnet/cheetah";

export class Crate extends Simulated {
    @simulate update(body: Physics2D.Body) {
        this.push(body);
        for (const other of CrateEntity.findAll()) this.push(other.body);
        const same = body;
        this.spin(same);
        for (const other of Crate.findAll()) other.stop(body);
        View(() => this.show(body)); // expect: PTS0007 includes: View(() => ...) can't call show: it changes spin
        this.hand(body);
    }

    @on(Events.Spawned) async later(body: Physics2D.Body) {
        await this.wait(body);
    }

    private push(body: Physics2D.Body) {
        body.velocity = Vec2.zero; // expect: PTS0002 includes: body is a copy here, so setting its velocity would change nothing. Return the value from push
    }

    private spin(body: Physics2D.Body) {
        body.spin = 1; // expect: PTS0002 includes: Return the value from spin
    }

    private stop(body: Physics2D.Body) {
        body.spin = 0; // expect: PTS0002 includes: Return the value from stop
    }

    private show(body: Physics2D.Body) {
        body.spin = 2;
    }

    // Its caller hands it its own, which may be another's
    private hand(body: Physics2D.Body) {
        this.push(body);
        this.set(body);
    }

    private set(body: Physics2D.Body) {
        body = new Physics2D.Body({}); // expect: PTS0002
        body.spin = 4;
    }

    private async wait(body: Physics2D.Body) {
        await Match.wait(1);
        body.spin = 5; // expect: PTS0002 includes: Return the value from wait
    }
}

export const CrateEntity = defineEntity({
    crate: Crate,
    body: new Physics2D.Body({}),
    box: new Physics2D.BoxCollider({ size: new Vec2(1, 1) }),
});
