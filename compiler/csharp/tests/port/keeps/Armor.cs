using UnityEngine;

[System.Serializable]
public struct Stats
{
    int hp;
    public int armor;
}

// Armor that wears down, and floats up as it does.
public class Armor : MonoBehaviour
{
    public Stats stats;

    void FixedUpdate()
    {
        if (stats.armor > 0)
            stats.armor -= 1;
        transform.position += Vector3.up * 0.1f;
    }
}
