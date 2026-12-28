---
title: Cars and wheels
features: [wheel-colliders]
---

A car is a body held up by its wheels. Each wheel looks for the ground under it, holds up its share of the car with a
spring, and grips with a tire that a motor turns and a brake stops. The match simulates it, so every player sees the
same car in the same place, rolled back and replayed with everything else.

:::unity
`PurrWheelCollider` is Unity's `WheelCollider` for the match: the same fields, the same members, and it drives the same.

## Setting it up

**You have a car made with Unity's `WheelCollider`s.** Right-click it in the Hierarchy > **PurrNet Cheetah > Make Bodies
Simulated**. Its `Rigidbody` and all its `WheelCollider`s become `PurrRigidbody` and `PurrWheelCollider` with their
values. Then change the types in your script (`public WheelCollider frontLeft;` to `public PurrWheelCollider frontLeft;`)
and drag the wheels in again.

**You start from nothing:**

1. Put a `PurrRigidbody` on the car, with a Mass of about 1500, and a `BoxCollider` for its body.
2. Give each wheel an empty object under the car, at the top of its suspension, and add **Purr Wheel Collider** to it.
3. Set its **Radius** and **Suspension Distance** to fit your model. The Scene view draws both.
4. Drag the wheel's model into **Wheel Mesh**. It then rides the suspension, steers and turns with no code. The model
   must be its own object, beside the wheel's and not above it.

```
Car            PurrRigidbody, BoxCollider, your script
  Wheels
    FrontLeft  PurrWheelCollider (Wheel Mesh: FrontLeftMesh)
  Meshes
    FrontLeftMesh
```
:::

:::web
`Physics3D.WheelCollider` is a wheel of the match's physics: Unity's `WheelCollider`, its members in camelCase.

## Setting it up

Name each wheel in the car's `defineEntity`, beside its body:

```ts web file=car.ts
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

```ts web fragment
const { scene: model } = await new GLTFLoader().loadAsync("/car.glb");
sim.models(Car, () => model.clone());
```
:::

:::godot godot-csharp
The match has Godot's own cars: a `VehicleBody3D` with a `VehicleWheel3D` under it for each wheel. They keep Godot's
settings and names, and drive as Godot's do.

## Setting it up

**You have a car made with `VehicleBody3D`.** Make its script extend `SimulatedVehicleBody3D` and drive it in the tick, as
below. Its wheels and its Inspector settings stay as they are.

**You start from nothing:**

1. Add a `VehicleBody3D` with a Mass of about 1000, and a `CollisionShape3D` under it for its body.
2. Add a `VehicleWheel3D` under it for each wheel, at the top of its suspension. Turn **Use As Traction** on for the ones
   the engine drives and **Use As Steering** on for the ones that steer.
3. Set each one's **Radius** and **Rest Length** to fit your model, and its **Stiffness** (about 40 for a car).
4. Put the wheel's model under its `VehicleWheel3D`. It then rides the suspension, steers and turns with no code.
5. Give the `VehicleBody3D` a script that extends `SimulatedVehicleBody3D`.

```
Car            VehicleBody3D, your script
  Shape        CollisionShape3D
  FrontLeft    VehicleWheel3D (Use As Steering)
    Model
  RearLeft     VehicleWheel3D (Use As Traction)
    Model
```

A car faces **+z**, as Godot's do. Its left is then **+x**, and a positive steering turns it left. A `VehicleBody3D` with no
script is in the match too, for other nodes' code to drive.
:::

:::unreal
`UPurrWheelComponent` is a wheel of the match's: Chaos Vehicles aren't the same on two machines.

## Setting it up

1. Make a Blueprint of your car's class. Its root is the car's body: a **Box** (Box Collision), or a mesh with collision.
2. **Add > Purr Body**, and set its Mass to about 1500.
3. **Add > Purr Wheel** for each wheel, under the root, where the wheel is at rest. Set its **Wheel Radius**, and **Suspension
   Max Raise** and **Max Drop**, how far it goes up and down from there.
4. Put each wheel's mesh under its Purr Wheel. It then rides the suspension, steers and turns with no code.

```
BP_Car
  Box              the root
    Hull           a Static Mesh
    FrontLeft      Purr Wheel
      FrontLeftMesh
  Body             Purr Body
