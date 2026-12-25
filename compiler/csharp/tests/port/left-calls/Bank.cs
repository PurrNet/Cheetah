using UnityEngine;

// The money, which grows each frame.
public class Bank : MonoBehaviour
{
    public static int Money = 100;

    void Update()
    {
        Money += 1;
    }
}
