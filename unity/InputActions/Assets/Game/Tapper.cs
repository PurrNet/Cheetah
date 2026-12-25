using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;

// A player's object: what it reads of the actions, and what its callbacks hear, each counted
public class Tapper : SimulatedIdentity
{
    InputAction jump, move, fire;
    public int ticks, pressed, released, held, jumped, played;
    public int keyed, clicked, shot; // Of the devices themselves
    public int fireStarted, firePerformed, fireCanceled, fireRead, interacted, heard;
    public Vector2 dir, look, steer;
    public float walked;

    void Awake()
    {
        var player = InputManager.Instance.Controls.Player;
        jump = player.Jump;
        move = player.Move;
        fire = player.Fire;
    }

    [On<Events.Spawned>]
    void Listen()
    {
        jump.performed += OnJump;
        move.performed += OnMove;
        move.canceled += OnMove;
        fire.started += _ => fireStarted++;
        fire.performed += _ => firePerformed++;
        fire.canceled += _ => fireCanceled++;
        InputManager.Instance.Interact.performed += OnInteract;
        InputManager.Instance.Interact.performed += OnFirstInteract;
    }

    void OnJump(InputAction.CallbackContext context) => jumped++;
    void OnMove(InputAction.CallbackContext context) => dir = context.ReadValue<Vector2>();
    void OnInteract(InputAction.CallbackContext context) => interacted++;

    void OnFirstInteract(InputAction.CallbackContext context)
    {
        heard++;
        InputManager.Instance.Interact.performed -= OnFirstInteract;
    }

    [Simulate, With<Owner>]
    void OnTick()
    {
        ticks++;
        if (Keyboard.current.tKey.wasPressedThisFrame) keyed++;
        if (Mouse.current.rightButton.wasPressedThisFrame) clicked++;
        if (Gamepad.current.buttonWest.wasPressedThisFrame) shot++;
        if (jump.WasPressedThisFrame()) pressed++;
        if (jump.WasReleasedThisFrame()) released++;
        if (jump.IsPressed()) held++;
        if (InputManager.Instance.Controls.Player.Fire.WasPerformedThisFrame()) fireRead++;
        look += InputManager.Instance.Controls.Player.Look.ReadValue<Vector2>();
        steer = move.ReadValue<Vector2>();

        walked += steer.y * Match.deltaTime;
        if (Match.timeScale == 0f) return; // The match is paused
        if (jump.WasPressedThisFrame()) played++;
    }
}
