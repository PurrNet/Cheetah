// A script picks itself or another it points at, `near ? near : this`: the local, the argument, the return and the field.
import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class Unit extends Simulated {
    hp: i32 = 10;

    hurt(by: i32) { this.hp -= by; }
}

export class Hero extends Unit {
    near: Hero | null = null;
    boss: Unit | null = null;
    last: Hero | null = null;
    anyone: Simulated | null = null;

    @on(Events.Started) static begin() { Hero.spawn({ }); }

    @simulate step() {
        const one = this.near !== null ? this.near : this;
        one.hurt(1);
        const two = this.hp > 2 ? this : this.near;
        if (two) two.hurt(1);
        const above: Unit = this.boss ? this.boss : this;
        above.hurt(1);
        const other = this.hp > 3 ? (this) : this.boss;
        if (other) other.hurt(1);
        const none = this.hp > 4 ? this : null;
        if (none) none.hurt(1);
        this.last = this.near ? this.near : this;
        this.anyone = this.near ? this.near : this;
        this.anyone = this.anyone ? this.anyone : this.near;
        this.anyone = this.anyone ? this.anyone : this;
        this.heal(this.near ? this.near : this);
        this.pick().hurt(1);
    }

    pick(): Hero { return this.near ? this.near : this; }

    heal(who: Unit) { who.hp += 1; }
}
