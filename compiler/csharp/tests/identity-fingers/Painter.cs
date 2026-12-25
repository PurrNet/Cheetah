using PurrNet.Cheetah;
using UnityEngine;

// The Input Manager's touches: the nth finger on the screen this tick, the first to touch first; its fingerId is its
// slot, the same while it touches
public class Painter : SimulatedIdentity
{
    public int fingers, supported, first, second, began, ended, moved, held, tapped, strokes, slots, switched;
    public Vector2 dragged;
    public Vector3 aimed;
    public Ray ray;
    [Local] public Vector2 shown;

    [Simulate, With<Owner>]
    public void OnTick()
    {
        fingers = Input.touchCount;
        if (Input.touchSupported) supported = 1;
        if (Input.touchCount > 0)
        {
            // A local that names a finger by a number written in the code
            Touch touch = Input.GetTouch(0);
            first = touch.fingerId;
            if (touch.phase == TouchPhase.Began) began++;
            if (touch.phase == TouchPhase.Ended) ended++;
            if (touch.phase == TouchPhase.Moved)
            {
                moved++;
                dragged += touch.deltaPosition;
            }
            if (touch.phase == TouchPhase.Stationary) held++;
        }
        if (Input.touchCount > 1) second = Input.GetTouch(1).fingerId;
        // ...and by a number the loop counts
        for (int i = 0; i < Input.touchCount; i++)
        {
            var finger = Input.GetTouch(i);
            if (finger.phase == TouchPhase.Began) tapped++;
        }
        foreach (Touch each in Input.touches)
        {
            if (each.phase != TouchPhase.Stationary) strokes++;
        }
        slots = Input.touches.Length;
        switch (Input.touches[0].phase)
        {
            case TouchPhase.Began: switched += 1; break;
            case TouchPhase.Ended: switched += 100; break;
        }
        // Through the camera: a place in the world under the first finger, and the ray through the second
        aimed = Camera.main.ScreenToWorldPoint(new Vector3(Input.GetTouch(0).position.x, Input.GetTouch(0).position.y, 10f));
        Touch other = Input.GetTouch(1);
        ray = Camera.main.ScreenPointToRay(other.position);
    }

    // This machine's own, this frame's: where the first finger is on its screen. A static view, the simulation's local
    // code, which is handed this machine's devices: a class's own [View] is plain C# on its object, which reads Unity's
    // own `Input`
    [View, Native]
    static void Show(Painter painter)
    {
        if (Input.touchCount > 0) painter.shown = Input.GetTouch(0).position;
    }
}
