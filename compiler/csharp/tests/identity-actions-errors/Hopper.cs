// What an action can't be in simulated code: each says what to write instead

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;

public class Hopper : SimulatedIdentity
{
    InputAction move, jump;
    public string named = "Jump";
    public int jumps;
    public float speed;
    public bool on;
    public Hopper other;

    void Awake()
    {
        move = InputSystem.actions.FindAction("Move");
        jump = InputSystem.actions.FindAction("Jump");
    }

    // Which action is the caller's to say
    bool Asked(InputAction action) => action.IsPressed();

    [Simulate]
    void Read()
    {
        if (InputSystem.actions.FindAction(named).IsPressed()) jumps++; // a name kept in a field // expect: PCS0542
        on = jump.ReadValue<bool>(); // expect: PCS0542
        speed = other.jump.ReadValue<float>(); // expect: PCS0108
        speed = move.ReadValue<Quaternion>().x; // expect: PCS0542
        if (Asked(jump)) jumps++; // expect: PCS0542
        speed = move.name.Length; // expect: PCS0542
        jump.Enable(); // expect: PCS0548
    }

    [Command]
    void Leap([Sender] PlayerID sender = default)
    {
        if (jump.IsPressed()) jumps++; // expect: PCS0510
    }

    [On<Events.Spawned>]
    void Listen()
    {
        int extra = 2;
        jump.performed += c => jumps += extra; // expect: PCS0510
        jump.performed += c => speed = (float)c.time; // expect: PCS0510
        jump.performed += c => on = c.control != null; // expect: PCS0510
        jump.performed += c => on = c.phase == InputActionPhase.Performed; // expect: PCS0510
        other.jump.performed += OnJump; // expect: PCS0510
        jump.performed += other.OnJump; // expect: PCS0510
        jump.performed += OnBool; // expect: PCS0510
    }

    // The same handlers subscribed in plain C#: this machine's
    void OnEnable() => jump.canceled += OnLeft;
    void OnLeft(InputAction.CallbackContext context) => on = false; // expect: PCS0506

    public void OnJump(InputAction.CallbackContext context) => jumps++;
    void OnBool(InputAction.CallbackContext context) => on = context.ReadValue<bool>();
}
