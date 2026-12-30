using UnityEngine;

public static class Checks
{
    public static bool Boss(GameObject of) => of.tag == "Boss";

    public static int Layer(Transform of) => of.gameObject.layer;

    public static void Promote(GameObject of) => of.tag = "Boss";
}