```
:::

## Driving it

```csharp unity
public class Car : SimulatedIdentity
{
    public PurrWheelCollider frontLeft, frontRight, rearLeft, rearRight;
    public float motor = 1500, brakes = 3000, steering = 30;
    float turn;

    [Simulate]
    void Drive()
    {
        float gas = Input.GetAxisRaw("Vertical") * motor;
        turn = Mathf.MoveTowards(turn, Input.GetAxisRaw("Horizontal") * steering, 90 * Match.deltaTime);
        float brake = Input.GetKey(KeyCode.Space) ? brakes : 0;

        rearLeft.motorTorque = gas;
        rearRight.motorTorque = gas;
        frontLeft.steerAngle = turn;
        frontRight.steerAngle = turn;
        frontLeft.brakeTorque = brake;
        frontRight.brakeTorque = brake;
        rearLeft.brakeTorque = brake;
        rearRight.brakeTorque = brake;
    }
}
```

```gdscript godot file=car.gd
class_name Car
extends SimulatedVehicleBody3D

@export var motor := 1500.0
@export var brakes := 30.0


#@simulate
func _drive(delta: float) -> void:
	engine_force = Input.get_axis("move_back", "move_forward") * motor
	steering = move_toward(steering, Input.get_axis("move_right", "move_left") * 0.5, 1.5 * delta)
	brake = brakes if Input.is_action_pressed("ui_accept") else 0.0
```

```csharp godot-csharp file=Car.cs
public partial class Car : SimulatedVehicleBody3D
{
    [Export] public float Motor = 1500;
    [Export] public float Brakes = 30;

    [Simulate]
    void Drive()
    {
        EngineForce = Input.GetAxis("move_back", "move_forward") * Motor;
        Steering = Mathf.MoveToward(Steering, Input.GetAxis("move_right", "move_left") * 0.5f, 1.5f * Match.DeltaTime);
        Brake = Input.IsActionPressed("ui_accept") ? Brakes : 0;
    }
}
```

```ts web file=driver.ts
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

```cpp unreal file=Car.h
UCLASS()
class ACar : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrWheelComponent> FrontLeft;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrWheelComponent> FrontRight;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrWheelComponent> RearLeft;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrWheelComponent> RearRight;
	UPROPERTY(EditAnywhere) float Motor = 1500;              // newton meters, as the brakes
	UPROPERTY(EditAnywhere) float Brakes = 3000;
	UPROPERTY(EditAnywhere) float Steering = 30;
	UPROPERTY() float Turn = 0;

	ACar()
	{
		UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));   // #include "Components/BoxComponent.h"
		Box->SetBoxExtent(FVector(200, 90, 25));
		Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		RootComponent = Box;
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
		Body->Mass = 1500;
		FrontLeft = Wheel(TEXT("FrontLeft"), FVector(130, -80, -25));
		FrontRight = Wheel(TEXT("FrontRight"), FVector(130, 80, -25));
		RearLeft = Wheel(TEXT("RearLeft"), FVector(-130, -80, -25));
		RearRight = Wheel(TEXT("RearRight"), FVector(-130, 80, -25));
	}

	SIMULATE(WithOwner) void Drive()
	{
		const float Gas = (Input::IsKeyDown(EKeys::W) ? Motor : 0) - (Input::IsKeyDown(EKeys::S) ? Motor : 0);
		const float Way = (Input::IsKeyDown(EKeys::D) ? Steering : 0) - (Input::IsKeyDown(EKeys::A) ? Steering : 0);
		const float Brake = Input::IsKeyDown(EKeys::SpaceBar) ? Brakes : 0;
		Turn = FMath::FInterpConstantTo(Turn, Way, Match::DeltaTime(), 90);

		RearLeft->SetDriveTorque(Gas);
		RearRight->SetDriveTorque(Gas);
		FrontLeft->SetSteerAngle(Turn);
		FrontRight->SetSteerAngle(Turn);
		FrontLeft->SetBrakeTorque(Brake);
		FrontRight->SetBrakeTorque(Brake);
		RearLeft->SetBrakeTorque(Brake);
		RearRight->SetBrakeTorque(Brake);
	}

private:
	UPurrWheelComponent* Wheel(const TCHAR* Name, const FVector& At)
	{
		UPurrWheelComponent* One = CreateDefaultSubobject<UPurrWheelComponent>(Name);   // #include "PurrWheelComponent.h"
		One->SetupAttachment(RootComponent);
		One->SetRelativeLocation(At);
		One->WheelRadius = 35;
		return One;
	}
};
```

