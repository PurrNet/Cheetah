using UnityEngine;

// The coins the match has to spend, one more each second
public class Purse : MonoBehaviour
{
    public static int Coins = 10;
    float saved;

    void Update()
    {
        saved += Time.deltaTime;
        if (saved >= 1f)
        {
            saved -= 1f;
            Coins += 1;
        }
    }
}
