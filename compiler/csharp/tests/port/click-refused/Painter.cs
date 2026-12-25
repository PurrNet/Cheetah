using UnityEngine;

// One painter for the whole match: a click paints where the camera stands, for a coin: the camera is no command's to read
public class Painter : MonoBehaviour
{
    public static Painter Current;
    public Camera view;
    public Vector3 painted;
    public int strokes;

    void Awake()
    {
        Current = this;
    }

    void Update()
    {
        if (Input.GetMouseButtonDown(0))
            Paint();
    }

    void Paint()
    {
        strokes++;
        Purse.Coins -= 1;
        painted = view.transform.position;
    }
}
