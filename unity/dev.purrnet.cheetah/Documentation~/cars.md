<!-- Written by the framework's docs tool from its shared page cars.md: edit that page and write it again, not this file. -->

# Cars and wheels

A car is a body held up by its wheels. Each wheel looks for the ground under it, holds up its share of the car with a
spring, and grips with a tire that a motor turns and a brake stops. The match simulates it, so every player sees the
same car in the same place, rolled back and replayed with everything else.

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

## Driving it

```csharp
public class Car : SimulatedIdentity
{
    public PurrWheelCollider frontLeft, frontRight, rearLeft, rearRight;
    public float motor = 1500, brakes = 3000, steering = 30;
    float turn;

    [Simulate, With<Owner>]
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

Every setting of a wheel can be read and set in simulated code: `radius`, `suspensionDistance`, `suspensionSpring`, the
two friction curves, `enabled` and the rest.

As in Unity, a curve or a spring is read, changed and set again:

```csharp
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

## What the wheel stands on

`GetGroundHit` says what is under the wheel, how hard it presses and how much the tire slips.

```csharp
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

## What this machine shows

A plain script or a `[View]` method reads the same members, as the frame shows them:

```csharp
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

To move a wheel's model yourself instead of using **Wheel Mesh**, use `GetWorldPose` as in Unity:

```csharp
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
