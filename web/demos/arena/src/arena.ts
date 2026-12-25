// Deterministic 3D multiplayer Arena simulation (Box3D physics + CharacterController + rollback netcode).
// Every class extending Simulated / Input and every defineEntity(...) bundle here lowers to Purr via @purrnet/vite
// and runs identically in WebAssembly across all connected players.
import {
    command, defineEntity, Events, Input, local, Match, noPlayer, on, Physics3D, Quat,
    simulate, Simulated, Vec2, Vec3, view, View,
    type Devices, type f32, type i32, type Sender,
} from "@purrnet/cheetah";
import type { Object3D } from "three";

/** What the page shows when a bullet hits a target. Sent by `View(() => ...)`. */
export interface HitFeedback {
    readonly at: Vec3;
    readonly score: number;
    readonly targetHp: number;
}

let hitListener: ((hit: HitFeedback) => void) | null = null;

/** Calls `callback` on the page when any player hits a target. */
export function onArenaHit(listener: ((hit: HitFeedback) => void) | null): void {
    hitListener = listener;
}

function emitHitFeedback(at: Vec3, score: number, targetHp: number): void {
    hitListener?.({ at, score, targetHp });
}

/** A player's input each tick: WASD or arrows move, Space jumps, left click or F fires. */
export class ArenaControls extends Input {
    move = Vec2.zero;
    jump = false;
    fire = false;

    sample(devices: Devices) {
        const k = devices.keyboard;
        const x = (k.d.pressed || k.rightArrow.pressed ? 1 : 0) - (k.a.pressed || k.leftArrow.pressed ? 1 : 0);
        const y = (k.w.pressed || k.upArrow.pressed ? 1 : 0) - (k.s.pressed || k.downArrow.pressed ? 1 : 0);
        this.move = new Vec2(x, y);
        this.jump = k.space.down;
        this.fire = devices.mouse.left.down || k.f.down;
    }
}

/** A target that slides along X, takes bullet hits and comes back after it's knocked down. */
export class TargetState extends Simulated {
    hp: i32 = 3;
    maxHp: i32 = 3;
    respawnTicks: i32 = 0;
    baseX: f32 = 0;
    baseY: f32 = 1.6;
    baseZ: f32 = -10;
    swayAmp: f32 = 1.8;
    swaySpeed: f32 = 1.8;
    phase: f32 = 0;
    swayTime: f32 = 0;

    @simulate sway(body: Physics3D.Body) {
        if (this.hp <= 0) {
            if (this.respawnTicks > 0) {
                this.respawnTicks -= 1;
                if (this.respawnTicks <= 0) {
                    this.hp = this.maxHp;
                }
            }
            return;
        }
        this.swayTime += Match.deltaTime;
        const x = this.baseX + Math.sin(this.swayTime * this.swaySpeed + this.phase) * this.swayAmp;
        body.position = new Vec3(x, this.baseY, this.baseZ);
    }

    resetState(): void {
        this.hp = this.maxHp;
        this.respawnTicks = 0;
        this.swayTime = 0;
        this.position = new Vec3(this.baseX, this.baseY, this.baseZ);
    }

    @view show(model: Object3D) {
        const ratio = this.maxHp > 0 ? this.hp / this.maxHp : 0;
        const scaleY = this.hp > 0 ? 0.55 + ratio * 0.45 : 0.15;
        model.scale.set(1, scaleY, 1);
    }
}

/** A fast trigger bullet. Adds to its player's score when it hits a target. */
export class BulletState extends Simulated {
    life: i32 = 120;
    shooter: PlayerState | null = null;
    spent = false;

    @simulate tick() {
        this.life -= 1;
        if (this.life <= 0) {
            this.destroy();
        }
    }

    @on(Physics3D.Touched) onTouched(e: Physics3D.Touched) {
        if (this.spent) return;
        const other = e.other;
        if (other instanceof TargetState) {
            if (other.hp <= 0) return;
            this.spent = true;
            const hitPos = this.position;
            other.hp -= 1;
            if (other.hp <= 0) {
                other.hp = 0;
                other.respawnTicks = 150;
            }
            const remaining: i32 = other.hp;
            let awardedScore: i32 = PlayerState.totalScore;
            const shooter = this.shooter;
            if (shooter !== null) {
                shooter.awardHit();
                awardedScore = shooter.score;
            } else {
                PlayerState.totalScore += 100;
                awardedScore = PlayerState.totalScore;
            }
            View(() => emitHitFeedback(hitPos, awardedScore, remaining));
            this.destroy();
        }
    }
}

/** A player, moved by a Physics3D.CharacterController. */
export class PlayerState extends Simulated {
    speed: f32 = 7.5;
    jumpSpeed: f32 = 7.5;
    verticalVelocity: f32 = 0;
    facing = Vec3.back;
    spawnIndex: i32 = 0;
    score: i32 = 0;
    hits: i32 = 0;
    cooldown: i32 = 0;

    static nextSpawn: i32 = 0;
    static totalScore: i32 = 0;
    static resets: i32 = 0;

    @local stride = 0;

