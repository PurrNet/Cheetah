using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// What is refused of what the simulation's code asks of the player's camera and screen.
// What lowers is in ../identity-screen.
public class Pointed : SimulatedIdentity
{
    public Camera eye;
    Camera spare;
    public Camera guarded;
    Camera lost;
    public Transform rig;
    Transform mixed;
    public Vector3 at;

    // Cameras kept in fields that are no name for `Camera.main` ("Built: a camera kept in a field"): one the code gives
    // another camera, one the Inspector shows that is given `Camera.main` only where it has none, so the Inspector's
    // camera stays where it gave one, and one later given none
    void Start()
    {
        spare = eye;
        if (guarded == null) guarded = Camera.main;
        lost = Camera.main;
        if (rig == null) rig = Camera.main.transform;
        mixed = Camera.main.transform;
    }

    void OnDisable()
    {
        lost = null;
        mixed = transform;
    }

    // A camera held in a field the Inspector gives it, or its Transform, and a camera's Transform asked for what the
    // input doesn't carry, or changed
    [Simulate, With<Owner>]
    void Kept()
    {
        at = eye.ScreenToWorldPoint(Input.mousePosition); // expect: PCS0510
        var ray = eye.ScreenPointToRay(Input.mousePosition);
        at = ray.direction; // expect: PCS0510
        at = spare.ScreenToViewportPoint(Input.mousePosition); // expect: PCS0510
        at = guarded.ScreenToViewportPoint(Input.mousePosition); // expect: PCS0510
        at.x = lost.aspect; // expect: PCS0510
        at = rig.forward; // expect: PCS0510
        at = mixed.position; // expect: PCS0510
        at = Camera.main.transform.TransformPoint(at); // expect: PCS0542
        at.x = Camera.main.transform.childCount; // expect: PCS0542
        Camera.main.transform.position = at; // expect: PCS0548
        Camera.main.fieldOfView = at.x; // expect: PCS0548
        StartCoroutine(Later()); // expect: PCS0915
    }

    // Where no player's input is handed: what goes on over many ticks, what one player asked for
    IEnumerator Later()
    {
        yield return null;
        at = Camera.main.ScreenToWorldPoint(Input.mousePosition); // expect: PCS0510
    }

    [Command]
    void Faced([Sender] PlayerID sender = default)
    {
        at = Camera.main.transform.forward; // expect: PCS0510
    }

    [Command]
    void Clicked([Sender] PlayerID sender = default)
    {
        at = Camera.main.ScreenToWorldPoint(Input.mousePosition); // expect: PCS0510
    }

    // Asked by a [View] method, which is plain C# and reads this machine's own, and by the simulation's code, which
    // reads the owner's from the input
    float Across() => Input.mousePosition.x / UnityEngine.Screen.width;

    [View]
    void Show()
    {
        if (Across() > 0.5f) Debug.Log("right");
    }

    [Simulate, With<Owner>]
    void Steer()
    {
        at.x = Across();
    }
}
