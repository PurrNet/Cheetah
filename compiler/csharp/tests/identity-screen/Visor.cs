using PurrNet.Cheetah;
using UnityEngine;

// The camera as tutorials keep it (`Camera cam; void Start() { cam = Camera.main; }`): a camera field the game's code
// gives nothing but `Camera.main` is a name for that camera. What the Visor asks of its fields is what the Turret asks
// of `Camera.main`, and reads the same fields of the player's input.
// The fields keep their cameras for the plain C# side, as any field the simulation doesn't own.
public class Visor : SimulatedIdentity
{
    Camera cam;
    Camera lens;
    public Vector3 aimed;
    public Vector3 point;

    void Start() { cam = Camera.main; }

    // ...or given it only if it has none
    void Awake()
    {
        if (lens == null) lens = Camera.main;
    }

    [Simulate, With<Owner>]
    public void OnTick()
    {
        var ray = cam.ScreenPointToRay(Input.mousePosition); // The Turret's `ray.direction`: one field
        aimed = ray.direction;
        point = this.lens.ScreenToWorldPoint(new Vector3(Input.mousePosition.x, Input.mousePosition.y, 10f)); // The Turret's `target`
    }
}
