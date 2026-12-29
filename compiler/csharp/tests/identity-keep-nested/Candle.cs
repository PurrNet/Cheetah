using UnityEngine;

// Not kept: its own `Awake` is all that Unity runs
public class Candle : Lamp
{
    public Light flame;

    protected override void Awake() => flame = GetComponent<Light>();
}
