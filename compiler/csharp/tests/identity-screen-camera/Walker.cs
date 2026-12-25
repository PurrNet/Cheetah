using PurrNet.Cheetah;
using UnityEngine;

public partial class Walker : SimulatedIdentity
{
    public Vector3 eye, forward, flat, right, up, turned, back, level, muzzle, kept;
    public float yaw, height, local;
    public bool above;

    Transform cam;

    void Start()
    {
        cam = Camera.main.transform; // As tutorials keep it: a name for the camera's Transform
    }

    [Simulate, With<Owner>]
    public void OnTick()
    {
        // Where it is, and a number of that: sent once
        eye = Camera.main.transform.position;
        height = Camera.main.transform.position.y;
        // How it's turned, every way the code asks: three angles
        forward = Camera.main.transform.forward;
        right = Camera.main.transform.right;
        up = Camera.main.transform.up;
        yaw = Camera.main.transform.eulerAngles.y;
        transform.localRotation = Camera.main.transform.rotation;
        // A vector the code goes on to change is the simulation's
        Vector3 ahead = Camera.main.transform.forward;
        ahead.y = 0f;
        ahead.Normalize();
        flat = ahead;
        // The simulation's own value turned by it, and back
        Vector3 move = new Vector3(1f, 0f, 2f);
        turned = Camera.main.transform.TransformDirection(move);
        back = Camera.main.transform.InverseTransformDirection(turned.x, turned.y, turned.z);
        level = Quaternion.Euler(0f, Camera.main.transform.eulerAngles.y, 0f) * move;
        // Through a local, and the field
        var view = Camera.main;
        Transform its = view.transform;
        muzzle = its.position + its.forward * 2f;
        kept = cam.forward;
        local = cam.localEulerAngles.x;
        // A test of it: a bit
        above = cam.position.y > 1f;
    }
}
