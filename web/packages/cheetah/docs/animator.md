<!-- Written by the framework's docs tool from its shared page animator.md: edit that page and write it again, not this file. -->

# Animation the match depends on

Most animation is only looks: play it from this machine's code with the engine's own animation, and nothing changes
(see [What only this machine shows](views.md)).

Use a `PurrAnimator` when the match depends on the animation: a sword that hits at a certain frame, a hand bone that
holds a hitbox, a step that moves the character. It runs the state machine inside the match. It is rolled
back and replayed with the match, it follows the match's time scale, and the bones on screen follow the match's pose.

## Setting it up

Write the state machine in code with `AnimatorController.define`, and give the entity a `PurrAnimator` that uses it.
A state's clip can come from a `.glb` or `.gltf` file (`clips: "./knight.glb"` on the controller, `clip: "Swing"` on
the state), and the bones of the Three.js model follow the match. A state plays the file's animation of its own name
where it doesn't say another.

**To move the entity by its animation**, set `applyRootMotion`: `new PurrAnimator({ controller: KnightRig, applyRootMotion: true })`.
What the model's first bone travels along the ground, and how it turns, moves the entity instead of the bone. It needs a
`clips` file whose animations move that bone.

## Driving it from simulated code

Set its parameters and read its state in the match, as you would with the engine's own animator:

```ts
import {
    AnimatorController, command, defineEntity, MatchEvent, on, PurrAnimator, simulate, Simulated, type i32, type Sender,
} from "@purrnet/cheetah";

export class SwingHit extends MatchEvent {}

export const AutomatonRig = AnimatorController.define({
    params: { speed: "float", swing: "trigger" },
    layers: [{
        initial: "Idle",
        states: {
            Idle:  { duration: 1.0, loop: true },
            Walk:  { duration: 0.8, loop: true },
            Swing: { duration: 0.5, events: [{ time: 0.25, event: SwingHit }] },
        },
        transitions: [
            { from: "Idle",  to: "Walk",  when: [["speed", ">", 0.1]], duration: 0.1 },
            { from: "Walk",  to: "Idle",  when: [["speed", "<=", 0.1]], duration: 0.1 },
            { from: "*",     to: "Swing", when: ["swing"], duration: 0.05 },
            { from: "Swing", to: "Idle",  exitTime: 1.0, duration: 0.1 },
        ],
    }],
});

export class Automaton extends Simulated {
    moveSpeed = 0;
    swingQueued = false;
    idle = false;
    swingHits: i32 = 0;

    @command swing(_sender: Sender) {
        this.swingQueued = true;
    }

    @simulate drive(anim: PurrAnimator) {
        anim.setFloat("speed", this.moveSpeed);
        if (this.swingQueued) {
            anim.setTrigger("swing");
            this.swingQueued = false;
        }
        this.idle = anim.getCurrentStateInfo(0).isName("Idle");
    }

    // The Swing state's event at 0.25 s
    @on(SwingHit) onSwingHit(_e: SwingHit) {
        this.swingHits += 1;
    }
}

export const AutomatonEntity = defineEntity({
    automaton: Automaton,
    anim: new PurrAnimator({ controller: AutomatonRig }),
});
```

Take `PurrAnimator` as a parameter of a `@simulate`, `@on` or `@command` method; spawn the entity with
`AutomatonEntity.spawn({ automaton: {} })`. It has `setFloat`, `setBool`, `setInteger`, `setTrigger`, `resetTrigger`,
`getCurrentStateInfo`, `getNextStateInfo`, `getTransitionInfo`, `isInTransition`, `play`, `crossFade` and layer
weights. A state that `play` or `crossFade` starts shows its first frame for that tick and moves on in the next.

### Reading it from this machine's code

A HUD, a sound or a `@view` method reads the `PurrAnimator` by the same functions, `hero.anim.getFloat("speed")` of an
entity whose animator is `anim`: they answer as the last frame showed the match's animator, where it is in a blend included.
It changes nothing of the match there, so a change (`setFloat`, `play`) throws. Send a [command](commands.md) to ask the
match for it.

## Clip events

A clip event runs a match event at a moment of an animation, on every machine, when the match's animation crosses it.
During forward playback the step includes its ending time. It includes its starting time only on entry.
On a looping clip, time zero and the clip's end are the same point. An event at either fires on entry at
zero and on each wrap. Put it at just one end to avoid sending it twice.

Playback carries rounding forward so a small error from adding one tick doesn't build up on each
loop. Events, poses and root motion use the same playback time. At 60 ticks per second, a marker
halfway through a one-second loop at normal speed fires on the 30th step, then every 60 steps.
Changing speed, blending or interrupting a state can change when a marker fires. For a beat that
must continue independently of the animation, schedule it by match tick.

A state's `events` each name a `MatchEvent` class and a `time` in seconds into the state. Its `@on` methods on that
entity run when the match crosses that time. An event can also carry a `float`, an `int` and a `string`.

## Where a bone is

Simulated code reads the animator's states, and not its bones. Give the state's time to what depends on the pose: a hit
that lands at a part of the swing.

## Bones and time

- **Bones**: every frame shows the match's pose, on its way from the last tick to this one as the body is. Hitboxes have the
  tick's own pose.
- **What you read of a bone** in simulated code is this tick's pose, with what your code moved ([Where a bone is](#where-a-bone-is)).
- **Time**: the `PurrAnimator` advances by the match's scaled tick length, so pausing the match (a time scale of `0`)
  freezes animations and clip events on every machine (see [The match clock](time-scale.md)).
