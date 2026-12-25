// The game. Every machine in the match runs this code the same way, tick by tick. Each entity is a defineEntity: a class
// that extends Simulated with its fields and methods, and the 2D physics it has. main.ts draws them.
import {
    command, defineEntity, Events, local, on, Physics2D, simulate, Simulated, Vec2, view, withOwnership, type f32, type i32,
} from "@purrnet/cheetah";
import { Controls } from "./controls.js";

/** A player's runner. Run with A and D or the arrow keys, jump with W, Up or Space, and click to drop a crate. */
export class RunnerState extends Simulated {
    /** Speed in units per second. */
    speed: f32 = 6;
    /** Which way it runs: -1 is left, 1 is right and 0 is standing. */
    heading: f32 = 0;

    /** How many players have joined. Picks the next starting place. */
    static joined: i32 = 0;
    /** How many crates there are. */
    static crates: i32 = 0;

    /** Only on this machine: how far the model leans. */
    @local lean: f32 = 0;

    /** Runs every tick on every machine. */
    @simulate run(controls: Controls, body: Physics2D.Body) {
        const from = body.position;
        const ground = Physics2D.raycast(from, from.add(new Vec2(0, -0.65)), { ignore: this });
        let up = body.velocity.y;
        if (controls.jump && ground !== null) up = 9;
        this.heading = controls.run;
        body.velocity = new Vec2(this.heading * this.speed, up);
        if (from.y < -8) body.position = new Vec2(0, 4); // Fell off: back to the top
    }

    /** Sent by the page when its player clicks (main.ts). */
    @command @withOwnership drop(at: Vec2) {
        if (RunnerState.crates >= 40) return;
        RunnerState.crates += 1;
        Crate.spawn({ position: at });
    }

    /** Runs every frame on this machine, once the model is in its place. Leans it the way it runs. */
    @view show(model: { rotation: number }) {
        this.lean += (this.heading * 0.15 - this.lean) * 0.2;
        model.rotation += this.lean;
    }

    /** Builds the level when the match starts. */
    @on(Events.Started) static start() {
        Ground.spawn({ position: new Vec2(0, -0.5) });
        Ledge.spawn({ position: new Vec2(-5, 2) });
        Ledge.spawn({ position: new Vec2(5, 2) });
    }

    /** Spawns a runner for each player who joins, unless they came back and still have theirs. */
    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const theirs of RunnerState.findAll()) {
            if (theirs.owner === e.player) return;
        }
        Runner.spawn({ owner: e.player, position: new Vec2((RunnerState.joined % 4) * 1.5 - 2, 1) });
        RunnerState.joined += 1;
    }

    /** Removes a player's runner when they leave. */
    @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
        for (const runner of RunnerState.findAll()) {
            if (runner.owner === e.player) runner.destroy();
        }
    }
}

/** A crate goes when it falls off the level. */
export class CrateState extends Simulated {
    @simulate fall(body: Physics2D.Body) {
        if (body.position.y > -8) return;
        RunnerState.crates -= 1;
        this.destroy();
    }
}

export const Runner = defineEntity({
    state: RunnerState,
    body: new Physics2D.Body({ fixedRotation: true }),
    box: new Physics2D.BoxCollider({ size: new Vec2(0.8, 1), friction: 0 }),
});

export const Crate = defineEntity({
    state: CrateState,
    body: new Physics2D.Body({}),
    box: new Physics2D.BoxCollider({ size: new Vec2(0.8, 0.8), density: 0.5 }),
});

export const Ground = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    box: new Physics2D.BoxCollider({ size: new Vec2(18, 1) }),
});

export const Ledge = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    box: new Physics2D.BoxCollider({ size: new Vec2(4, 0.4) }),
});
