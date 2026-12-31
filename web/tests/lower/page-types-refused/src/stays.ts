// What the match should have, or could be meant to: a package's types for it are no page's, and stay the error they were
import * as THREE from "three";
import type * as Phaser from "phaser";
import { local, Simulated, simulate, type i32 } from "@purrnet/cheetah";

type Handed = { stage: THREE.Scene; x: i32 }; // expect: PTS0001 includes: The match can't hold stage, it's this machine's. Remove it from Handed.

export class Stays extends Simulated {
    at = new THREE.Vector3(); // expect: PTS0001 includes: Vector3 isn't supported in simulated code
    path: THREE.Vector3[] = []; // expect: PTS0001 includes: THREE.Vector3 isn't supported in simulated code
    turn?: THREE.Quaternion; // expect: PTS0001 includes: THREE.Quaternion isn't supported in simulated code
    tint = new THREE.Color(); // expect: PTS0001 includes: Color isn't supported in simulated code
    area?: Phaser.Geom.Rectangle; // expect: PTS0001 includes: Phaser.Geom.Rectangle isn't supported in simulated code
    way?: Phaser.Math.Vector2; // expect: PTS0001 includes: Phaser.Math.Vector2 isn't supported in simulated code
    body?: Phaser.Physics.Arcade.Body; // expect: PTS0001 includes: Phaser.Physics.Arcade.Body isn't supported in simulated code. Use Physics2D.Body.
    still!: Phaser.Physics.Arcade.StaticBody; // expect: PTS0001 includes: Phaser.Physics.Arcade.StaticBody isn't supported in simulated code. Use Physics2D.Body.
    matter: MatterJS.BodyType | null = null; // expect: PTS0001 includes: Use Physics2D.Body.
    either: THREE.Mesh | string = ""; // expect: PTS0001 includes: THREE.Mesh | string isn't supported in simulated code
    whatever: any; // expect: PTS0001 includes: any isn't supported here
    done: () => void = () => {}; // expect: PTS0001 includes: () => void isn't supported in simulated code
    handed?: Handed;
    raw = new Float32Array(3); // expect: PTS0001 includes: Float32Array<ArrayBuffer> isn't supported in simulated code
    grown?: THREE.Mesh & { hp: number }; // expect: PTS0001 includes: THREE.Mesh & { hp: number } isn't supported in simulated code
    side: THREE.Side = 0; // expect: PTS0001 includes: THREE.Side isn't supported in simulated code
    named?: THREE.ColorRepresentation; // expect: PTS0001 includes: THREE.ColorRepresentation isn't supported in simulated code
    like?: THREE.Vector3Like; // expect: PTS0001 includes: THREE.Vector3Like isn't supported in simulated code
    tuple?: THREE.Vector3Tuple; // expect: PTS0001 includes: THREE.Vector3Tuple isn't supported in simulated code
    static loader = new THREE.TextureLoader(); // expect: PTS0001 includes: TextureLoader isn't supported in simulated code

    @local seen = new THREE.Vector3(); // This machine's own all the same, as it says so
    @simulate go() {}
}
