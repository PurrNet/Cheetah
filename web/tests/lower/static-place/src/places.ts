// A static tick that reads and sets where the object of its component is, whose class has a body, none, or one on some
import { defineEntity, Events, on, Physics3D, Quat, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Car extends Simulated { hp: i32 = 1; }
export class Crate extends Simulated { hp: i32 = 2; }
export class Coin extends Simulated { hp: i32 = 3; }

export const Box = defineEntity({ crate: Crate, body: new Physics3D.Body({ type: "dynamic" }) });
export const Heavy = defineEntity({ coin: Coin, body: new Physics3D.Body({ type: "dynamic" }) });
export const Light = defineEntity({ coin: Coin });

export class Places extends Simulated {
    static cars: Vec3[] = [];
    static at = Vec3.zero;
    static turn = Quat.identity;

    @on(Events.Started) static open() { Car.spawn({ position: new Vec3(1, 0, 0) }); Box.spawn(); Heavy.spawn(); Light.spawn(); }

    @simulate static read(car: Car) { Places.cars.push(car.position); Places.turn = car.rotation; }
    @simulate static near(car: Car) { Places.at = car.localPosition; }
    @simulate static move(car: Car) { car.position = car.position.add(new Vec3(0, 0, car.hp)); car.rotation = Quat.identity; }
    @simulate static box(crate: Crate) { Places.at = crate.position; crate.position = new Vec3(0, crate.hp, 0); }
    @simulate static held(crate: Crate, body: Physics3D.Body) { Places.at = crate.position.add(body.velocity); }
    @simulate static some(coin: Coin) { Places.at = coin.position; coin.position = new Vec3(0, coin.hp, 0); }
    @on(Events.Spawned) static made(car: Car) { Places.at = car.position; }
}
