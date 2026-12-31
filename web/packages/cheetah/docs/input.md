<!-- Written by the framework's docs tool from its shared page input.md: edit that page and write it again, not this file. -->

# Input in a simulated game

Your simulated code reads the players' input, and you write no networking for it. Each tick every player's input is
sent. A guest predicts its own movement immediately. If its input arrives after the server ran that
tick, the guest rolls back to the server's result. Keep steering in input. For a one-off request that
can run on a later tick, such as buying an item, send a [command](commands.md) and check the price
and balance when the server runs it.

**A press that reaches the match too late still counts, a moment later.** A long frame or a slow
connection can hold up a short tap until the match has run all its ticks with the button up. The
button is then pressed again for one tick, in one of that player's next inputs, so the match has the
tap once. It goes with the rest of that input: the player's aim by then, not the one they had. A
press from more than a second ago is dropped. This holds for each bool of an input and each key or
button simulated code reads. One marked absolute says what is, so it isn't pressed again, and one that
[adds up](#adding-up-between-ticks) is in a later tick anyway. The player who pressed it may see their
kick start, stop and start again. Count kicks from match state or [verified events](events.md).

**A held button can also stay down on the server.** If the release arrives late, the server can keep
using the last sample it received. The 0.15 second timeout and the rules for absolute and unpredicted
fields apply when a guest predicts another player's input. They do not expire input on the server.
For one action per press, check for a change from up to down in the match. For an action with a
maximum duration, enforce that limit in match ticks even if the player keeps holding the button.

**A remote hold can flicker or disappear.** When a guest predicts more than 0.15 seconds ahead, the
latest predicted tick can show a release even while incoming samples still say held. If every frame
stays that far ahead, the guest may never see the hold in the predicted view.
Mark a field absolute if retaining the last value suits the game, such as a
selected tool or an aim direction. Count actual releases from verified events.

For example, a raft can stop predicting forward motion but keep showing the paddle stroke.
Copy the same button into an ordinary movement field and an absolute field for the animation.
Drive movement only from the ordinary field. The animation then keeps the last known pose
until the release arrives. If the animation can wait for confirmation, use verified start and
stop events instead of sending a second field.

**A guest's first tick can read false while the button is held.** The server can run the
player's object before it has input for that tick. Until it has a sample, the button reads
false. If the next tick reads true, both a counter starting with `previous = false` and one
that waits for a false tick count a press. They differ only when the first tick reads true.

To ignore a button held through spawn, start with the action disabled in the local controls.
Send false until your own player object is ready and you see the button up on that device.
Then send the button normally. Reset this rule on each spawn. A tap before you enable the
action is ignored too.

A button let go and pressed again before the next sample is two presses: the match reads it up for one tick, and down
in the next. Pressed several times before one sample, it is still one more press.

Keep a kick in input if it only makes sense at the instant of contact. For an action that can wait,
like a survey ping, send one reliable [command](commands.md) per press from the local controls,
as in the cheer example. Check ownership, range and cooldown when the command runs. A delayed
ping then uses the player's position at that later tick.

## Whose input it is

A method that runs for an object reads the input of **the player who owns the object**, on every machine. An object
nobody owns reads **the host's**.

```ts
import { Match, simulate, Simulated, Vec3 } from "@purrnet/cheetah";
import { Controls } from "./controls.js";

export class Mover extends Simulated {
    speed = 5;

    @simulate move(controls: Controls) {             // the owner's input
        this.position = this.position.add(new Vec3(controls.move.x, 0, -controls.move.y).scale(this.speed * Match.deltaTime));
    }
}
```

A method of yours that `move` calls takes `controls` as a parameter too: `this.steer(controls)`.

In a game of one player that is the player's. In a game of several, give each player's object its owner where you
make it. Its children get the same owner ([Owners](spawning.md#its-children-get-the-owner-too)), so a hand or a weapon
under it reads that player's input too:

```ts
import { Events, on, Simulated, Vec3 } from "@purrnet/cheetah";
import { Mover } from "./mover.js";

export class Spawner extends Simulated {
    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const theirs of Mover.findAll())
            if (theirs.owner === e.player) return;                  // they came back, and still have it

        Mover.spawn({ position: Vec3.zero, owner: e.player });      // their input moves it
    }
}
```

When a player leaves, they let go of everything they held, on that tick: for an object they still own a held key or
button goes up, as if they had released it, and an input's fields are back at their defaults. A field marked
absolute (where they aim, the weapon they chose) keeps its last value, unless it is a button.
To take the object out of the match, see
[Removing it when they leave](spawning.md#removing-it-when-they-leave).

A `@view` method reads **this machine's** input, this frame's: it only shows.

**An input is a class that extends `Input`.** Its `sample` reads this tick's devices into its fields on the player's
own machine, and only its fields are sent. A `@simulate` method that takes it as a parameter gets the owner's. An
input's fields are numbers, booleans, vectors and the like: text, lists, maps and sets are refused (`PTS0001`).

```ts
import { Input, Vec2, type Devices } from "@purrnet/cheetah";

export class Controls extends Input {
    move = Vec2.zero;

    sample(devices: Devices) {
        const k = devices.keyboard;
        this.move = new Vec2((k.d.pressed ? 1 : 0) - (k.a.pressed ? 1 : 0), (k.w.pressed ? 1 : 0) - (k.s.pressed ? 1 : 0));
    }
}
```

A menu button that changes the match sends a command instead: [Commands](commands.md).

## What a cheater can send

A player's machine sends its input, so a changed game can send any number. Every machine repairs what comes in before your
code reads it:

- **Never NaN or infinity**: each becomes 0.
- **Sticks, triggers and keys stay in range**: each axis from -1 to 1, a trigger from 0 to 1.
- **What has no range isn't cut**: how far the mouse moved, where it points, and the camera.

The range is each axis's own. W and D held together are `(1, 1)`, which is longer than 1, so limit the length where
diagonal movement shouldn't be faster. Check rules, like a cooldown or a price, in the match.

**Your own input's fields have no range.** Limit each where you read it.

## Your own input

Input of your own (where the mouse points, a stick and a button read together) is a type the player's machine fills
from its `Devices` once a tick. The match sends it and hands it to a tick method of the objects that player owns.
Each button has `pressed` (held at any time since the last tick), `down` (going down this tick) and `up` (going up
this tick).

```ts
import { Input, Vec2, type Devices } from "@purrnet/cheetah";

export class Aim extends Input {
    at = Vec2.zero;
    kick = false;

    sample(devices: Devices) {
        const k = devices.keyboard;
        let x = devices.gamepad.leftStick.x;
        let y = devices.gamepad.leftStick.y;
        if (k.a.pressed) x = -1;
        if (k.d.pressed) x = 1;
        if (k.w.pressed) y = 1;
        if (k.s.pressed) y = -1;
        this.at = new Vec2(x, y);
        this.kick = k.space.down || devices.mouse.left.down;
    }
}
```

| You read | What it is |
|---|---|
| `devices.keyboard.w`, `space`, `leftShift`, `upArrow`, `digit1`, `f1`, `numpad0` and the rest | a key, by its place on the keyboard |
| `devices.mouse.left`, `right`, `middle`, `back`, `forward`; `position`, `delta`, `scroll` | the mouse's buttons; its place on the game's element in pixels from the bottom left, what it moved, the wheel |
| `devices.gamepad.leftStick`, `rightStick`, `leftTrigger`, `rightTrigger`, `buttonSouth` and the rest, `dpad.up`, `connected` | the first pad, by the standard mapping |
| `devices.pointer.position`, `delta`, `press`, `touch` | the mouse or the first finger, and whether it is a touch |

With the `canvas` option of `Simulation.load`, the mouse, touches and the screen's size are measured on that element,
and keys typed into the page's fields (`input`, `textarea`, `select`) stay with the page.

In `sample`, two taps of Space or two left clicks on consecutive ticks each give a `down`, even when `pressed`
stays true across both ticks. Holding the button gives one `down`, including when the keyboard auto-repeats.
Several presses before the same sample share one boolean. Use a [command](commands.md) per action if each must count.

## Input from your own script

When a value is worked out by your own code (mouse look with your own smoothing, an on-screen joystick, an aim
assist), that code sets the input itself:

```ts
import { absolute, dontExtrapolate, Events, type i32, Input, Match, on, Quat, simulate, Simulated, Vec2, Vec3 } from "@purrnet/cheetah";

export class PlayerInput extends Input {
    @absolute yaw = 0;                                  // where they face: a guess keeps it
    move = Vec2.zero;
    @dontExtrapolate jump = false;                      // a guess lets go of it at once
}

export class Walker extends Simulated {
    speed = 5;
    jumps: i32 = 0;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const theirs of Walker.findAll())
            if (theirs.owner === e.player) return;      // they came back, and still have it
        Walker.spawn({ owner: e.player });
    }

    @simulate walk(input: PlayerInput) {                // the owner's, on every machine
        const facing = Quat.euler(0, input.yaw, 0);
        const moved = facing.rotate(new Vec3(input.move.x, 0, input.move.y)).scale(this.speed * Match.deltaTime);
        this.position = this.position.add(moved);
        this.rotation = facing;
        if (input.jump) this.jumps++;
    }
}
```

The page fills one and hands it over each frame:

```ts
import { Simulation, Vec2 } from "@purrnet/cheetah";
import { game } from "./game/game.js";
import { PlayerInput } from "./walker.js";

const sim = await Simulation.load(game, { start: true });
const input = new PlayerInput();
let stick = Vec2.zero;                                  // your on-screen joystick's
addEventListener("mousemove", e => { input.yaw -= e.movementX * 0.005; });
addEventListener("keydown", e => {
    if (e.code !== "Space" || e.repeat) return;
    input.jump = true;
    sim.setInput(input);                               // remember the press even if frames stop
    input.jump = false;                                // the next frame sends the release
});

function frame() {
    input.move = stick;
    sim.setInput(input);
    sim.frame();
    requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
```

Each tick, `sample(devices)` starts with the values the page last submitted through `sim.setInput(input)`.
Changes made inside `sample` apply to that tick only. To keep a lane selection between key presses,
store the lane on the page and submit it with `sim.setInput` when it changes.

A headset, a hand or anything else that's tracked goes in a `TrackedTransform`: [VR](vr.md).

### Adding up between ticks

Frames and ticks don't line up: a tick can cover several frames, and a frame several ticks. That matters for what
**happened** in a frame: how far the mouse moved, how many steps the wheel turned, a tap. Mark such a field
`@accumulate`. Each time you set the input it's added to what waits, the next tick takes the whole sum, and the tick
after that has zero (`false` for a bool). So give it what is new in this frame, and never keep a total or reset one.

```ts
import { accumulate, type i32, Input, Quat, simulate, Simulated } from "@purrnet/cheetah";

export class TurretInput extends Input {
    @accumulate turn = 0;                               // how far, since the last tick
    @accumulate fire = false;                           // true in one tick
}

export class Turret extends Simulated {
    yaw = 0;
    shots: i32 = 0;

    @simulate aim(input: TurretInput) {
        this.yaw += Math.max(-0.07, Math.min(0.07, input.turn)); // no faster than 4 degrees a tick
        this.rotation = Quat.euler(0, this.yaw, 0);
        if (input.fire) this.shots++;
    }
}
```

`sim.setInput` takes what is in such a field and leaves zero in your object, so you only ever add to it:

```ts
import { Simulation } from "@purrnet/cheetah";
import { game } from "./game/game.js";
import { TurretInput } from "./turret.js";

const sim = await Simulation.load(game, { start: true });
const input = new TurretInput();
addEventListener("mousemove", e => { input.turn -= e.movementX * 0.005; });
addEventListener("mousedown", () => { input.fire = true; });

function frame() {
    sim.setInput(input);
    sim.frame();
    requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
```

For plain mouse look, keep sending where they face, marked absolute, as above. An input that comes late then costs
nothing, as the next one says it all. Adding up is for taps, and for movement the simulation has a say in: a turn limit,
recoil, a weapon that is heavy to swing.

### Several inputs

A game can have as many inputs as it has things to say: how a player moves in one, where they aim in another. Each is set
on its own, by whichever of your scripts knows it, and setting one leaves the others as they were.

Simulated code takes those it wants, in any order:

```ts
import { absolute, dontExtrapolate, type i32, Input, Match, Quat, simulate, Simulated, Vec2, Vec3 } from "@purrnet/cheetah";

export class MoveInput extends Input {
    direction = Vec2.zero;
    @dontExtrapolate jump = false;
}

export class AimInput extends Input {
    @absolute yaw = 0;
    @dontExtrapolate fire = false;
}

export class Hover extends Simulated {
    shots: i32 = 0;

    @simulate move(move: MoveInput) {                   // only how they move
        this.position = this.position.add(new Vec3(move.direction.x, 0, move.direction.y).scale(5 * Match.deltaTime));
    }

    @simulate shoot(aim: AimInput, move: MoveInput) {   // both
        this.rotation = Quat.euler(0, aim.yaw, 0);
        if (aim.fire && !move.jump) this.shots++;
    }
}
```

Each tick sends the inputs simulated code takes, all in one message of about 1 KB at most. One that nothing takes isn't sent.

### What to know

- **The last value you set is what every tick sends**, until you set another. So set totals (the yaw). What the mouse
  moved this frame goes in a field that [adds up](#adding-up-between-ticks).
- **What adds up is in exactly one tick.** When a player's input comes too late for its tick, that tick has zero in the
  field, and one of the player's next inputs has what it missed. It's the same for what the mouse and its wheel moved
  when simulated code reads them itself. A bool is true if any of them was. A field with limits
  (`[Clamp(-30, 30)]`) holds a tick's sum to them, and what is over is gone. What you set before the match started
  isn't in it.
- **A bool that belongs to a number needs care.** The bool stays true until it's sampled and the number is the last
  you set, so `place = true` with `slot = 2` in one frame and `slot = 5` in the next sends the tap with slot 5. Send
  the two together as a [command](commands.md), or change the number only once the tap has been sampled.
- **During a match, a bool stays true until sampled locally.** A sample belongs to a tick. If your
  player object spawns later, it cannot read that earlier sample. To accept a tap during loading,
  keep it in your local controls until your own player object is ready, then submit it once.
  Clear the pending tap if you leave. To test startup, log the value on the object's first tick
  as well as the frame when you pressed the button.
- An input holds numbers, bools, vectors and enums. Simulated code can still read the devices beside it.
- **A guest predicts other players' input** from their last samples so their objects move on without waiting.
  A guess keeps each field for 0.15 seconds and then lets it go back to its default, as if they let go. A field that
  says where or which (where they face, a weapon chosen) is marked absolute, and a guess keeps it however long it goes
  on. One that a guess should let go of at once (a jump button, so it isn't held down for others) is marked not to
  extrapolate. One that adds up has zero in a guess.

- The fields are copied, so you can keep one object and change it, as above.
- If a press and release both happen while frames stop, changing the object alone loses the press.
  Call `sim.setInput(input)` when the press happens. A later call with `false` leaves that press in the
  next local sample. For keyboard or mouse input, `sample` can also read the button's `down` directly.
- A local sample can still arrive late at the host. A press or an `@accumulate` field is then in a later tick. Use a
  [command](commands.md) for an action that must count one by one.
- `setInput` with anything else throws, and says which classes the game's inputs are.

To have the input read the devices itself as well, give it a sample method (above). It runs once a tick on the player's
machine, after what you set: the fields have your values, and it can change them.

## Where the simulation differs

- **A tick, not a frame.** A key going down is true for one tick. A tap between ticks reaches the next local sample. A key
  let go and pressed again between two ticks goes up in the first and down in the second.
- **Whose input.** In your engine, input is this machine's. In simulated code it is the owner's, on every machine.
- **Losing the focus lets go.** When the game's window loses the focus, every key, mouse button and pad button that is
  held goes up, and stays up until the player presses it again.
