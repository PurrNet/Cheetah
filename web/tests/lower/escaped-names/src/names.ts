import { type i32, Events, on, simulate, Simulated } from "@purrnet/cheetah";

enum Gait { walk, parallel, fail }
interface Mark { system: i32; with: i32 }

export class Runner extends Simulated {
    minimum: i32 = -2147483648;
    large = 1e30;
    fail = 0;
    fail_ = 0;
    try = 0;
    purr_x = 0;
    café = 0;
    $speed = 0;
    PurrEsc_24_73_70_65_65_64 = 0;
    // The match's own words, for a field, a struct's, a choice, a parameter and a local
    parallel: Gait = Gait.walk;
    indexed: Mark[] = [];
    component: i32 = 0;

    @on(Events.Started) static start() { Runner.spawn(); }

    @simulate step() {
        const Runner = this.large;
        const Runner_ = this.fail;
        this.minimum = -2147483648;
        this.large = - -Runner + Runner_;
        const $offset = this.try + this.café;
        this.fail += this.fail_ + $offset;
        this.purr_x += this.$speed + this.PurrEsc_24_73_70_65_65_64;
        const system = this.twice(this.component);
        for (const mut of this.indexed) this.component += mut.system + mut.with;
        this.indexed.push({ system, with: 1 });
        this.parallel = this.parallel === Gait.parallel ? Gait.fail : Gait.parallel;
    }

    twice(without: i32): i32 {
        return without * 2;
    }
}