    @simulate step(controls: ArenaControls, controller: Physics3D.CharacterController) {
        const dt = Match.deltaTime;
        const move = new Vec3(controls.move.x, 0, -controls.move.y);
        let horiz = Vec3.zero;
        if (move.lengthSq() > 0.01) {
            const dir = move.normalized();
            this.facing = dir;
            this.rotation = Quat.lookRotation(dir);
            horiz = dir.scale(this.speed);
        }
        if (controller.isGrounded && this.verticalVelocity < 0) {
            this.verticalVelocity = -2;
        }
        if (controls.jump && controller.isGrounded) {
            this.verticalVelocity = this.jumpSpeed;
        }
        this.verticalVelocity -= 20 * dt;
        controller.move(new Vec3(horiz.x * dt, this.verticalVelocity * dt, horiz.z * dt));

        // Respawn onto the platform if the player walks off the edge.
        if (this.position.y < -8) {
            this.position = new Vec3((this.spawnIndex % 4) * 3 - 4.5, 2.0, 6);
            this.verticalVelocity = 0;
        }

        if (this.cooldown > 0) this.cooldown -= 1;
        if (controls.fire && this.cooldown <= 0) {
            this.cooldown = 12;
            const aim = this.facing.lengthSq() > 0.01 ? this.facing.normalized() : Vec3.back;
            const muzzle = this.position.add(new Vec3(0, 0.35, 0)).add(aim.scale(0.85));
            Bullet.spawn({
                position: muzzle,
                state: { shooter: this, life: 120 },
                body: { velocity: aim.scale(26) },
            });
        }
    }

    awardHit(): void {
        this.hits += 1;
        this.score += 100;
        PlayerState.totalScore += 100;
    }

    resetState(): void {
        this.score = 0;
        this.hits = 0;
        this.cooldown = 0;
        this.verticalVelocity = 0;
        this.facing = Vec3.back;
        this.position = new Vec3((this.spawnIndex % 4) * 3 - 4.5, 1.5, 6);
        this.rotation = Quat.identity;
    }

    /** Resets every player, score, target and bullet. */
    @command resetArena(sender?: Sender) {
        if (sender === noPlayer) return;
        PlayerState.resets += 1;
        PlayerState.totalScore = 0;
        for (const player of PlayerState.findAll()) {
            player.resetState();
        }
        for (const target of TargetState.findAll()) {
            target.resetState();
        }
        for (const bullet of Bullet.findAll()) {
            bullet.destroy();
        }
    }

    @view bob(model: Object3D) {
        this.stride += 0.12;
        const body = model.children[0];
        if (body) {
            body.position.y = Math.sin(this.stride) * 0.04;
        }
    }

    @on(Events.Started) static start() {
        Floor.spawn({ position: new Vec3(0, -0.5, 0) });

        Target.spawn({
            position: new Vec3(-7.5, 1.6, -10),
            state: { baseX: -7.5, baseY: 1.6, baseZ: -10, swayAmp: 1.5, swaySpeed: 1.6, phase: 0.0 },
        });
        Target.spawn({
            position: new Vec3(-2.5, 1.6, -10),
            state: { baseX: -2.5, baseY: 1.6, baseZ: -10, swayAmp: 1.7, swaySpeed: 2.0, phase: 1.2 },
        });
        Target.spawn({
            position: new Vec3(2.5, 1.6, -10),
            state: { baseX: 2.5, baseY: 1.6, baseZ: -10, swayAmp: 1.7, swaySpeed: 2.2, phase: 2.4 },
        });
        Target.spawn({
            position: new Vec3(7.5, 1.6, -10),
            state: { baseX: 7.5, baseY: 1.6, baseZ: -10, swayAmp: 1.5, swaySpeed: 1.8, phase: 3.6 },
        });
    }

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const theirs of Player.findAll())
            if (theirs.owner === e.player) return;   // They came back, and still have it

        const idx: i32 = PlayerState.nextSpawn;
        PlayerState.nextSpawn += 1;
        const at = new Vec3((idx % 4) * 3 - 4.5, 1.5, 6);
        Player.spawn({
            owner: e.player,
            position: at,
            state: { spawnIndex: idx },
        });
    }

    @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
        for (const player of Player.findAll()) {
            if (player.owner === e.player) {
                player.destroy();
            }
        }
    }
}

/** The 30x1x30 arena floor, with its top at y = 0. */
export const Floor = defineEntity({
    body: new Physics3D.Body({ type: "static" }),
    box: new Physics3D.BoxCollider({ size: new Vec3(30, 1, 30) }),
});

/** A player: a kinematic capsule that handles slopes and steps. */
export const Player = defineEntity({
    state: PlayerState,
    controller: new Physics3D.CharacterController({
        radius: 0.45,
        height: 1.8,
        slopeLimit: 45,
        stepOffset: 0.35,
    }),
});

/** A bullet: a trigger sphere without gravity. `bullet: true` keeps it from passing through thin targets. */
export const Bullet = defineEntity({
    state: BulletState,
    body: new Physics3D.Body({ type: "dynamic", gravityScale: 0, bullet: true }),
    sphere: new Physics3D.SphereCollider({ radius: 0.15, trigger: true }),
});

/** A 1.2 m target that slides along the back of the arena. */
export const Target = defineEntity({
    state: TargetState,
    body: new Physics3D.Body({ type: "static" }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1.2, 1.2, 1.2) }),
});
