<!-- Written by the framework's docs tool from its shared page active.md: edit that page and write it again, not this file. -->

# Turning objects off

Set a node's `process_mode` (`ProcessMode` in C#) in your simulated code, as you would in Godot. The node goes off on every machine: it stays,
with every value it has, and its simulated code doesn't run until it is on again. The mode is the match's: it is rolled
back and replayed with the match, like any field.

```csharp
public partial class Lamp : SimulatedIdentity
{
    [Export] public Lamp Partner;
    public int Ticks;

    [Simulate]
    void Step()
    {
        Ticks++;
        if (Ticks == 30)
            ProcessMode = ProcessModeEnum.Disabled;             // this node
        if (Ticks == 60 && !Partner.CanProcess())
            Partner.ProcessMode = ProcessModeEnum.Inherit;      // another, on again
    }
}
```

`set_deferred("process_mode", ...)` does the same. A node that turned itself off can't turn itself on: its ticks don't
run. Have another node do it.

While a node is off:

- its ticks don't run, and neither do those of the nodes under it. One under it set to Always keeps running,
  as in Godot;
- its events and commands still arrive, other nodes can still call its functions and read its fields, and
  `Simulated.find_all` (`FindAll` in C#) still finds it;
- it is still drawn, as in Godot. To hide it, set `visible` in a [view](views.md).

**It takes effect at the end of the tick.** `process_mode` reads as what you set at once, while `can_process()`
(`CanProcess()` in C#) changes in the next tick.

If only this machine should see something go, use `visible` in a view and leave `process_mode` alone. Setting
`process_mode` in a view or in plain code turns the node off on that machine only.

## Physics

A body that is off, or under a node that is off, leaves the physics: nothing touches it and it doesn't fall. On again, it
is where it was. A 3D body goes on at the speed it had, and a 2D body starts still, unless your code pushes it or sets its
velocity in the tick that turns it on. To keep a body solid while its node is off, set its **Disable Mode** in the Inspector
to anything but Remove.

A `RayCast3D` or `RayCast2D` that is off stops looking and keeps what it last met.

## Nodes saved off

A node you save with **Process > Mode** on Disabled starts off, and so does everything under it, until your code turns it
on. That works for a scene's root too.

## A pool

Turn a node off before you add it, and it never runs a tick:

```csharp
public partial class Shot : SimulatedIdentity
{
    public int Ticks;

    [Simulate]
    void Step()
    {
        Ticks++;
        if (Ticks == 60)
        {
            Ticks = 0;
            ProcessMode = ProcessModeEnum.Disabled;   // back in the pool
        }
    }
}
```

The shooter fills the pool in its first ten ticks, then turns on one that is off every 20 ticks:

```csharp
public partial class Shooter : SimulatedIdentity
{
    [Export] public PackedScene Shot;
    public int Ticks;

    [Simulate]
    void Step()
    {
        Ticks++;
        if (Ticks <= 10)
        {
            var made = Shot.Instantiate<Shot>();
            made.ProcessMode = ProcessModeEnum.Disabled;
            GetParent().AddChild(made);
        }
        else if (Ticks % 20 == 0)
        {
            foreach (var one in Match.FindAll<Shot>())
            {
                if (one.ProcessMode == ProcessModeEnum.Disabled)
                {
                    one.ProcessMode = ProcessModeEnum.Inherit;
                    break;
                }
            }
        }
    }
}
```

## What isn't carried

- `PROCESS_MODE_WHEN_PAUSED` is refused (PGD0131; PGC0014 in C#): pausing the tree doesn't pause the match.
- A `SimulatedComponent` has no `process_mode` of its own: set it on the node it is under (PGD0131; PGC0014 in C#).
- A physics body your code adds under a node that is off isn't turned off with it. Set the body's own `process_mode`.
