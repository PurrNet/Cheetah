<!-- Written by the framework's docs tool from its shared page curves.md: edit that page and write it again, not this file. -->

# Curves

How fast a car turns as it goes faster, how a door eases open, how a shot's kick dies away: a shape a designer draws, and code
asks for its height at a time or a speed. Simulated code asks as any other code does, and every machine gets the same number.

```csharp
public class Turbine : SimulatedIdentity
{
    public AnimationCurve powerByHeat = AnimationCurve.EaseInOut(0, 0, 100, 1);
    public AnimationCurve whenOverheated = AnimationCurve.Constant(0, 100, 0.2f);
    public float heat;
    public float power;
    public bool overheated;

    [Simulate]
    void Run()
    {
        heat = Mathf.Min(heat + 10 * Match.deltaTime, 100);
        overheated = heat >= 100;
        power = (overheated ? whenOverheated : powerByHeat).Evaluate(heat);
    }
}
```

The match has the curve as you drew it: its keys with their tangents and weights, and what comes before the first key and after
the last. They're read when purr builds the game.

**A curve is the same the whole match.** A simulated method that adds a key or moves one is refused. For another shape, draw a
second curve and choose between them, as the example does.

- An `AnimationCurve` or a `Gradient` can be in a simulated class, a `[Serializable]` struct, an array or a
  [`ScriptableObject`](scriptable-objects.md).
- Code can make one too: `AnimationCurve.Linear(0, 1, 1, 0.4f)`, `EaseInOut`, `Constant`, or
  `new AnimationCurve(new Keyframe(0, 0), new Keyframe(1, 1))`.
