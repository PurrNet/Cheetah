// Canonical 3D Arena conformance game (C07_arena_multiplayer, web/tests/arena.mjs):
// player spawn/leave, input movement, firing projectiles, swaying targets, hit/damage with local + View events,
// and a Restart command resetting players, scores, and targets across a 2-peer session.
import {
    command, Events, local, Match, MatchEvent, noPlayer, on, Quat, simulate, Simulated, Vec3, view, View,
    type i32, type Sender,
} from "@purrnet/cheetah";
import type { Object3D } from "three";
import { ArenaControls } from "./controls.js";

/** What this machine heard and showed of hits, outside the match. */
export const arenaSeen = {
    hits: [] as TargetHit[],
    views: [] as { target: ArenaTarget; hp: number; at: Vec3 }[],
};

/** Sent to an ArenaTarget when a shot strikes it. */
export class TargetHit extends MatchEvent {
    damage: i32 = 1;
    by: ArenaPlayer | null = null;
    at = Vec3.zero;
}

/** A swaying arena target: takes damage from shots and resets on Restart. */
export class ArenaTarget extends Simulated {
    hp: i32 = 3;
    maxHp: i32 = 3;
    baseX = 0;
    swayAmp = 1.2;
    swaySpeed = 2.0;
    phase = 0;
    swayTime = 0;
    @local viewFrames = 0;

    @simulate sway() {
        this.swayTime += Match.deltaTime;
        const x = this.baseX + Math.sin(this.swayTime * this.swaySpeed + this.phase) * this.swayAmp;
        this.position = new Vec3(x, this.position.y, this.position.z);
    }

    @on(TargetHit) struck(hit: TargetHit) {
        if (this.hp <= 0) return;
        this.hp -= hit.damage;
        if (this.hp < 0) this.hp = 0;
        const remaining: i32 = this.hp;
        const at = hit.at;
        View(() => {
            arenaSeen.views.push({ target: this, hp: remaining, at });
        });
    }

    @on(TargetHit) @local heardHit(hit: TargetHit) {
        arenaSeen.hits.push(hit);
    }

    @view show(model: Object3D) {
        this.viewFrames += 1;
        model.userData.hp = this.hp;
        model.scale.y = this.hp > 0 ? 1 : 0.2;
    }

    resetState(): void {
        this.hp = this.maxHp;
        this.swayTime = 0;
        this.position = new Vec3(this.baseX, 1, 6);
    }

    @on(Events.Started) static spawnTargets() {
        ArenaTarget.spawn({ baseX: -4, swaySpeed: 1.8, phase: 0.0, position: new Vec3(-4, 1, 6) });
        ArenaTarget.spawn({ baseX: 0, swaySpeed: 2.0, phase: 1.5, position: new Vec3(0, 1, 6) });
        ArenaTarget.spawn({ baseX: 4, swaySpeed: 2.2, phase: 3.0, position: new Vec3(4, 1, 6) });
    }
}

/** A projectile fired by an ArenaPlayer toward the nearest standing ArenaTarget. */
export class ArenaShot extends Simulated {
    velocity = Vec3.zero;
    life: i32 = 90;
    shooter: ArenaPlayer | null = null;

    @simulate step() {
        this.position = this.position.add(this.velocity.scale(Match.deltaTime));
        this.life -= 1;
        let hit: ArenaTarget | null = null;
        for (const target of ArenaTarget.findAll()) {
            if (target.hp > 0 && target.position.distance(this.position) <= 1.2) {
                hit = target;
                break;
            }
        }
        if (hit !== null) {
            hit.send(TargetHit, { damage: 1, by: this.shooter, at: this.position });
            if (this.shooter !== null) this.shooter.recordHit();
            this.destroy();
            return;
        }
        if (this.life <= 0) this.destroy();
    }
}

/** A player's avatar in the arena: moves by ArenaControls, fires ArenaShots, and can trigger Restart. */
export class ArenaPlayer extends Simulated {
    speed = 6;
    spawnIndex: i32 = 0;
    cooldown: i32 = 0;
    shotsFired: i32 = 0;
    hits: i32 = 0;
    score: i32 = 0;
    static nextSpawn: i32 = 0;
    static restarts: i32 = 0;
    @local viewFrames = 0;

    @simulate control(controls: ArenaControls) {
        const move = new Vec3(controls.move.x, 0, controls.move.y);
        if (move.lengthSq() > 0.01) {
            const dir = move.normalized();
            this.position = this.position.add(dir.scale(this.speed * Match.deltaTime));
            this.rotation = Quat.lookRotation(dir);
        }
        if (this.cooldown > 0) this.cooldown -= 1;
        if (controls.fire && this.cooldown <= 0) {
            this.cooldown = 15;
            this.shotsFired += 1;
            let aim = Vec3.forward;
            let best = 1000;
            for (const target of ArenaTarget.findAll()) {
                if (target.hp <= 0) continue;
                const d = target.position.distance(this.position);
                if (d < best) {
                    best = d;
                    aim = target.position.sub(this.position).normalized();
                }
            }
            const origin = this.position.add(new Vec3(0, 0.5, 0));
            ArenaShot.spawn({
                position: origin,
                velocity: aim.scale(30),
                shooter: this,
            });
        }
    }

    recordHit(): void {
        this.hits += 1;
        this.score += 100;
    }

    resetState(): void {
        this.score = 0;
        this.hits = 0;
        this.shotsFired = 0;
        this.cooldown = 0;
        this.position = new Vec3(this.spawnIndex * 3, 0.5, 0);
        this.rotation = Quat.identity;
    }

    /** Any player may restart the arena: resets all players, scores, and targets, and clears in-flight shots. */
    @command restart(sender?: Sender) {
        if (sender === noPlayer) return;
        ArenaPlayer.restarts += 1;
        for (const player of ArenaPlayer.findAll()) {
            player.resetState();
        }
        for (const target of ArenaTarget.findAll()) {
            target.resetState();
        }
        for (const shot of ArenaShot.findAll()) {
            shot.destroy();
        }
    }

    @view show(model: Object3D) {
        this.viewFrames += 1;
        model.userData.score = this.score;
        model.userData.hits = this.hits;
    }

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        const idx: i32 = ArenaPlayer.nextSpawn;
        ArenaPlayer.nextSpawn += 1;
        ArenaPlayer.spawn({
            owner: e.player,
            spawnIndex: idx,
            position: new Vec3(idx * 3, 0.5, 0),
        });
    }

    @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
        for (const player of ArenaPlayer.findAll()) {
            if (player.owner === e.player) player.destroy();
        }
    }
}
