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

```gdscript
class_name Car
extends SimulatedVehicleBody3D

@export var motor := 1500.0
@export var brakes := 30.0


func _ready() -> void:
	Simulated.on(tick, _drive)


func _drive(delta: float) -> void:
	engine_force = Input.get_axis("move_back", "move_forward") * motor
	steering = move_toward(steering, Input.get_axis("move_right", "move_left") * 0.5, 1.5 * delta)
	brake = brakes if Input.is_action_pressed("ui_accept") else 0.0
```

What the car is told goes to every wheel: its engine force to those with Use As Traction, its steering to those with Use As
Steering, its brake to all. A wheel can be told by itself too, and keeps that until the car is told again. Every setting
of a wheel can be read and set in simulated code, by Godot's name for it:

```gdscript
class_name IcyCar
extends SimulatedVehicleBody3D

@onready var wheels: Array[VehicleWheel3D] = [$FrontLeft, $FrontRight, $RearLeft, $RearRight]


func _ready() -> void:
	Simulated.on(spawned, _on_ice)


func _on_ice() -> void:
	for wheel in wheels:
		wheel.wheel_friction_slip = 1.0
```

## What the wheel stands on

`is_in_contact()` says whether the wheel is on the ground, `get_contact_body()` on what, and `get_skidinfo()` how much of its
grip it has: `1` rolling, `0` sliding.

```gdscript
class_name DriftCar
extends SimulatedVehicleBody3D

@onready var rear: VehicleWheel3D = $RearLeft
var points := 0.0


func _ready() -> void:
	Simulated.on(tick, _score)


func _score(delta: float) -> void:
	if rear.is_in_contact() and rear.get_skidinfo() < 0.7:
		points += delta
```

## What this machine shows

Each wheel's node is where the match has the wheel, so what is under it (its model, a skid's particles) needs no code. What
it *says* is Godot's own, which the match doesn't use: keep the value in a field in the tick, and show the field.

```gdscript
class_name DashboardCar
extends SimulatedVehicleBody3D

@onready var rear: VehicleWheel3D = $RearLeft
@onready var _dial: Label = $Hud/Rpm
var rpm := 0.0


func _ready() -> void:
	Simulated.on(tick, _measure)


func _measure(_delta: float) -> void:
	rpm = rear.get_rpm()


func _process(_delta: float) -> void:
	_dial.text = "%d" % rpm
```

## What is refused

| You wrote | Write instead |
|---|---|
| `wheel.position = ...`, `wheel.rotation_degrees = ...` (PGD0118) | Move the `VehicleWheel3D` in the scene, or set its `wheel_rest_length`, `suspension_travel` or `steering` |
| `$FrontLeft` in `early_spawned` (PGD0118) | `Simulated.on(spawned, ...)`: the whole car is there then, before its first tick |
| `rear.get_rpm()`, `engine_force` in `_process` (PGD0115) | Keep the value in a field in the tick, and read that field |
| `engine_force = ...` in `_process` (PGD0099) | Set it in the tick, or in a [command](commands.md) |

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
