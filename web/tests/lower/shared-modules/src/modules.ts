// Classes with methods that several scripts share, one of them handed the object it's on, of whatever class
import { Match, Quat, Simulated, Vec3, type f32, type i32 } from "@purrnet/cheetah";
import { Dog } from "./animals";

export class Cooldown {
    length: f32 = 1;
    left: f32 = 0;

    tick(): void {
        if (this.left > 0) this.left -= Match.deltaTime;
    }

    use(): boolean {
        if (this.left > 0) return false;
        this.left = this.length;
        return true;
    }
}

export class Leash {
    pull = new Cooldown();
    last: Simulated | null = null;
    home = Vec3.zero;
    turn = Quat.identity;
    pulls: i32 = 0;

    tick(owner: Simulated): void {
        this.pull.tick();
        if (!this.pull.use()) return;
        this.pulls++;
        if (this.pulls === 1) this.home = owner.position;
        owner.position = owner.position.add(new Vec3(0, 1, 0));
        this.turn = owner.rotation;
        owner.rotation = this.turn;
        if (this.last !== null && this.last.alive) this.pulls++;
        this.last = owner;
        if (owner instanceof Dog) owner.pulled++;
        if (this.pulls > 9) owner.destroy();
    }
}
