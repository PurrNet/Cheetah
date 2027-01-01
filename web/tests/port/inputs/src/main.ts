import type Phaser from "phaser";
import { held, Keys } from "./keys.js";
import { Bike, Boat, Car, Jumper, Runner, Ship, Shop, Tank } from "./things.js";

declare const cursors: Phaser.Types.Input.Keyboard.CursorKeys, jump: Phaser.Input.Keyboard.Key;
const ship = new Ship(new Keys()), tank = new Tank(), car = new Car(), boat = new Boat(held), bike = new Bike(), jumper = new Jumper(), shop = new Shop(), runner = new Runner();
let last = 0;
requestAnimationFrame(function frame(now: number): void {
  const dt = (now - last) / 1000;
  last = now;
  for (const one of [ship, tank, boat, bike, runner]) one.update(dt);
  car.update(dt, held);
  jumper.update(dt, cursors, { jump });
  shop.update(dt, { fruit: true });
  requestAnimationFrame(frame);
});
