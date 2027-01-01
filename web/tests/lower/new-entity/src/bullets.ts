// `new Bullet(at, 30)` of a class that exactly one defineEntity has makes the whole entity, with its body and its collider, and
// so does `Mine.spawn({ ... })`. The constructor is handed the values, and what it sets is how the entity starts. What a spawn
// gives is set after it.
import { Events, on, Physics3D, simulate, Simulated, Vec3, type f32, type i32 } from "@purrnet/cheetah";

export class Bullet extends Simulated {
    hits: i32 = 0;

    constructor(at: Vec3, public speed: f32, splits: i32 = 0) {
        super();
        this.position = at;
        if (splits > 0) new Bullet(at.add(Vec3.up), speed / 2, splits - 1); // in its own constructor
    }

    @simulate fly(body: Physics3D.Body) {
        body.velocity = new Vec3(this.speed, 0, 0);
    }

    again(): Bullet {
        return new Bullet(this.position, this.speed * 2);
    }
}

/** Under one that is in an entity, and in none itself. */
export class Flare extends Bullet {
    constructor(at: Vec3) {
        super(at, 1);
    }
}

export class Glow extends Simulated {
    strength: f32;

    constructor(strength: f32 = 3) {
        super();
        this.strength = strength;
        this.position = new Vec3(strength, 0, 0);
    }
}

/** Its constructor sets what a spawn of it may give too: what the spawn gives is what it has then. */
export class Smoke extends Glow {
    wide: i32;

    constructor() {
        super(8);
        this.wide = 2;
    }
}

export class Shell extends Simulated {
    constructor(public power: i32) {
        super();
        this.position = new Vec3(0, power, 0);
    }
}

export class Mine extends Simulated {
    armed = false;
}

export class Marker extends Simulated {
    seen: i32 = 0;
}

export class Gun extends Simulated {
    last: Bullet | null = null;
    fired: Bullet[] = [];
    mine = new Mine();
    heat: i32 = 0;

    private next(): i32 {
        return ++this.heat;
    }

    @on(Events.Started) static open() {
        new Gun();
        new Marker();
        new Mine().armed = true;
    }

    @simulate shoot() {
        new Bullet(this.position, 300);
        this.last = new Bullet(new Vec3(this.next(), 0, 0), this.next(), 2);
        this.last.hits = 1;
        this.fired.push(new Bullet(this.position, 5), this.last.again());
        new Bullet(Vec3.zero, 1).giveOwnership(this.owner);
        const shell = new Shell(this.heat);
        shell.power += 1;
        new Flare(this.position);
        for (let i: i32 = 0; i < 2; i++) new Marker().seen = i;
        [1, 2].forEach((n) => new Shell(n));
        Mine.spawn();
        Mine.spawn({ armed: true, position: this.position, rotation: this.rotation });
        Marker.spawn();
        Marker.spawn({ seen: this.next(), owner: this.owner }).seen += 1;
        const under = Marker.spawn({ parent: this, localPosition: Vec3.up });
        under.seen = Marker.spawn({ seen: 4, position: Vec3.up }).seen;
        const glow = Smoke.spawn({ strength: this.next(), wide: 4, position: new Vec3(1, 2, 3) });
        glow.strength += glow.wide;
    }
}
