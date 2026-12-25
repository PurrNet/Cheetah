using UnityEngine;

// Walks to the right at its speed.
public class Mover : MonoBehaviour
{
    public float speed = 3f;
    public int steps;

    void Update()
    {
        steps += 1;
        transform.localPosition += Vector3.right * speed * Time.deltaTime;
    }
}
