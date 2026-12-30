using PurrNet.Cheetah;
using UnityEngine;

public class Feather : Leaf
{
    protected override void Fall()
    {
        transform.position += Vector3.down * 0.25f;
        fallen = -transform.position.y;
    }
}
