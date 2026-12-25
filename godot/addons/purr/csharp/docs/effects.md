<!-- Written by the framework's docs tool from its shared page effects.md: edit that page and write it again, not this file. -->

# Effects

An explosion, a muzzle flash, a hit's sparks: each is something only this machine shows, so you make it in a View
where its cause is (see [What only this machine shows](views.md)). Each machine makes it once, after the tick has run
there, where the match has your object. The match doesn't keep it: it is no entity, and it isn't rolled back, sent
or checked.

```csharp
public partial class Cannon : SimulatedIdentity
{
    [Export] public PackedScene MuzzleFlash;   // particles and a sound
    public int Ticks;

    [Simulate]
    void Fire()
    {
        Ticks += 1;
        if (Ticks % 30 != 0) return;
        Vector3 at = GlobalPosition;
        View(() =>
        {
            var fx = MuzzleFlash.Instantiate<Node3D>();
            GetTree().CurrentScene.AddChild(fx);
            fx.GlobalPosition = at;
        });
    }
}
```

What a View reads of the match is as it is at the View's line: the object's place is where the match has it, and a
loop's counter is that pass's. A View inside a loop runs once each time the loop passes it.

The class is `partial`, as any simulated class with a View is: the lambda becomes a method of a part of the class
made for you.

## Good to know

- This machine's own scripts (a HUD, a camera, a plain script) make what they like, as always: they aren't part of the
  match.
