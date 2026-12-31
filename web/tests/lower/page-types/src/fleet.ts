// Fields of a page's type are this machine's by that type, with no @local: none of them is in the match's Purr. Made where the
// page makes the ship's model, or as the ship is shown, and read by what runs on this machine alone.
// web/tests/page_fields.mjs runs such fields with a page.
import type * as Phaser from "phaser";
import * as THREE from "three";
import { Events, Input, local, on, Simulated, simulate, View, view, type i32, type PlayerID } from "@purrnet/cheetah";

type Look = THREE.Mesh;
/** The page's own model, and one that extends it: what they hold is the page's too. */
class Shell extends THREE.Mesh { hits = 0; }
class Plated extends Shell { }

export class Helm extends Input {
    left = false;
    fire = false;
}

export class Hull extends Simulated {
    hp: i32 = 3;
    mesh = new THREE.Mesh();
    protected stage: THREE.Scene | null = null;

    /** The page's part of making one, called where it makes the model. */
    look(stage: THREE.Scene): THREE.Object3D {
        this.stage = stage;
        return this.mesh;
    }
    protected spark(): void { this.stage?.add(new THREE.Object3D()); }
}

export class Ship extends Hull {
    turns: i32 = 0;
    sprite?: Phaser.GameObjects.Sprite;
    look2!: Look;
    maybe: THREE.Mesh | null = null;
    parts: THREE.Object3D[] = [];
    readonly lamps = new Set<THREE.Light>();
    keys: Map<string, Phaser.Input.Keyboard.Key> = new Map();
    named: Record<string, THREE.Mesh> = {};
    near = new Map<Ship, THREE.Mesh>();
    pair: [THREE.Mesh, THREE.Light] | null = null;
    armed?: Phaser.Types.Physics.Arcade.SpriteWithDynamicBody;
    shell = new Shell();
    plated?: Plated;
    label: HTMLElement | null = null;
    sound?: AudioBuffer;
    @local shown = 0;
    @local own: THREE.Mesh | null = null; // Written all the same, it means the same

    constructor(owner: PlayerID) {
        super();
        this.giveOwnership(owner);
    }
    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) { new Ship(e.player); }

    @simulate steer(helm: Helm) {
        this.turn(helm);
        if (Ship.fires(helm, 2)) this.hit();
    }
    /** A method takes the player's input as @simulate has it. */
    private turn(helm: Helm) { if (helm.left) this.turns += 1; }
    private static fires(helm: Helm, by: i32): boolean { return helm.fire && by > 1; }
    private hit() {
        this.hp -= 1;
        View(() => this.spark());
    }

    @on(Events.Shown) @local begin() {
        this.maybe = new Shell();
        this.parts.push(this.maybe);
        this.shown += 1;
    }
    @on(Events.Hidden) @local hidden() { this.clear(); }
    @on(Events.Destroyed) @local destroyed() { this.clear(); }
    private clear() {
        for (const part of this.parts) part.removeFromParent();
    }
    @view show(model: THREE.Object3D) {
        model.visible = this.hp > 0;
        this.mesh.rotation.y = this.turns;
        this.sprite?.setVisible(model.visible);
    }
}
