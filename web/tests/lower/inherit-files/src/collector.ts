import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";
import { Coin } from "./coin.js";
import { JumpBoost } from "./jump_boost.js";
import { Pickup } from "./pickup.js";

export class Collector extends Simulated {
    score: i32 = 0;
    boosted = 0;
    /** Any simulated object: a call on it after instanceof is the narrowed class's. */
    near: Simulated | null = null;
    /** A Pickup: one under it after instanceof. */
    next: Pickup | null = null;

    @simulate collect() {
        for (const pickup of Pickup.findAll()) {        // every Coin and every JumpBoost
            if (pickup.position.distance(this.position) > 1) continue;
            this.score += pickup.points();              // the Coin's or the JumpBoost's
            if (pickup instanceof JumpBoost) this.boosted = pickup.duration;
            pickup.destroy();
        }
        const other = this.near;
        if (other instanceof JumpBoost) {
            other.lift();
            this.score += other.uses;
        }
        const next = this.next;
        if (next instanceof JumpBoost) next.lift();
    }

    @on(Events.Started) static start() {
        const coin = Coin.spawn({ bonusPoints: 7 });
        const boost = JumpBoost.spawn({});
        Collector.spawn({ near: boost, next: coin });
    }
}
