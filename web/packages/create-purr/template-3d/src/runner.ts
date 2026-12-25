// The game. Every machine in the match runs this code the same way, tick by tick. Classes that extend Simulated are
// entities. Their fields and decorated methods belong to the match. The page draws them.
import { command, Events, local, Match, on, simulate, Simulated, Vec3, view, withOwnership, type i32 } from "@purrnet/cheetah";
import { Controls } from "./controls.js";

/** A player's runner. Move with WASD or the arrow keys, or click the ground. */
export class Runner extends Simulated {
    /** Speed in units per second. */
    speed = 5;
    /** Where the last click sent it, while `going` is true. */
    target = Vec3.zero;
    going = false;

    /** How many players have joined. Picks the next starting place. */
    static joined: i32 = 0;

    /** Only on this machine: how far into a stride the model is. */
    @local stride = 0;

    /** Runs every tick on every machine. */
    @simulate run(controls: Controls) {
        const step = new Vec3(controls.move.x, 0, -controls.move.y);
        if (step.x !== 0 || step.z !== 0) {
            this.going = false;
            this.position = this.position.add(step.normalized().scale(this.speed * Match.deltaTime));
            return;
        }
        if (!this.going) return;
        const to = this.target.sub(this.position);
        const left = to.length();
        if (left <= this.speed * Match.deltaTime) {
            this.position = this.target;
            this.going = false;
            return;
        }
        this.position = this.position.add(to.scale(this.speed * Match.deltaTime / left));
    }

    /** Sent by the page when its player clicks the ground (main.ts). */
    @command @withOwnership goTo(at: Vec3) {
        this.target = new Vec3(at.x, 0.5, at.z);
        this.going = true;
    }

    /** Spawns a runner for each player who joins, unless they came back and still have theirs. */
    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const theirs of Runner.findAll()) {
            if (theirs.owner === e.player) return;
        }
        Runner.joined += 1;
        const at = new Vec3((Runner.joined % 4) * 2 - 3, 0.5, Math.trunc(Runner.joined / 4) * 2);
        Runner.spawn({ target: at, position: at, owner: e.player });
    }

    /** Runs every frame on this machine, once the match has placed the model. Bobs it while the runner moves. */
    @view bob(model: { position: { y: number } }) {
        this.stride = this.going ? this.stride + 0.3 : 0;
        model.position.y += Math.abs(Math.sin(this.stride)) * 0.15;
    }

    /** Removes a player's runner when they leave. */
    @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
        for (const runner of Runner.findAll()) {
            if (runner.owner === e.player) runner.destroy();
        }
    }
}