:::godot godot-csharp
What the car is told goes to every wheel: its engine force to those with Use As Traction, its steering to those with Use As
Steering, its brake to all. A wheel can be told by itself too, and keeps that until the car is told again. Every setting
of a wheel can be read and set in simulated code, by Godot's name for it:

```gdscript godot file=icy_car.gd
class_name IcyCar
extends SimulatedVehicleBody3D

@onready var wheels: Array[VehicleWheel3D] = [$FrontLeft, $FrontRight, $RearLeft, $RearRight]


#@on(spawned)
func _on_ice() -> void:
	for wheel in wheels:
		wheel.wheel_friction_slip = 1.0
```

```csharp godot-csharp file=IcyCar.cs
public partial class IcyCar : SimulatedVehicleBody3D
{
    [Export] public VehicleWheel3D[] Wheels;

    [On<Events.Spawned>]
    void OnIce()
    {
        foreach (var wheel in Wheels)
            wheel.WheelFrictionSlip = 1;
    }
}
```
:::

:::web
A method asks for a wheel by the name `defineEntity` gives it: `frontLeft: Physics3D.WheelCollider` is the car's
`frontLeft`. Other code reaches it through its car, `car.frontLeft`.
:::

:::unity web
Every setting of a wheel can be read and set in simulated code: `radius`, `suspensionDistance`, `suspensionSpring`, the
two friction curves, `enabled` and the rest.
:::

:::unity
As in Unity, a curve or a spring is read, changed and set again:
:::

:::web
One value of a curve or a spring is set where it is:
:::

:::unity web

```csharp unity
public class IcyRoad : SimulatedIdentity
{
    public PurrWheelCollider[] wheels;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        foreach (var wheel in wheels)
        {
            var friction = wheel.sidewaysFriction;
            friction.stiffness = 0.4f;
            wheel.sidewaysFriction = friction;
        }
    }
}
```

```ts web file=icy-road.ts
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

:::

:::unreal
A C++ car sets its wheels up in its constructor, as above, and a Blueprint in its Components panel. Every setting in Details has a
`Get` and a `Set` in simulated code: `SetWheelRadius`, `SetSpringRate`, `SetSidewaysFriction` and the rest:

```cpp unreal file=IcyRoad.h
UCLASS()
class AIcyRoad : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ON(Spawned) void Freeze()
	{
		for (UPurrWheelComponent* Wheel : Match::FindAll<UPurrWheelComponent>())
		{
			FPurrWheelFriction Friction = Wheel->GetSidewaysFriction();
			Friction.Stiffness = 0.4f;
			Wheel->SetSidewaysFriction(Friction);
		}
	}
};
```

A torque and an angle stay until the next call. In a Blueprint each is a node.
:::

:::godot godot-csharp
## PurrCar

`PurrCar` drives a car for you, by its top speed and how quickly it gets there. Your code gives it the pedals.
:::

:::godot
1. Add a **PurrCar** node right under the car's `VehicleBody3D`.
2. Set its fields in the Inspector, and give it the pedals each tick:
:::

:::godot-csharp
1. Add a `Node` right under the car's `VehicleBody3D`, and attach `addons/purr/csharp/PurrCar.cs` to it. (The **PurrCar** in
   the Add Child Node dialog is GDScript's, which C# can't drive.)
2. Build the project, set its fields in the Inspector, and give it the pedals each tick:
:::

:::godot godot-csharp
```gdscript godot file=racer.gd
class_name Racer
extends SimulatedVehicleBody3D

@onready var car: PurrCar = $PurrCar


#@simulate
func _drive(_delta: float) -> void:
	car.throttle = Input.get_axis("move_back", "move_forward")
	car.steer = Input.get_axis("move_right", "move_left")
	car.handbrake = Input.is_action_pressed("ui_accept")
