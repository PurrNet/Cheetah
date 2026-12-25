using UnityEngine;

// Warms the room each frame; the camera it holds shows the room.
public class Thermostat : MonoBehaviour
{
    public Camera view;
    public float temperature = 18f;

    void Update()
    {
        temperature += 0.5f * Time.deltaTime;
        view.fieldOfView = 50f + temperature;
    }
}
