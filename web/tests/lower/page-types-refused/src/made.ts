// What a constructor can't do with this machine's fields, each with where the page does it
import * as THREE from "three";
import type * as Phaser from "phaser";
import { Input, local, Match, Simulated, simulate, view, type i32 } from "@purrnet/cheetah";

export class Wheel extends Input { left = false; }
export class Gun extends THREE.Object3D { shots = 0; }

export class Tank extends Simulated {
    hp: i32 = 3;
    barrel?: Phaser.GameObjects.Image;
    fire?: Phaser.Input.Keyboard.Key;
    model: THREE.Object3D | null = null;
    clock?: THREE.Clock;
    horn: HTMLAudioElement | null = null;
    gun: Gun | null = null;

    constructor(
        private stage: Phaser.Scene, // expect: PTS0001 includes: A constructor can't take stage, it's this machine's. Use it in sim.models(Tank, ...).
        model: THREE.Mesh, // expect: PTS0001 includes: A constructor can't take model, it's this machine's. Use it in sim.models(Tank, ...).
        label: HTMLElement, // expect: PTS0001 includes: A constructor can't take label, it's this machine's. Use it in an @on(Events.Shown) @local method.
        wheel: Wheel, // expect: PTS0001 includes: A constructor can't take a Wheel. Pass the values it needs.
        gun: Gun, // expect: PTS0001 includes: A constructor can't take gun, it's this machine's. Make Gun extend Simulated.
        hp: i32,
    ) {
        super();
        this.hp = hp;
        this.barrel = stage.add.image(0, 0, "barrel"); // expect: PTS0003 includes: A constructor can't set barrel, it's this machine's. Set it in sim.models(Tank, ...).
        this.fire = stage.input.keyboard!.addKey("A"); // expect: PTS0003 includes: A constructor can't set fire, it's this machine's. Set it in sim.models(Tank, ...).
        this.model = new THREE.Mesh(); // expect: PTS0003 includes: A constructor can't set model, it's this machine's. Set it in sim.models(Tank, ...).
        this.clock = new THREE.Clock(); // expect: PTS0003 includes: A constructor can't set clock, it's this machine's. Set it where it's declared.
        this.horn = null; // expect: PTS0003 includes: A constructor can't set horn, it's this machine's. Set it where it's declared.
        this.gun = new Gun(); // expect: PTS0003 includes: A constructor can't set gun, it's this machine's. Set it in sim.models(Tank, ...).
        this.gun.shots = 1; // expect: PTS0003 includes: A constructor can't use gun, it's this machine's. Make Gun extend Simulated.
        this.barrel.setDepth(2); // expect: PTS0003 includes: A constructor can't use barrel, it's this machine's. Use it in sim.models(Tank, ...).
        this.dress(); // expect: PTS0003 includes: A constructor can't call dress, which uses barrel. Call it in sim.models(Tank, ...).
        this.dressMore(); // expect: PTS0003 includes: A constructor can't call dressMore, which calls dress, which uses barrel. Call it in sim.models(Tank, ...).
    }
    dress() { this.barrel?.setDepth(3); }
    dressMore() { this.dress(); }
    begin() {
        this.hp = 3;
        this.barrel?.setDepth(3); // expect: PTS0003 includes: begin uses barrel, which belongs to the page
    }
    @simulate go() {
        if (this.fire?.isDown) this.hp += 1; // expect: PTS0002 includes: go can't use fire, it's this machine's. Send it in the player's Input.
        this.begin();
    }
    async later(wheel: Wheel) {
        await Match.wait(1);
        if (wheel.left) this.hp += 1;
    }
    @view show() { this.barrel?.setVisible(this.hp > 0); }
}
