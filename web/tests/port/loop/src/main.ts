import { Clock } from "./clock.js";
import { Game } from "./game.js";
import { Spinner } from "./own.js";
import { Plant, Snake } from "./steps.js";

new Game(document.querySelector("canvas")!.getContext("2d")!);
new Clock().tick();
new Spinner().update();
const plant = new Plant(), snake = new Snake();
plant.start();
snake.start();
setInterval(plant.update.bind(plant, 0.1), 100);
