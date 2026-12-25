import { after, before, defineEntity, Events, local, on, onChanged, view, Physics3D, simulate, Simulated, Stages, Vec3, type i32 } from "@purrnet/cheetah";

export class Bounce extends Simulated {
    state: i32 = 0;
    @onChanged("state") static changed(value: i32, rb: Physics3D.Body) { rb.mass = value; }
    @onChanged("state") @local static read(value: i32, rb: Physics3D.Body) { console.log(value, rb.mass); }
}

export const Ball = defineEntity({ bounce: Bounce, body: new Physics3D.Body({ type: "dynamic" }) });

export class Bounces extends Simulated {
    @on(Events.Started) static start() { Ball.spawn(); }

    @simulate @before(Stages.Physics)
    static bounce(mine: Bounce, rb: Physics3D.Body) {
        rb.impulse = new Vec3(0, 10, 0);
        mine.state += 10;
    }

    // Changes a body with no mark: before the step, as one marked @before(Stages.Physics)
    @simulate static push(rb: Physics3D.Body) { rb.impulse = new Vec3(1, 0, 0); }

    // Ordered after another tick: still before the step
    @simulate @after(() => Bounces.push) static nudge(rb: Physics3D.Body) { rb.impulse = new Vec3(0, 0, 1); }

    // After the step, and one ordered after it, which is after the step too: left there, or it would be a loop
    @simulate @after(Stages.Physics) static settle(mine: Bounce) { mine.state += 1; }
    @simulate @after(() => Bounces.settle) static kick(rb: Physics3D.Body) { rb.impulse = new Vec3(0, 1, 0); }

    // After every other tick and changing a body: before the step, and after every tick but those after it (settle, kick)
    @simulate @after(Stages.Tick) static last(rb: Physics3D.Body) { rb.impulse = new Vec3(0, -1, 0); }

    static weight: i32 = 0;
    @onChanged("weight")
    static updateMass(value: i32, rb: Physics3D.Body) { rb.mass = value; }

    @on(Events.PlayerJoined)
    static join(e: Events.PlayerJoined, mine: Bounce, rb: Physics3D.Body) {
        if (mine.state > 0) rb.mass = 3;
    }

    @on(Events.Spawned)
    static setup(mine: Bounce, rb: Physics3D.Body) { mine.state = 1; rb.mass = 2; }

    @on(Events.Shown) @local
    static shown(mine: Bounce, rb: Physics3D.Body) { console.log(mine.state, rb.mass); }

    @view static show(mine: Bounce, rb: Physics3D.Body) { console.log(mine.state, rb.mass); }
    @view static bodies(rb: Physics3D.Body) { console.log(rb.velocity); }
}
