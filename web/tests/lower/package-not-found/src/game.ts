// TypeScript finds no @purrnet/cheetah, so no class here is a simulated one: said, or the game would be built with nothing in it
import { simulate, Simulated } from "@purrnet/cheetah"; // expect: PTS0010

export class Mover extends Simulated {
    x = 0;

    @simulate
    move(): void {
        this.x += 1;
    }
}
