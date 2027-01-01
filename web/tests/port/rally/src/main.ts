import * as THREE from "three";
import { Car } from "./car";
import { Coin } from "./coin";
import { Ghost } from "./ghost";
import { Keys } from "./keys";

const renderer = new THREE.WebGLRenderer();
renderer.setSize(640, 360);
document.body.append(renderer.domElement);
const score = document.body.appendChild(document.createElement("div"));

const scene = new THREE.Scene();
scene.add(new THREE.HemisphereLight("#ffffff", "#263244", 2));
const camera = new THREE.PerspectiveCamera(60, 640 / 360, 0.1, 200);
camera.position.set(0, 20, -20);

const car = new Car(scene, new Keys());
const coins = [new Coin(scene, 0, 5), new Coin(scene, 4, 9), new Coin(scene, -3, 12)];
const ghosts = [new Ghost(scene, 1, 18, car), new Ghost(scene, -15, 3, car)];

const clock = new THREE.Clock();
renderer.setAnimationLoop(() => {
    const delta = Math.min(clock.getDelta(), 0.05);
    car.update(delta);
    for (const coin of coins) coin.update(delta, car);
    ghosts.forEach((ghost) => ghost.update(delta));
    camera.lookAt(car.mesh.position);
    score.textContent = `${car.score}`;
    renderer.render(scene, camera);
});
