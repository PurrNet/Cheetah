using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;

// A game's input manager, and the class Unity generates of its actions
public class Driver : SimulatedIdentity
{
    PlayerControls controls;
    public Vector3 look;
    public int uses;
    public Vector3 aim;

    void Awake()
    {
        controls = new PlayerControls();
        controls.Enable();
    }

    [Simulate]
    void Drive() // expect: PCS0935
    {
        var game = InputManager.Instance.Game;
        Vector2 turn = game.Look.ReadValue<Vector2>();
        turn = Vector2.ClampMagnitude(turn, 10f);
        look += new Vector3(turn.y, turn.x, 0f);
        if (InputManager.Instance.Interact.WasPerformedThisFrame()) uses++;
        if (controls.Game.Jump.WasPerformedThisFrame() || !game.Jump.IsPressed()) uses += 10;
        if (InputManager.Instance.Driving.Throttle.IsInProgress()) uses += 100;
    }

    // Where the pointer is by an action, asked of the camera: one field, worked out on the player's machine
    [Simulate]
    void Aim() // expect: PCS0935
    {
        Ray ray = Camera.main.ScreenPointToRay(InputSystem.actions.FindAction("Point").ReadValue<Vector2>());
        aim = ray.GetPoint(10f);
    }
}
