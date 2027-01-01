import Phaser from "phaser";
import { held, Keys, mouse, Pad } from "./keys.js";

// A class of the page's that listens, in a field
export class Ship {
  x = 0;

  constructor(private readonly keys: Keys) {}

  update(dt: number): void {
    if (this.keys.left) this.x -= dt;
    if (this.keys.right) this.x += dt;
  }
}

export class Tank {
  x = 0;
  private readonly pad = new Pad();

  update(dt: number): void {
    this.x += this.pad.x * dt;
  }
}

// A record that the page's listeners write, handed to a tick and to a constructor
export class Car {
  speed = 0;

  update(dt: number, keys: Record<string, boolean>): void {
    if (keys["KeyW"]) this.speed += dt;
  }
}

export class Boat {
  speed = 0;
  private readonly keys: Record<string, boolean>;

  constructor(keys: Record<string, boolean>) {
    this.keys = keys;
  }

  update(dt: number): void {
    if (this.keys["KeyW"]) this.speed += dt;
  }
}

// A variable of the page's, by its name
export class Bike {
  speed = 0;
  turn = 0;

  update(dt: number): void {
    if (held["KeyW"]) this.speed += dt;
    if (held["KeyS"]) this.speed -= dt;
    this.turn = mouse.x;
  }
}

// Phaser's
export class Jumper {
  y = 0;

  update(dt: number, cursors: Phaser.Types.Input.Keyboard.CursorKeys, keys: { jump: Phaser.Input.Keyboard.Key }): void {
    if (cursors.up.isDown || keys.jump.isDown) this.y += dt;
  }
}

// A record that's no key's, which the front end has its own word for
export class Shop {
  sold = 0;

  update(dt: number, open: Record<string, boolean>): void {
    if (open["fruit"]) this.sold += dt;
  }
}

// A class that listens by itself: what the keys write is a player's, and what they do for it is the game's
export class Runner {
  x = 0;
  vy = 0;
  private left = false;
  private readonly down = new Set<string>();

  constructor() {
    addEventListener("keydown", e => {
      if (e.code === "ArrowLeft") this.left = true;
      this.down.add(e.code);
      if (e.code === "Space") this.jump();
    });
  }

  jump(): void {
    this.vy = 5;
  }

  update(dt: number): void {
    if (this.left || this.down.has("KeyA")) this.x -= dt;
    this.x += this.vy * dt;
  }
}
