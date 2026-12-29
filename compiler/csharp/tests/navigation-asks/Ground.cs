using UnityEngine;
using PurrNet.Cheetah;

public static class Ground
{
    public static bool Under(Vector3 at) => Navigation.Nearest(at, out _);
}
