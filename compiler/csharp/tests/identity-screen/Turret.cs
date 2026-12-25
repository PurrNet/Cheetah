using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;
using Mouse = UnityEngine.InputSystem.Mouse;
using Pointer = UnityEngine.InputSystem.Pointer;

// A player's turret, which turns toward where its owner points: `Camera.main` is the camera of the player who owns
// the turret, on that player's machine.
public class Turret : SimulatedIdentity
{
    public Vector3 facing;
    public Vector3 target;
    public Vector3 seen;
    public float across;
    public float high;
    public int above;

    [Simulate, With<Owner>]
    public void OnTick()
    {
        // The ray through the pointer, named by a local: what is read of it is a field
        Ray ray = Camera.main.ScreenPointToRay(Input.mousePosition);
        facing = ray.direction;
        transform.rotation = Quaternion.LookRotation(ray.direction); // The same as `facing`'s: one field
        // A place in the world ten units in front of the camera
        target = Camera.main.ScreenToWorldPoint(new Vector3(Input.mousePosition.x, Input.mousePosition.y, 10f));
        // A test of one: a bit
        if (Camera.main.ScreenToWorldPoint(new Vector3(Input.mousePosition.x, Input.mousePosition.y, 10f)).y > 0f) above++;
        // A fraction of the owner's screen, which may be kept
        across = Input.mousePosition.x / Screen.width;
        // The Input System's mouse, through the camera, named by locals
        var mouse = Mouse.current;
        var view = Camera.main;
        seen = view.ScreenToViewportPoint(mouse.position.ReadValue());
        Lift();
    }

    // A method it calls asks too: it is handed the input
    void Lift()
    {
        high = Camera.main.ScreenPointToRay(Pointer.current.position.ReadValue()).origin.y;
    }
}
