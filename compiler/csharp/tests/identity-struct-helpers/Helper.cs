using PurrNet.Cheetah;
using UnityEngine;

public static class Helper
{
    public static bool Raycast(Vector3 p) => Physics.Raycast(p, Vector3.down, 1f);

    public static bool Far(Vector3 p) => p.Down(100f);

    public static bool Down(this Vector3 p, float reach) => Physics.Raycast(p, Vector3.down, reach);

    public static float Scaled(float speed) => speed * Match.deltaTime;

    public static int Count()
    {
        Walker.Asked++;
        return Object.FindObjectsByType<Walker>(FindObjectsSortMode.None).Length;
    }

    public static bool Ask(ILook look) => look.Look();
}
