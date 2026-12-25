using UnityEngine;
using UnityEngine.InputSystem;

// Plain C#, one a machine, as games write one around the class Unity generates of their actions
[DefaultExecutionOrder(-100)]
public class InputManager : MonoBehaviour
{
    public static InputManager Instance { get; private set; }

    public GameControls Controls { get; private set; }

    // Whichever map is on
    public InputAction Interact => Controls.Player.enabled ? Controls.Player.Interact : Controls.Car.Interact;

    void Awake()
    {
        Instance = this;
        Controls = new GameControls();
        Controls.Player.Enable();
    }

    void OnDestroy()
    {
        Controls.Disable();
        Controls.Dispose();
    }
}