```

```csharp godot-csharp file=Racer.cs
public partial class Racer : SimulatedVehicleBody3D
{
    [Simulate]
    void Drive(PurrCar car)
    {
        car.Throttle = Input.GetAxis("move_back", "move_forward");
        car.Steer = Input.GetAxis("move_right", "move_left");
        car.Handbrake = Input.IsActionPressed("ui_accept");
    }
}
```

| Pedal | |
|---|---|
| Throttle | -1 to 1. Below 0 it brakes while the car still goes forward, and then goes backwards |
| Steer | -1 to 1. Above 0 is to the left, as `VehicleBody3D`'s own steering is |
| Brake | 0 to 1 |
| Handbrake | Locks the wheels that don't steer, so the tail slides out |

| Setting | |
|---|---|
| Top Speed, Reverse Speed | in meters a second: 40 is 144 km/h |
| Acceleration, Braking | in meters a second, each second. The tires still have to hold |
| Steer Angle, Steer Angle At Top Speed | how far the wheels turn standing, and at top speed, in degrees |
| Steer Speed | how quickly they turn there, in degrees a second |
| Anti Roll | how much the car resists leaning in a turn. 0 leaves it to the springs |
| Downforce | what presses the car onto the road at top speed: 1 is its own weight again |

- A pedal stays where it was until your code moves it.
- `speed` (`Speed` in C#) is how fast the car goes forward, below 0 backwards. Read it anywhere, for a dashboard or a sound.
- The wheels with **Use As Traction** drive and the ones with **Use As Steering** steer, as without it.
- Leave the car's own engine force, steering and brake alone: `PurrCar` sets them every tick.
- A `VehicleBody3D` with no script can have one too. Another node drives it by an exported `PurrCar` field.
:::

:::unity
## PurrCar

`PurrCar` drives a car for you, by its top speed and how quickly it gets there. Your code gives it the pedals.

1. Add a **Purr Car** beside the car's `PurrRigidbody`. It finds the car's wheels itself.
2. Set its fields in the Inspector, and give it the pedals each tick:
:::

:::unreal
## Purr Car

`UPurrCarComponent` drives a car for you, by its top speed and how quickly it gets there. Your code gives it the pedals.

1. **Add > Purr Car** to the car's Actor, beside its Purr Body. It finds the car's wheels itself.
2. Set it up in its Details, and give it the pedals each tick. In a Blueprint, drag it into the graph and use its **Set
   Throttle**, **Set Steer**, **Set Brake** and **Set Handbrake** from Event Simulated Tick. In C++:
:::

:::unity unreal
```csharp unity
public class Racer : SimulatedIdentity
{
    [Simulate]
    void Drive(PurrCar car)
    {
        car.throttle = Input.GetAxisRaw("Vertical");
        car.steer = Input.GetAxisRaw("Horizontal");
        car.handbrake = Input.GetKey(KeyCode.Space);
    }
}
```

```cpp unreal file=Racer.h
UCLASS()
class ARacer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCarComponent> Pedals;   // #include "PurrCar.h"

	ARacer() { Pedals = CreateDefaultSubobject<UPurrCarComponent>(TEXT("Pedals")); }   // and its body and wheels, as above

	SIMULATE(WithOwner) void Drive()
	{
		Pedals->Throttle = (Input::IsKeyDown(EKeys::W) ? 1 : 0) - (Input::IsKeyDown(EKeys::S) ? 1 : 0);
		Pedals->Steer = (Input::IsKeyDown(EKeys::D) ? 1 : 0) - (Input::IsKeyDown(EKeys::A) ? 1 : 0);
		Pedals->bHandbrake = Input::IsKeyDown(EKeys::SpaceBar);
	}
};
```

| Pedal | |
|---|---|
| Throttle | -1 to 1. Below 0 it brakes while the car still goes forward, and then goes backwards |
| Steer | -1 to 1. Above 0 is to the right |
| Brake | 0 to 1 |
| Handbrake | Locks the rear wheels, so the tail slides out |
:::

:::unity
| Setting | |
|---|---|
| Drive | which wheels the engine turns: Rear, Front or All |
| Top Speed, Reverse Speed | in meters a second: 40 is 144 km/h |
| Acceleration, Brake Force | in meters a second, each second. The tires still have to hold |
| Steer Angle, Steer Angle At Top Speed | how far the front wheels turn standing, and at top speed, in degrees |
| Steer Speed | how quickly they turn there, in degrees a second |
| Anti Roll | how much the car resists leaning in a turn. 0 leaves it to the springs |
| Downforce | what presses the car onto the road at top speed: 1 is its own weight again |

- A pedal stays where it was until your code moves it.
- `speed` is how fast the car goes forward, below 0 backwards. Read it anywhere, for a dashboard or a sound.
- Leave the wheels' `motorTorque`, `brakeTorque` and `steerAngle` alone: `PurrCar` sets them every tick.
:::

:::unreal
| Setting | |
|---|---|
| Drive | which wheels the engine turns: Rear, Front or All |
| Top Speed, Reverse Speed | in centimeters a second: 4000 is 144 km/h |
| Acceleration, Brake Force | in centimeters a second, each second. The tires still have to hold |
| Steer Angle, Steer Angle At Top Speed | how far the front wheels turn standing, and at top speed, in degrees |
| Steer Speed | how quickly they turn there, in degrees a second |
| Anti Roll | how much the car resists leaning in a turn. 0 leaves it to the springs |
| Downforce | what presses the car onto the road at top speed: 1 is its own weight again |

- A pedal stays where it was until your code moves it.
- `Speed` is how fast the car goes forward, below 0 backwards. Read it anywhere, for a dashboard or a sound.
- Leave the wheels' drive torque, brake torque and steer angle alone: the Purr Car sets them every tick.
:::

:::web
## Physics3D.Car

`Physics3D.Car` drives a car for you, by its top speed and how quickly it gets there. Your code gives it the pedals.

Put one beside the car's Body and its wheels, and ask for it in the tick:

```ts web project=pedals file=racer.ts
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
:::

