// @shouldPredict methods: what a player's machine predicts. Each is a predict of its own, and a method that code may call as well.
import {
    Events, Match, noPlayer, on, PlayerCamera, shouldPredict, simulate, Simulated, Vec3, view, defineEntity, Physics3D,
    type f32, type i32, type PlayerID,
} from "@purrnet/cheetah";

enum Mode { Idle, Chase, Flee }

export class Hero extends Simulated {
    hp: i32 = 10;

    get standing(): boolean { return this.hp > 0; }

    static of(player: PlayerID): Hero | null {
        for (const hero of Hero.findAll()) if (hero.owner === player) return hero;
        return null;
    }

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        Hero.spawn().giveOwnership(e.player);
        Enemy.spawn({ target: e.player });
        Boss.spawn({ target: e.player });
        Scout.spawn();
        Sleeper.spawn();
        Homing.spawn({ seeker: { target: e.player } });
    }

    @simulate hurt() { this.hp -= 1; }
}

export class Enemy extends Simulated {
    static alarm: boolean = false;
    target: PlayerID = noPlayer;
    hero: Hero | null = null;
    mode: Mode = Mode.Idle;
    hp: i32 = 3;
    seenAt: f32 = 0;
    marked: PlayerID[] = [];
    heat = new Map<PlayerID, f32>();

    /** Whether it goes after them. */
    @shouldPredict chasesMe(player: PlayerID): boolean { return this.target === player; }

    // What it calls reads the match too, and a class under it may have its own
    @shouldPredict near(player: PlayerID) { return this.reach() > this.distanceTo(player); }

    @shouldPredict seen(player: PlayerID): boolean {
        const camera = PlayerCamera.of(player), to = this.position.sub(camera.position);
        return to.length() < 40 && to.normalized().dot(camera.quaternion.rotate(new Vec3(0, 0, -1))) > 0.5;
    }

    @shouldPredict hated(player: PlayerID): boolean {
        console.log("asked in tick", Match.tick, `hp ${this.hp}`); // A line in the log changes nothing
        if (this.hp < 0) console.warn("hp below nothing");
        if (Enemy.alarm) return true;
        if (this.hero?.owner === player && this.hero.standing) return true;
        return this.marked.includes(player) || (this.heat.get(player) ?? 0) > 0.5;
    }

    @shouldPredict turns(player: PlayerID): boolean {
        switch (this.mode) {
            case Mode.Chase: return this.chasesMe(player);
            case Mode.Flee: return Match.time - this.seenAt < 2;
            default: return false;
        }
    }

    @shouldPredict crowded(player: PlayerID): boolean {
        let others = 0;
        for (const enemy of Enemy.findAll()) if (enemy !== this && enemy.chasesMe(player)) others += 1;
        return this.hp > 1 ? others > 2 : false;
    }

    reach(): f32 { return 10; }

    private distanceTo(player: PlayerID): f32 {
        const hero = Hero.of(player);
        return hero ? hero.position.distance(this.position) : 999;
    }

    // Code of a tick and the page call one as any other method
    @simulate think() {
        this.seenAt = Match.time;
        Enemy.alarm = this.hp > 5;
        for (const hero of Hero.findAll()) {
            this.hero = hero;
            if (!this.near(hero.owner)) continue;
            this.mode = this.chasesMe(hero.owner) ? Mode.Chase : Mode.Flee;
            this.marked.push(hero.owner);
            this.heat.set(hero.owner, 1);
        }
    }

    @view show() { if (this.chasesMe(this.owner)) console.log("mine"); }
}

// Its own in place of Enemy's, which it asks too; the others are Enemy's, with its reach
export class Boss extends Enemy {
    chasesMe(player: PlayerID): boolean { return super.chasesMe(player) || this.hp < 2; }
    reach(): f32 { return 30; }
}

// It has Enemy's, as they are
export class Scout extends Enemy {
    rank: i32 = 1;
    @shouldPredict ranked(player: PlayerID): boolean { return this.rank > 1 && this.chasesMe(player); }
}

// One whose method only some classes are asked
abstract class Prop extends Simulated {
    wanted: PlayerID = noPlayer;
    abstract wants(player: PlayerID): boolean;
}
export class Sleeper extends Prop {
    @shouldPredict wants(player: PlayerID): boolean { return this.wanted === player; }
}

// The objects that have both, and what they have beside their classes
export class Seeker extends Simulated { target: PlayerID = noPlayer; }
export class Rocket extends Simulated {
    fuel: f32 = 3;
    @shouldPredict static homing(rocket: Rocket, seeker: Seeker, player: PlayerID): boolean { return rocket.fuel > 0 && seeker.target === player; }
    @shouldPredict static fast(player: PlayerID, body: Physics3D.Body, seeker: Seeker): boolean { return seeker.target !== player && body.velocity.length() > 5; }
    @simulate burn(body: Physics3D.Body) { this.fuel -= Match.deltaTime; body.velocity = new Vec3(0, this.fuel, 0); }
}
export const Homing = defineEntity({ rocket: Rocket, seeker: Seeker, body: new Physics3D.Body({ type: "dynamic" }) });
