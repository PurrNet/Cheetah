// `new` and `spawn` of a class that more than one defineEntity has, or whose entity has another class that needs a value
import { defineEntity, Events, on, Physics3D, Simulated, type f32, type i32 } from "@purrnet/cheetah";

export class Coin extends Simulated {
    worth: i32 = 1;
}

export class Ball extends Simulated {
    constructor(public size: f32) {
        super();
    }
}

export class Engine extends Simulated {
    constructor(public power: f32, public gears: i32 = 4) {
        super();
    }
}

export class Tank extends Simulated {
    constructor(public armor: i32 = 1) {
        super();
    }
}

export const Copper = defineEntity({ coin: Coin, body: new Physics3D.Body(), ball: new Physics3D.SphereCollider() });
export const Silver = defineEntity({ coin: Coin, body: new Physics3D.Body(), box: new Physics3D.BoxCollider() });
export const Gold = defineEntity({ coin: Coin });
export const BallEntity = defineEntity({ ball: Ball, body: new Physics3D.Body(), sphere: new Physics3D.SphereCollider() });
export const TankEntity = defineEntity({ tank: Tank, engine: Engine, body: new Physics3D.Body(), box: new Physics3D.BoxCollider() });

export class Flag extends Simulated {
    color: i32 = 0;
}

export const FlagEntity = defineEntity({ flag: Flag, body: new Physics3D.Body(), box: new Physics3D.BoxCollider() });

export class Game extends Simulated {
    @on(Events.Started) static open() {
        new Coin(); // expect: PTS0002 includes: Coin is in Copper, Silver and Gold. Spawn the one you mean, like Copper.spawn({ ... }).
        new Tank(5); // expect: PTS0002 includes: new Tank(...) can't give power to Engine's constructor. Give it a default.
        TankEntity.spawn(); // expect: PTS0002 includes: spawn can't give power to Engine's constructor. Use new Engine(power), or give it a default.
        BallEntity.spawn(); // expect: PTS0002 includes: spawn can't give size to Ball's constructor. Use new Ball(size), or give it a default.
        Coin.spawn({ worth: 3 }); // expect: PTS0002 includes: Coin is in Copper, Silver and Gold. Spawn the one you mean, like Copper.spawn({ ... }).
        Tank.spawn({ armor: 3 }); // expect: PTS0002 includes: spawn can't give power to Engine's constructor. Use new Engine(power), or give it a default.
        Ball.spawn({ size: 3 }); // expect: PTS0002 includes: spawn can't give size to Ball's constructor. Use new Ball(size), or give it a default.
        Flag.spawn({ color: 1, parent: new Ball(2) }); // expect: PTS0012
        Flag.spawn({ color: 1, size: 3 }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: Flag has no field size. spawn takes its fields, position, rotation and owner.
        new Ball(2);
        new Engine(3);
    }
}
