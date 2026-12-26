import { on, Events, Quat, simulate, Simulated, Vec2, Vec3, type i32 } from "@purrnet/cheetah";

/** `hash()` of a vector and a rotation: a whole number, the same on every machine. */
export class Tile extends Simulated {
    cell = new Vec2(3, 4);
    at = Vec3.zero;
    facing = Quat.identity;
    look: i32 = 0;
    seed: i32 = 0;

    @on(Events.Started)
    static start() {
        Tile.spawn();
    }

    @simulate
    pick() {
        this.look = this.cell.hash() % 6;
        this.seed = this.at.add(Vec3.up).hash() * 31 + this.facing.hash();
    }
}