## What the wheel stands on

:::unity
`GetGroundHit` says what is under the wheel, how hard it presses and how much the tire slips.
:::

:::web
`groundHit()` says what is under the wheel, how hard it presses and how much the tire slips. In the air it is `null`.
:::

:::godot
`is_in_contact()` says whether the wheel is on the ground, `get_contact_body()` on what, and `get_skidinfo()` how much of its
grip it has: `1` rolling, `0` sliding.
:::

:::godot-csharp
`IsInContact()` says whether the wheel is on the ground, `GetContactBody()` on what, and `GetSkidinfo()` how much of its
grip it has: `1` rolling, `0` sliding.
:::

:::unreal
`IsGrounded()` says whether the wheel is on the ground, `GetGroundActor()` on what, `GetGroundForce()` how hard it presses, in
newtons, and `GetForwardSlip()` and `GetSidewaysSlip()` how much the tire slips.
:::

```csharp unity
public class Drift : SimulatedIdentity
{
    public PurrWheelCollider rear;
    public float points;

    [Simulate]
    void Score()
    {
        if (rear.GetGroundHit(out WheelHit hit) && Mathf.Abs(hit.sidewaysSlip) > 0.3f)
            points += Match.deltaTime;
    }
}
```

```gdscript godot file=drift_car.gd
class_name DriftCar
extends SimulatedVehicleBody3D

@onready var rear: VehicleWheel3D = $RearLeft
var points := 0.0


#@simulate
func _score(delta: float) -> void:
	if rear.is_in_contact() and rear.get_skidinfo() < 0.7:
		points += delta
```

```csharp godot-csharp file=DriftCar.cs
public partial class DriftCar : SimulatedVehicleBody3D
{
    [Export] public VehicleWheel3D Rear;
    public float Points;

    [Simulate]
    void Score()
    {
        if (Rear.IsInContact() && Rear.GetSkidinfo() < 0.7f)
            Points += Match.DeltaTime;
    }
}
```

