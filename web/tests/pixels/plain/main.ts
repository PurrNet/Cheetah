import { Simulation } from "@purrnet/cheetah";
import { game } from "./game/game.js";
import { Runner } from "./match";

void Simulation.load(game).then(sim => console.log(sim.entities(Runner)));
