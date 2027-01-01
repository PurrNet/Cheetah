import * as THREE from "three";
import { Coin, Kart } from "./kart";

const renderer = new THREE.WebGLRenderer(), scene = new THREE.Scene(), camera = new THREE.PerspectiveCamera();
const clock = new THREE.Clock(), kart = new Kart(12), coins = [new Coin(), new Coin()];

function frame(): void {
  const dt = clock.getDelta(), time = clock.elapsedTime;
  kart.update(dt);
  for (const coin of coins) coin.update(time, dt);
  renderer.render(scene, camera);
  requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
