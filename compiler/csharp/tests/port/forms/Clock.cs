using UnityEngine;

// Counts the ticks, and stops as it goes: both are written in the simulation's own form, as nothing in the game turns
// an object off
public class Clock : MonoBehaviour
{
    public int ticks;

    void Update()
    {
        ticks += 1;
    }

    void OnDestroy()
    {
        ticks = -1;
    }
}