```ts web file=drift.ts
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

```cpp unreal file=Drift.h
UCLASS()
class ADrift : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ACar> Car;
	UPROPERTY() float Points = 0;

	SIMULATE() void Score()
	{
		if (!Car) return;
		const UPurrWheelComponent* Rear = Car->RearLeft;
		if (Rear->IsGrounded() && FMath::Abs(Rear->GetSidewaysSlip()) > 0.3f) Points += Match::DeltaTime();
	}
};
```

## What this machine shows

:::unity
A plain script or a `[View]` method reads the same members, as the frame shows them:
:::

:::web
The page and a `@view` method read the same members, as the frame shows them:
:::

:::godot godot-csharp
Each wheel's node is where the match has the wheel, so what is under it (its model, a skid's particles) needs no code. What
it *says* is Godot's own, which the match doesn't use: keep the value in a field in the tick, and show the field.
:::

:::unreal
What is attached under a wheel moves with it. `Tick`, a widget and a Blueprint's Event Tick read the same members, as the frame
shows them:
:::

```csharp unity
public class Dashboard : MonoBehaviour
{
    public PurrWheelCollider wheel;
    public UnityEngine.UI.Text rpm;
    public AudioSource skid;

    void Update()
    {
        rpm.text = wheel.rpm.ToString("0");
        skid.volume = wheel.GetGroundHit(out var hit) ? Mathf.Abs(hit.sidewaysSlip) : 0;
    }
}
```

```gdscript godot file=dashboard_car.gd
class_name DashboardCar
extends SimulatedVehicleBody3D

@onready var rear: VehicleWheel3D = $RearLeft
@onready var _dial: Label = $Hud/Rpm
var rpm := 0.0


#@simulate
func _measure(_delta: float) -> void:
	rpm = rear.get_rpm()


func _process(_delta: float) -> void:
	_dial.text = "%d" % rpm
```

```csharp godot-csharp file=DashboardCar.cs
public partial class DashboardCar : SimulatedVehicleBody3D
{
    [Export] public VehicleWheel3D Rear;
    [Export] public Label Dial;
    public float Rpm;

    [Simulate] void Measure() => Rpm = Rear.GetRpm();

    [View] void ShowRpm() => Dial.Text = Rpm.ToString("0");
}
```

```ts web file=dashboard.ts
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

```cpp unreal fragment
void UDashboard::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
	Super::NativeTick(Geometry, DeltaSeconds);
	Rpm->SetText(FText::AsNumber(FMath::RoundToInt(Car->RearLeft->GetRPM())));
	Skid->SetVolumeMultiplier(FMath::Abs(Car->RearLeft->GetSidewaysSlip()));
}
```

:::godot
## What is refused

| You wrote | Write instead |
|---|---|
| `wheel.position = ...`, `wheel.rotation_degrees = ...` (PGD0118) | Move the `VehicleWheel3D` in the scene, or set its `wheel_rest_length`, `suspension_travel` or `steering` |
| `$FrontLeft` in `early_spawned` (PGD0118) | `#@on(spawned)`: the whole car is there then, before its first tick |
| `rear.get_rpm()`, `engine_force` in `_process` (PGD0115) | Keep the value in a field in the tick, and read that field |
| `engine_force = ...` in `_process` (PGD0099) | Set it in the tick, or in a [command](commands.md) |
:::

:::godot-csharp
## What is refused

| You wrote | Write instead |
|---|---|
| `wheel.Position = ...`, `wheel.RotationDegrees = ...` (PGC0011) | Move the `VehicleWheel3D` in the scene, or set its `WheelRestLength`, `SuspensionTravel` or `Steering` |
| `Rear.GetRpm()`, `EngineForce` in `_Process` or a `[View]` method (PGC0010) | Keep the value in a field in the tick, and read that field |
| `EngineForce = ...` in `_Process` (PCS0506) | Set it in a `[Simulate]` method, or in a [command](commands.md) |
:::

:::godot godot-csharp
**Engine Force**, **Steering** and **Brake** set on the car itself in the Inspector move none of its wheels, in Godot as in the
match: the build warns of it (PGD0119). Set them in code, or on each `VehicleWheel3D`.

## Where it behaves differently from Godot

- **A parked car sleeps.** It is held where it stops, on a slope too, where Godot's own creeps down. It costs almost
  nothing until something wakes it: an engine, a wheel your code changes, or something that touches it.
