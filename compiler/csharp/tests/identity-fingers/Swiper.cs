using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;
using TouchPhase = UnityEngine.InputSystem.TouchPhase;

// The Input System's touch screen: the devices' own, by the same names. Its primary touch is the finger that touched
// while no other was the primary one; `touches[i]` is a finger by its slot.
public class Swiper : SimulatedIdentity
{
    public int connected, pressed, down, up, id, moving, inProgress, slots, active, second;
    public Vector2 swipe, pushed;
    public Vector3 pointed;
    [Local] public Vector2 shown;

    [Simulate, With<Owner>]
    public void OnTick()
    {
        var screen = Touchscreen.current;
        if (screen == null) return;
        connected++;
        var finger = screen.primaryTouch;
        if (finger.press.isPressed) pressed++;
        if (finger.press.wasPressedThisFrame) down++;
        if (finger.press.wasReleasedThisFrame) up++;
        id = finger.touchId.ReadValue();
        if (finger.phase.ReadValue() == TouchPhase.Moved) moving++;
        if (finger.isInProgress) inProgress++;
        swipe += finger.delta.ReadValue();
        pushed += screen.delta.ReadValue();
        slots = screen.touches.Count;
        foreach (var touch in screen.touches)
        {
            if (touch.press.isPressed) active++;
        }
        if (screen.touches[1].press.isPressed) second++;
        // Through the camera: the primary touch's place in the world
        pointed = Camera.main.ScreenToWorldPoint(new Vector3(screen.primaryTouch.position.ReadValue().x, screen.primaryTouch.position.ReadValue().y, 10f));
    }

    // This machine's own: where the primary touch is (a static view, as Painter's)
    [View, Native]
    static void Show(Swiper swiper)
    {
        swiper.shown = Touchscreen.current.primaryTouch.position.ReadValue();
    }
}
