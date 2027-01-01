import * as THREE from "three";
import type { Keys } from "./keys";

export class Car {
    readonly mesh = new THREE.Group();
    readonly velocity = new THREE.Vector3();
    speed = 0;
    heading = 0;
    score = 0;
    private stunned = 0;

    constructor(scene: THREE.Scene, private keys: Keys) {
        const body = new THREE.Mesh(new THREE.BoxGeometry(1, 0.5, 2), new THREE.MeshStandardMaterial({ color: "#f6b73c" }));
        body.position.y = 0.5;
        this.mesh.add(body);
        scene.add(this.mesh);
    }

    update(delta: number) {
        if (this.stunned > 0) {
            this.stunned -= delta;
        } else {
            if (this.keys.forward) this.speed += 12 * delta;
            if (this.keys.back) this.speed -= 20 * delta;
            if (this.keys.left) this.heading += 2 * delta;
            if (this.keys.right) this.heading -= 2 * delta;
        }
        this.speed *= 1 - 0.8 * delta;
        this.velocity.set(Math.sin(this.heading), 0, Math.cos(this.heading)).multiplyScalar(this.speed);
        this.mesh.position.addScaledVector(this.velocity, delta);
        this.mesh.position.x = THREE.MathUtils.clamp(this.mesh.position.x, -20, 20);
        this.mesh.position.z = THREE.MathUtils.clamp(this.mesh.position.z, -20, 20);
        this.mesh.rotation.y = this.heading;
    }

    hit() {
        this.speed = -this.speed * 0.5;
        this.stunned = 0.52;
        this.score = Math.max(0, this.score - 1);
    }
}