- **What your code sets counts in that tick.** Godot's own takes it one step later.
- **A wheel's node stands on the road** by its radius. Godot's own draws it a little way in.
- **A wheel is a ray down to the ground.** Nothing touches it, and no raycast finds it. It meets what the car's Collision
  Mask includes, one your code sets as the match runs too.
- **A car driven the same way ends in nearly the same place as Godot's**: within 10 cm after 20 m of engine, a turn and the
  brakes.
:::

:::web
Plain page code does the same with a car it has: `sim.entities(Car)[0]?.rearLeft.rpm`.

To move something by hand instead of naming a `mesh`, use `worldPose()`:

```ts web fragment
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
| `car.frontLeft.radius = 1` on what `Car.spawn` just gave (PTS0002) | `Car.spawn({ frontLeft: { radius: 1 } })` |

## Good to know

- **A parked car sleeps.** It is held where it stops, on a slope too, and costs almost nothing until something wakes it: a
  motor, a wheel your code changes, or something that touches it.
- **A wheel is a ray down to the ground.** Nothing touches it, and no raycast finds it. Give the car a collider for that.
- **A wheel meets what its body meets**: the body's `layer` and `mask`, changed as the match runs too, unless the wheel has
  its own.
:::

:::unreal
## What is refused

| You wrote | Write instead |
|---|---|
| `FrontLeft->SetDriveTorque(...)` in `Tick` (PUE0006) | Set it in a `SIMULATE` method, or in a [command](commands.md) |
| `FrontLeft->WheelRadius` in simulated code (PUE0006) | `FrontLeft->GetWheelRadius()` |
| `SetThrottleInput`, `SetRelativeLocation` of a wheel (PUE0007) | The message names what to write: `SetDriveTorque`, `SetRestLocation` |
| `SIMULATE` or `ON` in a class of your own derived from the wheel (PUE0003) | Write it in the car's class |

In the Output Log as the level is built: a wheel whose Actor has no Purr Body, one attached under another wheel, and a Purr
Car whose Actor has no Purr Wheel.

## Good to know

- **A parked car sleeps.** It is held where it stops, on a slope too, and costs almost nothing until something wakes it.
- **A wheel is a ray down to the ground.** Nothing touches it, and no trace finds it: the Actor's collision does that. It stands on
  what its **Wheel Trace Collision Responses** block.
- **A wheel's own rotation turns only its mesh.** It rolls along the Actor's X.
:::

:::unity
To move a wheel's model yourself instead of using **Wheel Mesh**, use `GetWorldPose` as in Unity:

```csharp unity
public class HandPlacedWheel : SimulatedIdentity
{
    public PurrWheelCollider wheel;
    public Transform mesh;

    [View]
    void Show()
    {
        wheel.GetWorldPose(out var position, out var rotation);
        mesh.SetPositionAndRotation(position, rotation);
    }
}
```

A plain script can't change a wheel: that would change it on one machine only. The Console says so, with what to write.

## What is refused

| You wrote | Write instead |
|---|---|
| `WheelCollider` in simulated code (PCS0510, PCS0533) | `PurrWheelCollider` |
| `includeLayers`, `layerOverridePriority` (PCS0533) | `excludeLayers`: a wheel stands on every other layer |
| `isTrigger`, `contactOffset`, `ClosestPoint`, `Raycast` of a wheel (PCS0533) | Nothing: a wheel is a ray down to the ground, so nothing touches it and no query finds it |
| `wheelMesh` in simulated code (PCS0533) | Use it in a `[View]` method: it is what this machine shows |

When the game is built, a warning names a wheel with no `PurrRigidbody` above it, a `WheelCollider` of Unity's own left on
a `PurrRigidbody`, and a **Wheel Mesh** that is the wheel's own object or one above it.

## Where it behaves differently from Unity

- **A parked car sleeps.** It is held where it stops, on a slope too, and costs almost nothing until something wakes it: a
  motor, a wheel your code changes, or something that touches it.
- **`hit.force` of a car at rest is its weight**, shared among its wheels. Unity's reads about a quarter less.
- **A car driven the same way ends in nearly the same place as Unity's**: within 3 percent on a course of gas, a turn and the
  brakes.
:::
