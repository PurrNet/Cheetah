<!-- Written by the framework's docs tool from its shared page cars.md: edit that page and write it again, not this file. -->

# Cars and wheels

A car is a body held up by its wheels. Each wheel looks for the ground under it, holds up its share of the car with a
spring, and grips with a tire that a motor turns and a brake stops. The match simulates it, so every player sees the
same car in the same place, rolled back and replayed with everything else.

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

## Driving it

```csharp
public partial class Car : SimulatedVehicleBody3D
{
    [Export] public float Motor = 1500;
    [Export] public float Brakes = 30;

    [Simulate, With<Owner>]
    void Drive()
    {
        EngineForce = Input.GetAxis("move_back", "move_forward") * Motor;
        Steering = Mathf.MoveToward(Steering, Input.GetAxis("move_right", "move_left") * 0.5f, 1.5f * Match.DeltaTime);
        Brake = Input.IsActionPressed("ui_accept") ? Brakes : 0;
    }
}
```

What the car is told goes to every wheel: its engine force to those with Use As Traction, its steering to those with Use As
Steering, its brake to all. A wheel can be told by itself too, and keeps that until the car is told again. Every setting
of a wheel can be read and set in simulated code, by Godot's name for it:

```csharp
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

## What the wheel stands on

`IsInContact()` says whether the wheel is on the ground, `GetContactBody()` on what, and `GetSkidinfo()` how much of its
grip it has: `1` rolling, `0` sliding.

```csharp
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

## What this machine shows

Each wheel's node is where the match has the wheel, so what is under it (its model, a skid's particles) needs no code. What
it *says* is Godot's own, which the match doesn't use: keep the value in a field in the tick, and show the field.

```csharp
public partial class DashboardCar : SimulatedVehicleBody3D
{
    [Export] public VehicleWheel3D Rear;
    [Export] public Label Dial;
    public float Rpm;

    [Simulate] void Measure() => Rpm = Rear.GetRpm();

    [View] void Show() => Dial.Text = Rpm.ToString("0");
}
```

## What is refused

| You wrote | Write instead |
|---|---|
| `wheel.Position = ...`, `wheel.RotationDegrees = ...` (PGC0011) | Move the `VehicleWheel3D` in the scene, or set its `WheelRestLength`, `SuspensionTravel` or `Steering` |
| `Rear.GetRpm()`, `EngineForce` in `_Process` or a `[View]` method (PGC0010) | Keep the value in a field in the tick, and read that field |
| `EngineForce = ...` in `_Process` (PCS0506) | Set it in a `[Simulate]` method, or in a [command](commands.md) |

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
