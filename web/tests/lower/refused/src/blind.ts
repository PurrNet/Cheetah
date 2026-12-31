// What games often write that is refused, said in TypeScript's words with what to write (web/tests/lower.mjs).
import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class Kart extends Simulated {
    lap: i32 = 0;
    speed = 1;

    @simulate drive() {
        const bar = Math.floor(this.speed / 4);
        this.lap = (this.lap + bar) % 3;
        this.lap = this.speed % 3; // expect: PTS0005 includes: this.speed % 3 may be a fraction, and an i32 is needed.
        this.respawn();
        this.steer(1);
        this.follow([]);
        let half = this.speed / 2;
        half += 1;
        this.lap = half; // expect: PTS0005
        this.lap = this.speed > 0 ? Math.ceil(this.speed) : 0.5; // expect: PTS0005
        const mixed = this.speed > 0 ? this.lap / 2 : 0;
        this.lap = mixed; // expect: PTS0005
        let place = -1;
        for (const kart of Kart.findAll()) place = kart.speed;
        this.lap = place; // expect: PTS0005
    }

    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) {
        const lane: i32 = e.player % 4; // expect: PTS0002 includes: count them in a static i32 field
        Kart.spawn({ lap: lane });
    }

    respawn() {
        this.snap();
    }

    steer(amount: number) {
        amount = amount * 2;
        this.speed = amount;
    }

    follow(ahead: Kart[]) {
        ahead = []; // expect: PTS0002 includes: Parameters are read-only in simulated code.
        this.lap = ahead.length;
    }
}
