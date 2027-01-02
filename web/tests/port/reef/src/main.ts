import Phaser from "phaser";
import { Reef } from "./reef";

export const page = new Phaser.Game({ width: 640, height: 360, backgroundColor: "#0b2a3c", banner: false, physics: { default: "arcade" }, scene: Reef });
