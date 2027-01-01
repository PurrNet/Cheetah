// Three.js's MathUtils, as far as it only works a number out, by each name it's called by. tests/same_answers/cases/typescript/
// three_math.txt runs each of them beside Three.js's own.
import * as THREE from "three";
import { MathUtils } from "three";
import { clamp } from "three/src/math/MathUtils.js";
import { Events, on, Simulated, simulate, View, type f32, type i32 } from "@purrnet/cheetah";

const TURN = MathUtils.degToRad(30), { lerp: mix } = THREE.MathUtils;
const eased = (t: f32): f32 => MathUtils.smoothstep(t, 0, 1);

export class Car extends Simulated {
    speed: f32 = 0;
    lane: i32 = 1;
    wheel: f32 = MathUtils.degToRad(5);
    mesh = new THREE.Mesh();

    @on(Events.Started) static start() { Car.spawn(); }

    @simulate drive() {
        this.speed = THREE.MathUtils.damp(this.speed, 10, 3, 1 / 60); // In one method with what changes the car
        this.lane = THREE.MathUtils.clamp(this.lane + 1, 0, 2);
        this.wheel = clamp(mix(this.wheel, TURN, eased(0.25)), -TURN, TURN) + THREE.MathUtils.DEG2RAD;
        this.lane = MathUtils.euclideanModulo(this.lane - 3, 3);
        View(() => { this.mesh.rotation.z = THREE.MathUtils.lerp(this.mesh.rotation.z, this.wheel, 0.1); });
    }

    @simulate other() {
        this.speed += MathUtils.radToDeg(MathUtils.mapLinear(this.speed, 0, 1, 2, 3)) + MathUtils.pingpong(this.speed) + MathUtils.inverseLerp(1, 2, this.speed);
    }
}
