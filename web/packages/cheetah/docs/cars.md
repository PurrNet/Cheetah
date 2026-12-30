<!-- Written by the framework's docs tool from its shared page cars.md: edit that page and write it again, not this file. -->

# Cars and wheels

A car is a body held up by its wheels. Each wheel looks for the ground under it, holds up its share of the car with a
spring, and grips with a tire that a motor turns and a brake stops. The match simulates it, so every player sees the
same car in the same place, rolled back and replayed with everything else.

`Physics3D.WheelCollider` is a wheel of the match's physics: Unity's `WheelCollider`, its members in camelCase.

## Setting it up

Name each wheel in the car's `defineEntity`, beside its body:

```ts
import { defineEntity, Events, on, Physics3D, Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { Drift } from "./drift.js";
import { Driver } from "./driver.js";

const WHEEL = { radius: 0.35, suspensionDistance: 0.3 };

export const Car = defineEntity({
    driver: Driver,
    drift: Drift,
    body: new Physics3D.Body({ mass: 1500 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1.8, 0.5, 4) }),
    frontLeft: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(0.8, -0.1, 1.3), mesh: "WheelFL" }),
    frontRight: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(-0.8, -0.1, 1.3), mesh: "WheelFR" }),
    rearLeft: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(0.8, -0.1, -1.3), mesh: "WheelRL" }),
    rearRight: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(-0.8, -0.1, -1.3), mesh: "WheelRR" }),
});

export class Race extends Simulated {
    static cars: i32 = 0;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const car of Car.findAll())
            if (car.owner === e.player) return;   // they came back, and still have it

        Car.spawn({ position: new Vec3(Race.cars * 4, 1, 0), owner: e.player });
        Race.cars += 1;
    }
}
```

- `center` is the top of the wheel's travel, on the car. `suspensionDistance` is how far down it goes from there.
- `mesh` is the name of the wheel's object in the car's model. It then rides the suspension, steers and turns with no
  code. A name the model doesn't have is said in the page's console, with the names it has.
- A car faces **+z**, as glTF models do. Its left is then **+x**, and a positive `steerAngle` turns it left.

On the page, give the car its model as you give any entity one:

```ts
const { scene: model } = await new GLTFLoader().loadAsync("/car.glb");
sim.models(Car, () => model.clone());
```

## Driving it

```ts
import { Input, Match, Physics3D, simulate, Simulated, type Devices, type f32 } from "@purrnet/cheetah";

export class Pedals extends Input {
    gas: f32 = 0;
    turn: f32 = 0;
    brake = false;

    sample(devices: Devices) {
        const k = devices.keyboard;
        this.gas = (k.w.pressed ? 1 : 0) - (k.s.pressed ? 1 : 0);
        this.turn = (k.a.pressed ? 1 : 0) - (k.d.pressed ? 1 : 0);
        this.brake = k.space.pressed;
    }
}

export class Driver extends Simulated {
    turn: f32 = 0;

    @simulate
    drive(
        pedals: Pedals,
        frontLeft: Physics3D.WheelCollider, frontRight: Physics3D.WheelCollider,
        rearLeft: Physics3D.WheelCollider, rearRight: Physics3D.WheelCollider,
    ) {
        const step = 90 * Match.deltaTime;
        this.turn += Math.max(-step, Math.min(step, pedals.turn * 30 - this.turn));

        frontLeft.steerAngle = this.turn;
        frontRight.steerAngle = this.turn;
        rearLeft.motorTorque = pedals.gas * 1500;
        rearRight.motorTorque = pedals.gas * 1500;

        const wheels: Physics3D.WheelCollider[] = [frontLeft, frontRight, rearLeft, rearRight];
        for (const wheel of wheels) wheel.brakeTorque = pedals.brake ? 3000 : 0;
    }
}
```

A method asks for a wheel by the name `defineEntity` gives it: `frontLeft: Physics3D.WheelCollider` is the car's
`frontLeft`. Other code reaches it through its car, `car.frontLeft`.

Every setting of a wheel can be read and set in simulated code: `radius`, `suspensionDistance`, `suspensionSpring`, the
two friction curves, `enabled` and the rest.

One value of a curve or a spring is set where it is:

```ts
import { Physics3D, simulate, Simulated } from "@purrnet/cheetah";
import { Car } from "./car.js";

export class IcyRoad extends Simulated {
    @simulate
    static freeze() {
        for (const car of Car.findAll()) {
            const wheels: Physics3D.WheelCollider[] = [car.frontLeft, car.frontRight, car.rearLeft, car.rearRight];
            for (const wheel of wheels) wheel.sidewaysFriction.stiffness = car.position.z > 100 ? 0.4 : 1;
        }
    }
}
```

## Physics3D.Car

`Physics3D.Car` drives a car for you, by its top speed and how quickly it gets there. Your code gives it the pedals.

Put one beside the car's Body and its wheels, and ask for it in the tick:

```ts
import { defineEntity, Events, Input, on, Physics3D, simulate, Simulated, Vec3, type Devices, type f32 } from "@purrnet/cheetah";

export class Pedals extends Input {
    gas: f32 = 0;
    turn: f32 = 0;
    drift = false;

    sample(devices: Devices) {
        const k = devices.keyboard;
        this.gas = (k.w.pressed ? 1 : 0) - (k.s.pressed ? 1 : 0);
        this.turn = (k.a.pressed ? 1 : 0) - (k.d.pressed ? 1 : 0);
        this.drift = k.space.pressed;
    }
}

export class Racer extends Simulated {
    @simulate
    drive(pedals: Pedals, car: Physics3D.Car) {
        car.throttle = pedals.gas;
        car.steer = pedals.turn;
        car.handbrake = pedals.drift;
    }

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        RaceCar.spawn({ position: new Vec3(0, 1, 0), owner: e.player });
    }
}

const WHEEL = { radius: 0.35, suspensionDistance: 0.3 };

export const RaceCar = defineEntity({
    racer: Racer,
    body: new Physics3D.Body({ mass: 1500 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1.8, 0.5, 4) }),
    car: new Physics3D.Car({ topSpeed: 50, drive: "all" }),
    frontLeft: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(0.8, -0.1, 1.3) }),
    frontRight: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(-0.8, -0.1, 1.3) }),
    rearLeft: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(0.8, -0.1, -1.3) }),
    rearRight: new Physics3D.WheelCollider({ ...WHEEL, center: new Vec3(-0.8, -0.1, -1.3) }),
});
```

| Pedal | |
|---|---|
| `throttle` | -1 to 1. Below 0 it brakes while the car still goes forward, and then goes backwards |
| `steer` | -1 to 1. Above 0 is to the left, as a wheel's `steerAngle` is |
| `brake` | 0 to 1 |
| `handbrake` | locks the rear wheels, so the tail slides out |

| Setting | |
|---|---|
| `drive` | which wheels the engine turns: `"rear"`, `"front"` or `"all"` |
| `topSpeed`, `reverseSpeed` | in meters a second: 40 is 144 km/h |
| `acceleration`, `brakeForce` | in meters a second, each second. The tires still have to hold |
| `steerAngle`, `steerAngleAtTopSpeed` | how far the front wheels turn standing, and at top speed, in degrees |
| `steerSpeed` | how quickly they turn there, in degrees a second |
| `antiRoll` | how much the car resists leaning in a turn. 0 leaves it to the springs |
| `downforce` | what presses the car onto the road at top speed: 1 is its own weight again |

- A pedal stays where it was until your code moves it.
- `speed` is how fast the car goes forward, below 0 backwards. Read it anywhere, for a dashboard or a sound.
- Leave the wheels' `motorTorque`, `brakeTorque` and `steerAngle` alone: the car sets them every tick.

## What the wheel stands on

`groundHit()` says what is under the wheel, how hard it presses and how much the tire slips. In the air it is `null`.

```ts
import { Match, Physics3D, simulate, Simulated, type f32 } from "@purrnet/cheetah";

export class Drift extends Simulated {
    points: f32 = 0;

    @simulate
    score(rearLeft: Physics3D.WheelCollider) {
        const hit = rearLeft.groundHit();
        if (hit !== null && Math.abs(hit.sidewaysSlip) > 0.3) this.points += Match.deltaTime;
    }
}
```

## What this machine shows

The page and a `@view` method read the same members, as the frame shows them:

```ts
import { Physics3D, Simulated, view } from "@purrnet/cheetah";
import { Driver } from "./driver.js";

const rpm = document.querySelector("#rpm")!;
const skid = document.querySelector<HTMLAudioElement>("#skid")!;

export class Dashboard extends Simulated {
    @view
    static show(driver: Driver, rearLeft: Physics3D.WheelCollider) {
        if (!driver.isOwner) return;
        rpm.textContent = rearLeft.rpm.toFixed(0);
        skid.volume = Math.min(1, Math.abs(rearLeft.groundHit()?.sidewaysSlip ?? 0));
    }
}
```

Plain page code does the same with a car it has: `sim.entities(Car)[0]?.rearLeft.rpm`.

To move something by hand instead of naming a `mesh`, use `worldPose()`:

```ts
const { position, rotation } = car.frontLeft.worldPose();
sparks.position.copy(position);
sparks.quaternion.copy(rotation);
```

The page can't change a wheel: that would change it on one machine only. The error says what to write instead.

## What is refused

| You wrote | Write instead |
|---|---|
| A parameter that is none of the car's wheels (PTS0004) | One of the names the error lists |
| A wheel in a field, a struct or an event (PTS0001) | Keep the car, and use `car.frontLeft` |
| A wheel on an entity with no `Physics3D.Body`, or a static one (PTS0004) | `body: new Physics3D.Body({ mass: 1500 })` |
| `trigger`, `friction`, `bounce`, `density`, `offset`, `size` of a wheel (PTS0002) | The error names the wheel's own setting |
| `mesh` in simulated code or in `spawn` (PTS0002) | Set it in `defineEntity`: it is what the page shows |

## Good to know

- **A parked car sleeps.** It is held where it stops, on a slope too, and costs almost nothing until something wakes it: a
  motor, a wheel your code changes, or something that touches it.
- **A wheel is a ray down to the ground.** Nothing touches it, and no raycast finds it. Give the car a collider for that.
- **A wheel meets what its body meets**: the body's `layer` and `mask`, changed as the match runs too, unless the wheel has
  its own.
