// The game web/tests/page_bench.mjs times: a crowd that stands or walks, one that comes and goes, one whose objects each
// run a @view, and one that says something every tick.
import {
    command, Events, local, Match, MatchEvent, on, Quat, simulate, Simulated, Vec3, view,
    type i32, type Sender,
} from "@purrnet/cheetah";
import type { Object3D } from "three";

/** What the page's side ran, which the bench checks. */
export const seen = { looked: 0, heard: 0 };

/** What fill() makes. */
export const MEMBERS = 1, GUESTS = 2, WATCHED = 3, CALLERS = 4;

/** One of the crowd: walks in a circle at its speed, and stands at 0. */
export class Member extends Simulated {
    speed = 0;
    health = 100;
    steps: i32 = 0;

    @simulate walk() {
        if (this.speed === 0) return;
        this.steps += 1;
        this.rotation = this.rotation.mul(Quat.axisAngle(Vec3.up, Match.deltaTime));
        this.position = this.position.add(this.rotation.rotate(Vec3.forward).scale(this.speed * Match.deltaTime));
    }
}

/** One that stands till its tick comes, and is followed by another. */
export class Guest extends Simulated {
    health = 100;
    leaves: i32 = 0;

    @simulate wait() {
        if (Match.tick >= this.leaves) this.destroy();
    }
}

/** One whose object runs a @view each frame. */
export class Watched extends Simulated {
    health = 100;

    @view look(model: Object3D) { model.visible = this.health > 0; seen.looked++; }
}

export class Said extends MatchEvent {
    amount: i32 = 0;
}

/** One that says something each tick, which this machine hears. */
export class Caller extends Simulated {
    @simulate call() { this.send(Said, { amount: 1 }); }
    @on(Said) @local hear(said: Said) { seen.heard += said.amount; }
}

/** The one that makes them. */
export class Director extends Simulated {
    /** Guests that arrive each tick, and how long each stays. */
    arrive: i32 = 0;
    stay: i32 = 0;
    made: i32 = 0;

    /** Where the `i`th stands: rows of a hundred. */
    static place(i: i32): Vec3 {
        const row = Math.floor(i / 100);
        return new Vec3((i - row * 100) * 1.5, 0, row * 1.5);
    }

    @on(Events.Started) static start() { Director.spawn({}); }

    /** Makes `count` of `kind`, every `step`th of the members walking (0: none). */
    @command fill(kind: i32, count: i32, step: i32, sender?: Sender) {
        for (let i: i32 = 0; i < count; i++) {
            const position = Director.place(i);
            if (kind === 1) {
                let speed = 0;
                if (step > 0) {
                    const turn = Math.floor(i / step);
                    if (i - turn * step === 0) speed = 2;
                }
                Member.spawn({ position, speed });
            }
            if (kind === 2) Guest.spawn({ position, leaves: Match.tick + 2 + i });
            if (kind === 3) Watched.spawn({ position });
            if (kind === 4) Caller.spawn({ position });
        }
        if (kind === 2) {
            this.arrive = step;
            this.stay = count;
        }
    }

    @simulate direct() {
        for (let i: i32 = 0; i < this.arrive; i++) {
            Guest.spawn({ position: Director.place(this.made % 10000), leaves: Match.tick + 1 + this.stay });
            this.made += 1;
        }
    }
}
