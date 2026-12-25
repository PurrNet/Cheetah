using UnityEngine;

// Steered every frame and driven every physics step: two ticks
public class Car : MonoBehaviour
{
    public float steer;
    public float speed;

    void Update()
    {
        steer += Time.deltaTime;
    }

    void FixedUpdate()
    {
        speed += Time.deltaTime;
    }
}
