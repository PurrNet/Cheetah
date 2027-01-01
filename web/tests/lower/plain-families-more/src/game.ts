// Families of classes held other ways: by an interface, a class that isn't abstract with one under it, one class that may
// be null, and in lists, Maps, structs and another class's fields
import { Events, Match, on, Simulated, simulate, Vec3, type f32, type i32 } from "@purrnet/cheetah";

/** Its method is every Order's too. */
export interface Rated { rate(by: i32): i32 }
/** What a guard's order can do. Not every one has an end. */
export interface Order extends Rated {
    readonly name: string;
    run(guard: Guard): boolean;
    end?(guard: Guard, why: i32): void;
    begin?: (guard: Guard) => void;
}

export class Stand implements Order {
    name = "stand";
    run(): boolean { return false; }
    rate(): i32 { return 1; }
}

export class Walk implements Order {
    name = "walk";
    /** A field of its own called what the family's is. */
    kind: i32 = 3;
    left: f32;
    constructor(public to: Vec3, seconds: number) { this.left = seconds; }
    static home(): Walk { return new Walk(Vec3.zero, 2); }
    run(guard: Guard): boolean {
        this.left -= Match.deltaTime;
        guard.steps += this.kind;
        return this.left <= 0;
    }
    begin(guard: Guard): void { guard.why = 0; }
    end(guard: Guard, why: i32): void { guard.why = why; }
    rate(by: i32): i32 { return by * this.kind; }
}

/** One that isn't abstract, and one under it. */
export class Weapon {
    ammo: i32 = 6;
    damage(): i32 { return 1; }
    fire(): boolean {
        if (this.ammo <= 0) return false;
        this.ammo--;
        return true;
    }
    static of(level: i32): Weapon { return level > 1 ? new Rocket(level) : new Weapon(); }
}
export class Rocket extends Weapon {
    ammo: i32 = 2;
    constructor(public level: i32) { super(); }
    override damage(): i32 { return super.damage() * 5 * this.level; }
    override fire(): boolean { return super.fire() && this.reload(); }
    private reload(): boolean { this.ammo += this.level > 2 ? 1 : 0; return true; }
}

/** One class, which may be null. */
export class Alarm {
    rings: i32 = 0;
    constructor(readonly loud: boolean = false) {}
    ring(): void { this.rings += this.loud ? 2 : 1; }
}

export interface Slot { weapon: Weapon; spare: Weapon | null; count: i32 }

/** A class of its own that keeps one of a family. */
export class Hands {
    held: Weapon | null = null;
    swaps: i32 = 0;
    swap(to: Weapon | null): void { this.held = to; this.swaps++; }
    shoot(): i32 { return this.held !== null && this.held.fire() ? this.held.damage() : 0; }
}

export class Guard extends Simulated {
    order: Order | null = null;
    orders: Order[] = [];
    named = new Map<string, Order>();
    weapon = new Weapon();
    best: Weapon = new Rocket(3);
    slot: Slot = { weapon: new Rocket(2), spare: null, count: 1 };
    hands = new Hands();
    alarm: Alarm | null = null;
    alarms: Alarm[] = [];
    steps: i32 = 0;
    why: i32 = 0;
    hits: i32 = 0;
    says: string = "";

    give(order: Order | null): void {
        this.order?.end?.(this, 1);
        this.order = order;
        if (order?.begin !== undefined) order.begin(this);
    }

    /** One of its own, made here. */
    next(): Order {
        if (this.steps > 5) return Walk.home();
        return new Stand();
    }

    @simulate work() {
        if (this.order === null) this.give(this.next());
        else if (this.order.run(this)) {
            this.says = this.order.name;
            this.give(null);
        }
        this.orders.push(new Walk(new Vec3(1, 0, 0), 0.5), new Stand());
        for (const order of this.orders) {
            if (order instanceof Walk) order.left += 1;
            this.says += order.name;
            this.steps += order.rate(2);
        }
        this.named.set("a", this.next());
        const a = this.named.get("a");
        if (a) this.says += a.name;
        const last = this.orders.pop();
        if (last) this.give(last);
    }

    @simulate arm() {
        if (this.weapon.fire()) this.hits += this.weapon.damage();
        if (this.weapon instanceof Rocket && this.weapon.level > 1) this.hits++;
        this.weapon = Weapon.of(this.hits);
        this.slot.weapon.fire();
        this.slot.spare = this.slot.spare === null ? new Rocket(4) : null;
        this.slot.spare?.fire();
        this.hands.swap(new Rocket(1));
        this.hits += this.hands.shoot();
        this.hits += this.hands.held?.ammo ?? 0;
        const mine: Weapon = this.hits > 4 ? new Rocket(1) : new Weapon();
        mine.fire();
        this.best = mine;
    }

    @simulate ring() {
        if (!this.alarm) this.alarm = new Alarm(true);
        this.alarm.ring();
        this.alarm?.ring();
        if (this.alarm.rings > 8) this.alarm = null;
        this.alarms.push(new Alarm());
        this.alarms[0]!.ring();
        this.steps += this.alarm ? this.alarm.rings : 0;
    }

    @on(Events.PlayerJoined) static joined(_e: Events.PlayerJoined) { Guard.spawn({ order: new Stand(), weapon: new Rocket(1) }); }
}
