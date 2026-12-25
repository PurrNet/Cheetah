using PurrNet.Cheetah;
using UnityEngine;

// A unit that walks left, and loses health as it ages.
public class Enemy : Unit
{
    public float speed = 1f;

    protected override void Update()
    {
        base.Update();
        transform.localPosition += Vector3.left * speed * Match.deltaTime;
        if (age % 30 == 0)
            health -= 1;
    }
}
