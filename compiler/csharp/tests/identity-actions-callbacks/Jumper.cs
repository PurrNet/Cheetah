// The Input System's callbacks subscribed in simulated code: the subscription is the
// match's, and the handler runs in the tick after its action performed, was started or was canceled, for the object's
// owner's input.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;

public class Jumper : SimulatedIdentity
{
    InputAction move, jump;
    public InputActionReference fire;
    public Vector2 dir;
    public int jumps, shots, starts;
    public float charge;
    public bool aiming;

    // This machine's: where the actions are
    void Awake()
    {
        move = InputSystem.actions.FindAction("Move");
        jump = InputSystem.actions.FindAction("Jump");
    }

    [On<Events.Spawned>]
    void Listen()
    {
        jump.performed += OnJump; // expect: PCS0935
        move.performed += OnMove;
        move.canceled += OnMove;
        fire.action.started += _ => starts++;
        fire.action.performed += ctx => { shots++; charge = ctx.ReadValue<float>(); };
        var aim = InputSystem.actions.FindAction("Player/Aim");
        aim.started += ctx => aiming = true;
        aim.canceled += ctx => aiming = false;
    }

    void OnJump(InputAction.CallbackContext context)
    {
        jumps++;
        if (jumps == 3) jump.performed -= OnJump;
    }

    // One handler for both, as many games write it
    void OnMove(InputAction.CallbackContext context)
    {
        dir = context.canceled ? Vector2.zero : Read(context);
    }

    Vector2 Read(InputAction.CallbackContext context) => context.ReadValue<Vector2>();

    [Simulate]
    void Walk() // expect: PCS0935
    {
        transform.position += new Vector3(dir.x, 0f, dir.y) * Match.deltaTime;
        if (jump.IsPressed()) charge += Match.deltaTime;
    }

    // This machine's own subscriptions stay Unity's
    void OnEnable() => jump.performed += Click;
    void OnDisable() => jump.performed -= Click;
    void Click(InputAction.CallbackContext context) => Debug.Log("click");
}
