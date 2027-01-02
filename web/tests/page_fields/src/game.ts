// Simulated classes with fields of a page's type, which are this machine's by that type: when a page is told to make what
// they hold, and when to free it (web/tests/page_fields.mjs).
import * as THREE from "three";
import { Events, Input, local, on, Simulated, simulate, view, type i32 } from "@purrnet/cheetah";

/** What this page heard, in order. */
export const heard: string[] = [];

export class Keys extends Input {
    held = false;
}

/** What Lamp says again: a page sees one field of each name, the match's or its own. */
export abstract class Light extends Simulated {
    lit: i32 = -1000;
    @local bulb: THREE.Object3D | null = null;
}

/** There before the second player joins. */
export class Lamp extends Light {
    lit: i32 = 0;
    mark?: THREE.Mesh;
    /** Set by the page, as it makes the lamp's model (sim.models). */
    @local bulb: THREE.Object3D | null = null;

    @simulate step() { this.lit += 1; }
    @on(Events.Spawned) @local spawned() { heard.push("lamp spawned"); }
    @on(Events.Shown) @local shown() {
        heard.push("lamp shown");
        this.mark = new THREE.Mesh();
    }
    @view show(model: THREE.Object3D) {
        if (this.bulb?.parent === model) this.bulb.userData.lit = this.lit;
    }
}

/**
 * Made once a player has held the key for 20 ticks. The other machine doesn't know yet that they let go, so it guesses the key is
 * still down and makes one that a rollback takes back.
 */
export class Ghost extends Simulated {
    age: i32 = 0;
    mark?: THREE.Mesh;

    @simulate step() {
        this.age += 1;
        if (this.age > 60) this.destroy();
    }
    @on(Events.Shown) @local shown() {
        heard.push("ghost shown");
        this.mark = new THREE.Mesh();
    }
    @on(Events.Hidden) @local hidden() { heard.push(`ghost hidden${this.mark ? ", with its mark" : ""}`); }
    @on(Events.Destroyed) @local destroyed() { heard.push(`ghost destroyed${this.mark ? ", with its mark" : ""}`); }
}

export class Player extends Simulated {
    held: i32 = 0;
    ghosts: i32 = 0;

    @on(Events.Started) static start() { Lamp.spawn({}); }
    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) { Player.spawn({ owner: e.player }); }
    @simulate step(keys: Keys) {
        this.held = keys.held ? this.held + 1 : 0;
        if (this.held !== 20) return;
        this.ghosts += 1;
        Ghost.spawn({});
    }
}
