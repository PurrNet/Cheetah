using UnityEngine;

// What every unit has: health, and an age it counts each frame.
public class Unit : MonoBehaviour
{
    public int health = 10;
    public int age;

    protected virtual void Update()
    {
        age += 1;
    }
}
