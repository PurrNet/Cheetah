---
title: Curves
features: [scene-authoring]
engines: [unity, unreal]
---

How fast a car turns as it goes faster, how a door eases open, how a shot's kick dies away: a shape a designer draws, and code
asks for its height at a time or a speed. Simulated code asks as any other code does, and every machine gets the same number.

```csharp unity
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

```cpp unreal file=Turbine.h
#pragma once

#include "Curves/CurveFloat.h"
#include "Simulated.h"
#include "Turbine.generated.h"

UCLASS()
class ATurbine : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) FRuntimeFloatCurve PowerByHeat;          // Drawn here, or an asset
	UPROPERTY(EditAnywhere) TObjectPtr<UCurveFloat> WhenOverheated;  // An asset
	UPROPERTY() float Heat = 0;
	UPROPERTY() float Power = 0;

	SIMULATE() void Run()
	{
		Heat = FMath::Min(Heat + 10 * Match::DeltaTime(), 100.0f);
		if (Heat >= 100 && WhenOverheated) Power = WhenOverheated->GetFloatValue(Heat);
		else Power = PowerByHeat.GetRichCurveConst()->Eval(Heat);
	}
};
```

The match has the curve as you drew it: its keys with their tangents and weights, and what comes before the first key and after
the last. They're read when purr builds the game.

**A curve is the same the whole match.** A simulated method that adds a key or moves one is refused. For another shape, draw a
second curve and choose between them, as the example does.

:::unity
- An `AnimationCurve` or a `Gradient` can be in a simulated class, a `[Serializable]` struct, an array or a
  [`ScriptableObject`](scriptable-objects.md).
- Code can make one too: `AnimationCurve.Linear(0, 1, 1, 0.4f)`, `EaseInOut`, `Constant`, or
  `new AnimationCurve(new Keyframe(0, 0), new Keyframe(1, 1))`.
:::

:::unreal
- `UCurveFloat`, `UCurveVector` and `UCurveLinearColor` assets, `FRuntimeFloatCurve`, `FRuntimeVectorCurve`,
  `FRuntimeCurveLinearColor` and `FRichCurve` can be in a simulated Actor or component, a `USTRUCT`, a `TArray` or a [data asset](scriptable-objects.md).
- Which curve a field holds is the match's: set it, keep it, or send it in a [command](commands.md).
- In a Blueprint's simulated graph, use **Get Float Value**, **Get Vector Value**, **Get Linear Color Value**,
  **Get Time Range** and **Get Curve Value**.
- For a curve that plays by itself, use a [Timeline](coroutines.md#timelines).
:::
