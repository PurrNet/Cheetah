<!-- Written by the framework's docs tool from its shared page vr.md: edit that page and write it again, not this file. -->

# VR: a headset and hands

A headset and two hands are a player's input, like a stick or a button: the player's machine says where they are, and the
match hands them to the objects that player owns. Hold each in a `TrackedTransform`, a position and a rotation that are
sent small and that other players see move smoothly.

```ts
import { Input, Quat, Vec2, Vec3, type TrackedTransform } from "@purrnet/cheetah";

export class VrInput extends Input {
    // where each is in the play area, and how it's turned
    head: TrackedTransform = { position: Vec3.zero, rotation: Quat.identity };
    leftHand: TrackedTransform = { position: Vec3.zero, rotation: Quat.identity };
    rightHand: TrackedTransform = { position: Vec3.zero, rotation: Quat.identity };
    stick = Vec2.zero;                                  // walks
    turn = 0;                                           // turns the body
}
```

## Tell the match where they are

Each frame, a script of your own reads the headset and the hands and sets the input
([Input from your own script](input.md#input-from-your-own-script)).

The rig is a group of the page's scene with the camera and the two controllers in it:

```ts
import { Group, PerspectiveCamera, WebGLRenderer } from "three";

export const renderer = new WebGLRenderer({ antialias: true });
renderer.xr.enabled = true;
export const camera = new PerspectiveCamera(70, 1, 0.05, 200);
export const leftHand = renderer.xr.getControllerGrip(0);
export const rightHand = renderer.xr.getControllerGrip(1);
export const rig = new Group().add(camera, leftHand, rightHand);
```

The page reads it each frame:

```ts
import { Quat, Simulation, Vec3, type TrackedTransform } from "@purrnet/cheetah";
import type { Object3D } from "three";
import { game } from "./game/game.js";
import { camera, leftHand, renderer, rightHand } from "./rig.js";
import { VrInput } from "./vr-input.js";

const sim = await Simulation.load(game, { start: true });
const input = new VrInput();

function tracked(o: Object3D): TrackedTransform {
    const p = o.position, q = o.quaternion;             // in the rig, which is the play area
    return { position: new Vec3(p.x, p.y, p.z), rotation: new Quat(q.x, q.y, q.z, q.w) };
}

renderer.setAnimationLoop(() => {
    input.head = tracked(camera);
    input.leftHand = tracked(leftHand);
    input.rightHand = tracked(rightHand);
    sim.setInput(input);                                // and stick and turn, from the controllers' gamepads
    sim.frame();
});
```

**Set where they are in the play area, not in the world.** The match knows where the player's body is, and moves it by
the stick, a teleport or a push. A hand set in the world would be where the body was when it was sent, so it would trail
behind a player who walks.

## Move the body and its hands

The avatar walks where the head looks and keeps where its head and hands are, for everyone to see:

```ts
import { Match, position, Quat, rotation, simulate, Simulated, Vec3, view } from "@purrnet/cheetah";
import type { Object3D } from "three";
import { rig } from "./rig.js";
import { VrInput } from "./vr-input.js";

export class VrAvatar extends Simulated {
    speed = 2;
    @position headAt = Vec3.zero;                       // the match's
    @position leftAt = Vec3.zero;
    @position rightAt = Vec3.zero;
    @rotation headTurn = Quat.identity;
    @rotation leftTurn = Quat.identity;
    @rotation rightTurn = Quat.identity;

    @simulate follow(input: VrInput) {                  // the owner's, on every machine
        this.rotation = this.rotation.mul(Quat.euler(0, -input.turn * Math.PI * 0.5 * Match.deltaTime, 0));
        const walk = this.rotation.mul(input.head.rotation).rotate(new Vec3(input.stick.x, 0, -input.stick.y));
        this.position = this.position.add(new Vec3(walk.x, 0, walk.z).scale(this.speed * Match.deltaTime));

        this.headAt = input.head.position;
        this.headTurn = input.head.rotation;
        this.leftAt = input.leftHand.position;
        this.leftTurn = input.leftHand.rotation;
        this.rightAt = input.rightHand.position;
        this.rightTurn = input.rightHand.rotation;
    }

    @view show(model: Object3D) {                       // this machine, every frame
        for (const child of model.children) child.visible = !this.isOwner;
        if (this.isOwner) {                             // you: only where your play area is
            rig.position.copy(model.position);
            rig.quaternion.copy(model.quaternion);
            return;
        }
        place(model.getObjectByName("Head")!, this.headAt, this.headTurn);
        place(model.getObjectByName("LeftHand")!, this.leftAt, this.leftTurn);
        place(model.getObjectByName("RightHand")!, this.rightAt, this.rightTurn);
    }
}

function place(o: Object3D, p: Vec3, q: Quat) {
    o.position.set(p.x, p.y, p.z);
    o.quaternion.set(q.x, q.y, q.z, q.w);
}
```

## Draw your own hands from the headset

Your own hands are drawn from the headset, never from the match. A tick is some 16 ms and the headset draws every 8 to 14,
so hands drawn from the match would lag behind the ones you feel. Put your hand models under the rig's controllers, as
above: they move with your hands every frame, and the avatar only says where the play area is.

The match still has your hands, a tick later. What they do is decided there: what a hand grabs, hits or pushes is the
match's, tested against `leftHand` and `rightHand` in simulated code, so everyone agrees on it.

## What is sent

- **Its position is a tenth of a millimetre and its rotation about a hundredth of a degree.** The match has the rounded
  values on every machine, yours too. A headset and two hands in use take about a third of what the same values take
  as plain vectors and quaternions.
- **On a bad connection it stays where it was last known.** It never goes back to its default as other fields do, so it
  needs no absolute mark. A guess of another player's follows its motion for a moment first and then comes to rest, so a
  moving hand slows down instead of stopping dead.
- **What needn't be exact can be sent coarser**, in metres a step from 0.0001 to 0.1. Its rotation is rounded more too:

```ts
import { Input, precision, Quat, simulate, Simulated, Vec3, type TrackedTransform } from "@purrnet/cheetah";

export class BodyInput extends Input {
    @precision(0.001) hips: TrackedTransform = { position: Vec3.zero, rotation: Quat.identity };    // a millimetre
}

export class Body extends Simulated {
    hipsAt = Vec3.zero;

    @simulate follow(input: BodyInput) { this.hipsAt = input.hips.position; }
}
```

## What to know

- **A teleport or a snap turn is a press, not a stick.** Send it as a [command](commands.md), or as a bool that a guess
  lets go of at once.
- **The body turns about the middle of the play area.** A player who stands away from it swings around. To turn them where
  they stand, move the body back by as much as the turn moved the head.
- **The hands come from the player's machine**, so a cheater can put them anywhere. Where a hand reaches something that
  matters, check in the match how far it is from the head ([What a cheater can send](input.md#what-a-cheater-can-send)).
- **Anything tracked is the same**: a phone, a gun, a tracker on a foot. Give each a `TrackedTransform`.
