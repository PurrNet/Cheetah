// An object of a class given where an interface asks only for values it has, to a function that only reads them: the match
// hands those values over. tests/same_answers/cases/typescript/given_as.txt runs such calls beside JavaScript.
import { Events, on, Simulated, simulate, Vec3, type f32, type i32 } from "@purrnet/cheetah";

interface Spot { x: number; y: number }
type Sized = { x: number; y: number; r?: number };
const far = (a: Spot, b: Spot): number => Math.hypot(a.x - b.x, a.y - b.y);
function touches(a: Sized, b: Sized): boolean {
    const { x, y } = a;
    return far(a, b) < (a.r ?? 1) + (b.r ?? 1) && x + y > 0;
}

class Shot { x: f32 = 1; y: f32 = 2; hp: i32 = 3; }

export class Ship extends Simulated {
    x: f32 = 0;
    y: i32 = 0;
    r: f32 = 2;
    hp: i32 = 3;
    shot = new Shot();

    @on(Events.Started) static start() { Ship.spawn(); Ship.spawn({ x: 4 }); }
    near(a: Spot, by: number): boolean { return far(this, a) < by; }

    @simulate tick() {
        for (const other of Ship.findAll()) {
            if (other !== this && touches(this, other)) this.hp -= 1;
            if (this.near(other, 3) || other.near({ x: 1, y: 2 }, 2)) this.hp -= 1;
        }
        if (touches(this.shot, this)) this.hp -= 1;
        if (far(this.position, this.position.add(new Vec3(1, 0, 0))) > 3) this.hp = 0;
    }
}
