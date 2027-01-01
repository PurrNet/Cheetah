import { Object3D, PerspectiveCamera } from "three";
import { Pool } from "./pool";

/** The player calls it, so it's a part of the player. */
export class Weapon {
  waited = 0;

  update(dt: number): void {
    this.waited = Math.max(0, this.waited - dt);
  }
}

export class Bag {
  coins = 0;
}

export class Player {
  weapon = new Weapon();
  bag = new Bag();

  update(dt: number): void {
    this.weapon.update(dt);
    this.bag.coins += 1;
  }
}

export class Tree extends Object3D {
  grown = 0;

  update(dt: number): void {
    this.grown += dt;
  }
}

export class Eye {
  camera = new PerspectiveCamera();

  update(dt: number): void {
    this.camera.position.x += dt;
  }
}

export class Hud {
  shown = 0;

  update(dt: number): void {
    this.shown += dt;
  }
}

export const pool = new Pool<Bag>(() => new Bag());
