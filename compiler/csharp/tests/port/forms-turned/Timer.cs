using UnityEngine;

// Counts the ticks, and stops as it goes. The game turns objects off (Coin), and a Timer may share one: its `OnDestroy`
// runs only for an object that has been on, and so does its form
public class Timer : MonoBehaviour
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
