using UnityEngine;

// What a gun reads of its asset
public class Weapon : ScriptableObject
{
    public float speed = 10, cooldown = 0.2f;
    public int damage = 2;
    public string label = "gun";
    public float[] spread = { 0, 10, -10 };
}
