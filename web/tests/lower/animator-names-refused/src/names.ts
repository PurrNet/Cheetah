import {
    AnimatorController, defineEntity, Events, f32, MatchEvent, on, PurrAnimator, simulate, Simulated,
} from "@purrnet/cheetah";

// Two names of one hash, which says which event a clip sends
export class plumless extends MatchEvent {}
export class buckeroo extends MatchEvent {}

/** A clip's event has one float. */
export class Struck extends MatchEvent {
    damage: f32 = 0;
    force: f32 = 0;
}

export const Rig = AnimatorController.define({ // expect: PTS0097 includes: "plumless" and "buckeroo" have the same hash
    params: { speed: "float", strike: "trigger" },
    layers: [
        {
            name: "Base",
            initial: "Idle",
            states: {
                Idle: { duration: 1, loop: true, events: [{ time: 0, event: plumless }, { time: 0.5, event: buckeroo }] },
                Strike: { duration: 0.4 },
            },
            transitions: [{ from: "Idle", to: "Strike", when: ["strike"] }, { from: "Strike", to: "Idle", exitTime: 1 }],
        },
        { name: "Arms", states: { Rest: { duration: 1 } } },
    ],
});

export const Other = AnimatorController.define({ // expect: PTS0097 includes: two floats, `damage` and `force`
    params: { height: "float" },
    layers: [{ name: "Base", states: { Fly: { duration: 1, events: [{ time: 0.5, event: Struck }] } } }],
});

export class Fighter extends Simulated {
    @on(Events.Started)
    static boot() {
        FighterEntity.spawn({ fighter: {} });
        BirdEntity.spawn({ bird: {} });
    }

    @simulate
    drive(anim: PurrAnimator) {
        anim.setFloat("sped", 1); // expect: PTS0096 includes: Fighter uses the parameter "sped", which isn't in the controller. It has "speed" and "strike"
        const pace = PurrAnimator.stringToHash("pace");
        anim.setFloat(pace, 1); // expect: PTS0096 includes: "pace"
        anim.setFloat("strike", 1); // expect: PTS0096 includes: as a Float, but in the controller it's a Trigger (controller Rig). Use setTrigger
        anim.setBool("strike", true);
        anim.play("Strke"); // expect: PTS0096 includes: uses the state "Strke"
        anim.play("Base.Strike");
        anim.crossFade("Strike", 0.1, 1); // expect: PTS0096 includes: in layer 1 ("Arms")
        if (anim.hasState(0, "Dance")) anim.setTrigger("strike");
        if (anim.getLayerIndex("Legs") >= 0) return; // expect: PTS0096 includes: uses the layer "Legs"
        if (anim.getCurrentStateInfo(0).isName("Idel")) anim.setTrigger("strike"); // expect: PTS0096 includes: "Idel"
        anim.setFloat("height", 1); // expect: PTS0096 includes: "height"
    }
}

export class Bird extends Simulated {
    @simulate
    fly(anim: PurrAnimator) {
        anim.setFloat("height", 1);
    }
}

export const FighterEntity = defineEntity({ fighter: Fighter, anim: new PurrAnimator({ controller: Rig }) });
export const BirdEntity = defineEntity({ bird: Bird, anim: new PurrAnimator({ controller: Other }) });
