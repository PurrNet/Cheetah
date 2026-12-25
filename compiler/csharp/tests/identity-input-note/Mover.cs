using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Mover : SimulatedIdentity
{
    public float speed = 5f;
    public Vector3 velocity;
    public int jumps;
    public int slot;

    // system (mut Transform transform, mut Mover mover, Time time, Devices devices, with Owner): across threads
    [Simulate, With<Owner>]
    public void OnTick()
    {
        float x = Input.GetAxisRaw("Horizontal");               // UnityEngine.Axes.Horizontal.Raw(devices): the keys and the stick Unity's defaults give it
        float z = Input.GetAxisRaw("Vertical");
        speed = Input.GetKey(KeyCode.LeftShift) ? 8f : 5f;      // devices.keyboard.leftShift.pressed
        velocity = new Vector3(x, 0, z) * speed;
        transform.localPosition += velocity * Match.deltaTime;
        if (Input.GetButtonDown("Jump")) jumps++;               // UnityEngine.Axes.Jump.Down(devices): Space or the pad's north button
        for (int i = 0; i < 9; i++)
            if (Input.GetKeyDown(KeyCode.Alpha1 + i)) slot = i; // UnityInputDigitDown(devices.keyboard, 1 + i)
    }
}
