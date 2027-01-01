// A game with no physics
import { Events, on, simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class Runner extends Simulated {
    @on(Events.Started) static open() { Runner.spawn({ position: new Vec3(10, 20, 0) }); }
    @simulate run() { this.position = this.position.add(new Vec3(1, 0, 0)); }
}
