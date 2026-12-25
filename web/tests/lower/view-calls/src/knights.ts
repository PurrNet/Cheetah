// The lowering's golden test of a View with a name (web/tests/lower.mjs): a @viewCall method
// is the page's, and its call in simulated code is the send of its event. Its own entity, another entity, a static
// one, { verified: true }, defaults, an enum, text, a vector and an entity handed, an override under a class that has
// one, a call from a helper, and plain calls from the page's own code. expected.purr is its Purr.
import {
    Events, MatchEvent, on, simulate, Simulated, Vec3, view, View, viewCall, type i32, type f32,
} from "@purrnet/cheetah";

/** The page's: what a hit sounds like. */
function play(_sound: string, _loud: number): void {}

export enum Blow { Light, Heavy }

export class Struck extends MatchEvent {
    amount: i32 = 1;
}

/** The page's scoreboard: a static view call needs no entity. */
export class Banner extends Simulated {
    static shown: i32 = 0;

    @viewCall static flash(hp: i32, who: string) {
        play(who, hp);
    }

    @viewCall({ verified: true }) static tolled(tick: i32) {
        play("toll", tick);
    }

    @simulate static toll() {
        Banner.shown += 1;
        if (Banner.shown % 16 === 0) Banner.tolled(Banner.shown);
    }
}

export class Knight extends Simulated {
    hp: i32 = 10;
    rival: Knight | null = null;

    @on(Struck) hurt(struck: Struck) {
        this.hp -= struck.amount;
        this.playHit(struck.amount);                                  // its own entity, the default it leaves out
        if (struck.amount > 4) this.playHit(struck.amount, Blow.Heavy);
        if (this.rival !== null) this.rival.cheer(0.5, new Vec3(0, 1, 0)); // the other knight's object plays it
        if (this.hp <= 0) {
            this.playDeath();
            Banner.flash(this.hp, "the knight");                      // a static one: no entity
        }
        this.reel();
    }

    /** A helper: its send names the entity the helper is handed. */
    reel() {
        if (this.hp < 3) this.said("low", this.rival);
    }

    @viewCall playHit(amount: i32, blow: Blow = Blow.Light) {
        play(blow === Blow.Heavy ? "thud" : "tap", amount);
        this.glow();                                                  // the page's own call: it runs now
    }

    @viewCall cheer(loud: f32, at: Vec3) {
        play("cheer", loud + at.y);
    }

    @viewCall({ verified: true }) playDeath() {
        play("death", 1);
    }

    @viewCall said(words: string, to: Knight | null, loud: boolean = false, times: i32 = -1) {
        play(words, to ? to.hp : times);
        if (loud) play(words, 2);
    }

    @viewCall glow() {
        play("glow", this.hp);
    }

    @view show() {
        if (this.hp === 1) this.glow();                               // from a view: a plain call
    }

    @simulate tick() {
        if (this.hp === 2) View(() => this.glow());                   // ...and from a View's lambda
    }
}

/** A class under one with a view call: its override plays in the marked method's place. */
export class Paladin extends Knight {
    faith: i32 = 3;

    override glow() {
        play("shine", this.faith);
    }

    @viewCall blessed() {
        play("blessed", this.faith);
    }

    @simulate pray() {
        this.faith += 1;
        if (this.faith % 8 === 0) {
            this.glow();                                              // the knight's event: the paladin's object plays its own
            this.blessed();
        }
    }
}

export class Game extends Simulated {
    @on(Events.Started) static start() {
        const first = Knight.spawn();
        Paladin.spawn({ hp: 9, rival: first });
    }

    @simulate static strike(knight: Knight) {
        if (knight.hp > 0) knight.send(Struck, { amount: 3 });
    }
}
