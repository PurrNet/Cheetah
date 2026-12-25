using System;
using UnityEngine;

// Hits harder the faster it goes, never less than one.
public class Damage : MonoBehaviour
{
    public float speed;
    public int dealt;

    void FixedUpdate()
    {
        dealt = Math.Max(1, (int)Math.Round(speed * 2));
    }
}
