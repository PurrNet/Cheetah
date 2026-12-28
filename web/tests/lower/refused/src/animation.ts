import { before, simulate, Simulated, Stages } from "@purrnet/cheetah";

// Nothing in this game plays an animation to be before or after
export class Still extends Simulated {
    turn = 0;
    @simulate @before(Stages.Animation) pose() { this.turn = 0; } // expect: PTS0004 includes: needs an entity with a PurrAnimator, and this game has none
}
