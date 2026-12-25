// The lowering's golden test of classes under classes (web/tests/lower.mjs): a component a
// class, an entry a class under overrides, regions, a method compiled for a class under it, super, a call through a
// reference that tests the class, instanceof, abstract classes and methods. expected.purr is its Purr.
import {
    after, before, command, Events, MatchEvent, on, simulate, Simulated, View, type i32, type Sender,
} from "@purrnet/cheetah";

/** The page's: what a hit shows. */
function flash(_left: number): void {}

/** A knock on a crate, which a chest hears its own way. */
export class Knock extends MatchEvent {
    times: i32 = 1;
}

/** What swings: each kind fires its own way. */
export abstract class Weapon extends Simulated {
    level: i32 = 1;
    timer: i32 = 0;
    shots: i32 = 0;

    /** One system for each class under it with its own fire: Aura_swing, Blade_swing. */
    @simulate swing() {
        this.timer -= 1;
        if (this.timer <= 0) {
            this.timer = 3;
            this.fire();
            this.shots += 1;
        }
    }

    abstract fire(): void;

    power(): i32 {
        return this.level;
    }
}

export class Aura extends Weapon {
    radius: i32 = 2;
    pulses: i32 = 0;

    fire() {
        this.pulses += this.radius * this.level;
    }

    override power(): i32 {
        return super.power() * this.radius;
    }
}

export class Blade extends Weapon {
    swings: i32 = 0;

    fire() {
        this.swings += 1;
        this.level = Math.trunc(this.swings / 4 + 1);
    }
}

/** A unit of the arena, never one of its own: a soldier, a harvester or an elite. */
export abstract class Unit extends Simulated {
    hp: i32 = 10;
    ticks: i32 = 0;
    state: i32 = 0;
    target: Unit | null = null;
    gear: Weapon | null = null;
    strength: i32 = 0;
    seen: i32 = 0;
    cap: i32 = 0;
    static made: i32 = 0;

    @simulate tick() {
        this.ticks += 1;
        this.cap = this.maxHealth();
        if (this.gear !== null) this.strength = this.gear.power();
        const t = this.target;
        if (t instanceof Harvester && t.carried > 3) this.seen += 1;
        if (!(t instanceof Harvester)) this.seen += 10;
        if (t instanceof Unit) this.seen += 100;
        if (t !== null && this.ticks % 3 === 0) t.takeDamage(2);
    }

    takeDamage(amount: i32) {
        this.hp -= amount - this.armor();
        const left = this.hp;
        View(() => flash(left));
        if (this.hp <= 0) this.state = 2;
    }

    abstract armor(): i32;

    maxHealth(): i32 {
        return 100;
    }

    /** A command of the class above, sent for any unit. */
    @command heal(by: i32, sender?: Sender) {
        if (sender === this.owner) this.hp += by;
    }
}

export class Soldier extends Unit {
    armor(): i32 {
        return 0;
    }
}

export class Harvester extends Unit {
    carried: i32 = 0;
    hits: i32 = 0;

    /** An override with no mark: a tick of the match's, as what it replaces is. */
    override tick() {
        super.tick();
        this.carried += this.armor();
        if (Harvester.made > 4) this.carried += 1;
        if (this.carried > 5) this.state = 1;
    }

    override takeDamage(amount: i32) {
        super.takeDamage(amount);
        this.hits += 1;
        this.carried = 0;
    }

    armor(): i32 {
        return 1;
    }

    override maxHealth(): i32 {
        return 80;
    }
}

export class Elite extends Harvester {
    rank: i32 = 1;

    override armor(): i32 {
        return 1 + this.rank;
    }

    override maxHealth(): i32 {
        return 70 + this.rank;
    }
}

export class Crate extends Simulated {
    opened: i32 = 0;
    knocks: i32 = 0;

    /** After every unit's tick: Unit's and its overrides', and so is Chest's override, unmarked. */
    @simulate @after(Unit.prototype.tick) update() {
        this.opened += 1;
    }

    @on(Knock) knocked(k: Knock) {
        this.knocks += k.times;
    }
}

export class Chest extends Crate {
    gold: i32 = 5;

    override update() {
        super.update();
        this.gold += 2;
    }

    override knocked(k: Knock) {
        super.knocked(k);
        this.gold += k.times * 10;
    }
}

export class Knocker extends Simulated {
    box: Crate | null = null;
    ticks: i32 = 0;

    /** Before each weapon's swing: the systems of the classes under Weapon. */
    @simulate @before(Weapon.prototype.swing) knock() {
        this.ticks += 1;
        if (this.box !== null) this.box.send(Knock, { times: this.ticks });
    }
}

/** Every unit, a harvester among them or not. */
export class Tally extends Simulated {
    total: i32 = 0;
    harvesters: i32 = 0;
    carried: i32 = 0;

    @simulate count() {
        this.total = 0;
        this.harvesters = 0;
        this.carried = 0;
        for (const unit of Unit.findAll()) {
            this.total += unit.hp;
            if (unit instanceof Harvester) {
                this.harvesters += 1;
                this.carried += unit.carried;
            }
        }
    }

    @on(Events.Started) static start() {
        const aura = Aura.spawn({ radius: 3 });
        const blade = Blade.spawn({ level: 2 });
        const a = Soldier.spawn({ hp: 20, gear: blade });
        const h = Harvester.spawn({ carried: 2, hp: 15, target: a, gear: aura });
        Soldier.spawn({ hp: 30, target: h });
        const e = Elite.spawn({ rank: 2, hp: 40, target: h });
        Soldier.spawn({ hp: 50, target: e });
        Unit.made = 5;
        Tally.spawn({});
        Crate.spawn({});
        const chest = Chest.spawn({ gold: 6 });
        Knocker.spawn({ box: chest });
    }
}
