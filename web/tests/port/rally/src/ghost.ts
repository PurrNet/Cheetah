import * as THREE from "three";
import type { Car } from "./car";

export class Ghost {
    readonly mesh: THREE.Mesh;
    private direction = new THREE.Vector3();
    private rest = 0;

    constructor(scene: THREE.Scene, x: number, z: number, private car: Car) {
        this.mesh = new THREE.Mesh(new THREE.SphereGeometry(0.6), new THREE.MeshStandardMaterial({ color: "#c8e0ff" }));
        this.mesh.position.set(x, 0.6, z);
        scene.add(this.mesh);
    }

    update(delta: number) {
        if (this.rest > 0) {
            this.rest -= delta;
            return;
        }
        this.direction.subVectors(this.car.mesh.position, this.mesh.position);
        this.direction.y = 0;
        if (this.direction.length() < 1.5) {
            this.car.hit();
            this.rest = 1.01;
            return;
        }
        this.direction.normalize();
        this.mesh.position.addScaledVector(this.direction, 3 * delta);
        this.mesh.lookAt(this.car.mesh.position);
    }
}
