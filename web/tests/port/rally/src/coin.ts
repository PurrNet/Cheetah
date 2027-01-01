import * as THREE from "three";
import type { Car } from "./car";

export class Coin {
    readonly mesh: THREE.Mesh;
    taken = false;
    private age = 0;
    private wait = 0;

    constructor(scene: THREE.Scene, public x: number, public z: number) {
        this.mesh = new THREE.Mesh(new THREE.TorusGeometry(0.4, 0.1), new THREE.MeshStandardMaterial({ color: "#ffe066" }));
        this.mesh.position.set(x, 1, z);
        scene.add(this.mesh);
    }

    update(delta: number, car: Car) {
        this.age += delta;
        this.mesh.rotation.y = this.age * 3;
        this.mesh.position.y = 1 + Math.sin(this.age * 2) * 0.2;
        if (this.taken) {
            this.wait -= delta;
            if (this.wait <= 0) {
                this.taken = false;
                this.mesh.visible = true;
            }
            return;
        }
        const dx = car.mesh.position.x - this.x;
        const dz = car.mesh.position.z - this.z;
        if (dx * dx + dz * dz < 2) {
            this.taken = true;
            this.wait = 2.01;
            this.mesh.visible = false;
            car.score++;
        }
    }
}
