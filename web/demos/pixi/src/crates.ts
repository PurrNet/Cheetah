// The game: run, jump and throw balls at the crates. Every machine runs this the same way, tick by tick. Only the @view
// methods know PixiJS: they're the page's, and are handed the model main.ts made.
import {
    command, defineEntity, Events, Input, local, on, Physics2D, simulate, Simulated, Vec2, view, View, withOwnership,
    type Devices, type f32, type i32,
} from "@purrnet/cheetah";
import type { Container } from "pixi.js";

/** What the page does when a ball hits a crate (main.ts). */
export const page = { hit: (_at: Vec2): void => {} };

/** A player's input each tick: A and D or the arrows run, W, Up or Space jumps, a click throws at the pointer. */
export class Controls extends Input {
    run: f32 = 0;
    jump = false;
    fire = false;
    aim = Vec2.zero;

    sample(devices: Devices) {
        const k = devices.keyboard;
        this.run = (k.d.pressed || k.rightArrow.pressed ? 1 : 0) - (k.a.pressed || k.leftArrow.pressed ? 1 : 0);
        this.jump = k.w.down || k.upArrow.down || k.space.down;
        this.fire = devices.mouse.left.down;
        // Where the pointer is in the match: the camera looks straight at it, so any depth gives the same x and y
        const at = devices.camera.screenToWorld(devices.mouse.position, 10);
        this.aim = new Vec2(at.x, at.y);
    }
}

export class CrateState extends Simulated {
    hits: i32 = 0;

    @on(Physics2D.Touched) touched(e: Physics2D.Touched) {
        if (!(e.other instanceof BallState)) return;
        this.hits += 1;
        PlayerState.score += 1;
        const at = new Vec2(this.position.x, this.position.y);
        View(() => page.hit(at));
    }

    /** Each hit makes the crate paler. */
    @view show(model: Container) {
        model.alpha = Math.max(0.35, 1 - this.hits * 0.1);
    }
}

export class BallState extends Simulated {
    life: i32 = 180;

    @simulate age() {
        this.life -= 1;
        if (this.life <= 0) this.destroy();
    }
}

export class PlayerState extends Simulated {
    facing: f32 = 1;
    cooldown: i32 = 0;

    static joined: i32 = 0;
    static score: i32 = 0;

    /** Only on this machine: how squashed the model is. */
    @local squash: f32 = 0;

    @simulate step(controls: Controls, body: Physics2D.Body) {
        const from = body.position;
        const ground = Physics2D.raycast(from, from.add(new Vec2(0, -0.65)), { ignore: this });
        let up = body.velocity.y;
        if (controls.jump && ground !== null) up = 9;
        body.velocity = new Vec2(controls.run * 6, up);
        if (controls.run !== 0) this.facing = controls.run;

        if (this.cooldown > 0) this.cooldown -= 1;
        if (!controls.fire || this.cooldown > 0) return;
        this.cooldown = 10;
        const toward = controls.aim.sub(from);
        const way = toward.lengthSq() > 0.01 ? toward.normalized() : new Vec2(this.facing, 0);
        Ball.spawn({ position: from.add(way.scale(0.9)), body: { velocity: way.scale(16) } });
    }

    /** Puts the crates back, for everyone. */
    @command @withOwnership reset() {
        for (const crate of Crate.findAll()) crate.destroy();
        for (const ball of Ball.findAll()) ball.destroy();
        PlayerState.score = 0;
        PlayerState.stack();
    }

    /** The model's child leans the way the player runs. */
    @view lean(model: Container) {
        this.squash += (this.facing * 0.12 - this.squash) * 0.2;
        const face = model.children[0];
        if (face) face.skew.x = this.squash;
    }

    static stack(): void {
        for (let row = 0; row < 3; row++) {
            for (let i = 0; i < 4 - row; i++) {
                Crate.spawn({ position: new Vec2(2 + i * 1.05 + row * 0.5, 0.5 + row * 1.02) });
            }
        }
    }

    @on(Events.Started) static start() {
        Ground.spawn({ position: new Vec2(0, -0.5) });
        Wall.spawn({ position: new Vec2(-10.5, 5) });
        Wall.spawn({ position: new Vec2(10.5, 5) });
        PlayerState.stack();
    }

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const theirs of PlayerState.findAll())
            if (theirs.owner === e.player) return;   // They came back, and still have it

        Player.spawn({ owner: e.player, position: new Vec2(-3 - (PlayerState.joined % 4) * 1.5, 1) });
        PlayerState.joined += 1;
    }

    @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
        for (const player of PlayerState.findAll()) {
            if (player.owner === e.player) player.destroy();
        }
    }
}

export const Ground = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    box: new Physics2D.BoxCollider({ size: new Vec2(22, 1) }),
});

export const Wall = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    box: new Physics2D.BoxCollider({ size: new Vec2(1, 12) }),
});

export const Crate = defineEntity({
    state: CrateState,
    body: new Physics2D.Body({}),
    box: new Physics2D.BoxCollider({ size: new Vec2(1, 1), density: 0.5 }),
});

export const Ball = defineEntity({
    state: BallState,
    body: new Physics2D.Body({ bullet: true }),
    circle: new Physics2D.CircleCollider({ radius: 0.2, bounce: 0.4 }),
});

export const Player = defineEntity({
    state: PlayerState,
    body: new Physics2D.Body({ fixedRotation: true }),
    box: new Physics2D.BoxCollider({ size: new Vec2(0.8, 1), friction: 0 }),
});
