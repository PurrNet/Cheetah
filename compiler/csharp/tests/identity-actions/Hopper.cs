// The Input System's actions read in simulated code, in the forms Unity's manual, its samples and games use:
// each read is a field of the object's owner's input, which Unity evaluates on that
// player's machine.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;

// The manual's way: the project's actions, found as the object starts on each machine
public class Hopper : SimulatedIdentity
{
    InputAction move, jump;
    [SerializeField] InputActionReference fire;
    public InputActionProperty zoom;
    public Transform model;
    public float speed = 5f;
    public Vector2 dir;
    public int jumps;
    public float held;

    void Awake()
    {
        move = InputSystem.actions.FindAction("Move");
        jump = InputSystem.actions.FindAction("Jump");
    }

    [Simulate]
    void Steer() // expect: PCS0935
    {
        dir = move.ReadValue<Vector2>() * speed;
        if (jump.WasPressedThisFrame()) jumps++;
        if (jump.IsPressed()) held += Match.deltaTime;
        if (jump.WasReleasedThisFrame()) held = 0f;
        if (fire.action.triggered && jumps > 0) jumps += 100;
        held += zoom.action.ReadValue<float>();
        transform.position += Forward() * Match.deltaTime;
    }

    // A method the tick calls is handed the input too, and a local names what is read, or the action
    Vector3 Forward()
    {
        Vector2 stick = move.ReadValue<Vector2>();
        var sprint = InputSystem.actions["Player/Sprint"];
        float fast = sprint.IsPressed() ? 2f : 1f;
        return new Vector3(stick.x, 0f, stick.y).normalized * fast;
    }

    // Each machine's own, this frame's, as ever
    [View]
    void Lean()
    {
        model.localScale = Vector3.one * (jump.IsPressed() ? 0.9f : 1f);
    }
}
