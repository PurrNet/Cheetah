import { AnimatorController, defineEntity, Events, on, Physics3D, PurrAnimator, simulate, Simulated } from "@purrnet/cheetah";

// Its hips go 2 m along z in a second. A PurrAnimator applies that, so it's the object's motion and leaves the hips' pose
export const Gait = AnimatorController.define({
    clips: "./walk.gltf",
    params: { still: "bool" },
    layers: [{ states: { Walk: { clip: "Walk", loop: true } } }],
});

// ...and here none does: the same clip poses the hips as it has them
export const OnTheSpot = AnimatorController.define({
    clips: "./walk.gltf",
    params: { still: "bool" },
    layers: [{ states: { Walk: { clip: "Walk", loop: true } } }],
});

export class Walker extends Simulated {
    @on(Events.Started)
    static boot() {
        WalkerEntity.spawn({ walker: {} });
        Pusher.spawn({ walker: {} });
        Treadmill.spawn({ walker: {} });
    }

    @simulate drive(anim: PurrAnimator) {
        anim.setBool("still", false);
    }
}

export const WalkerEntity = defineEntity({ walker: Walker, anim: new PurrAnimator({ controller: Gait, applyRootMotion: true }) });
export const Pusher = defineEntity({
    walker: Walker,
    body: new Physics3D.Body({ type: "dynamic" }),
    ball: new Physics3D.SphereCollider({ radius: 0.5 }),
    anim: new PurrAnimator({ controller: Gait, applyRootMotion: true }),
});
export const Treadmill = defineEntity({ walker: Walker, anim: new PurrAnimator({ controller: OnTheSpot, applyRootMotion: false }) });
