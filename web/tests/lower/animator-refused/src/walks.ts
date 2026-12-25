import { AnimatorController, defineEntity, PurrAnimator, Simulated } from "@purrnet/cheetah";

// Root motion with no clip that has any is said, not a walk on the spot
export const Clocks = AnimatorController.define({ // expect: PTS0098 includes: Clocks is played with `applyRootMotion`, and has no `clips` file
    params: {},
    layers: [{ name: "Base", states: { Walk: { duration: 1, loop: true } } }],
});

export class Walker extends Simulated {}

export const WalkerEntity = defineEntity({ walker: Walker, anim: new PurrAnimator({ controller: Clocks, applyRootMotion: true }) });
