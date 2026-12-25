// What games often write that is refused, said in TypeScript's words with what to write (web/tests/lower.mjs).
import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class Kart extends Simulated {
    lap: i32 = 0;
    speed = 1;

    @simulate drive() {
        const bar = Math.floor((this.lap - 1) / 4);
        this.lap = (this.lap + bar) % 3; // expect: PTS0002 includes: const index: i32 = Math.floor(x)
        this.speed = this.speed % 3; // expect: PTS0002 includes: Math.trunc(a / b)
        this.respawn();
        this.steer(1);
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
        amount = amount * 2; // expect: PTS0002
        this.speed = amount;
    }
}
