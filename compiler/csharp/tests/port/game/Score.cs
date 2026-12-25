using UnityEngine;

// The points, and what the shop's button spends them on.
public class Score : MonoBehaviour
{
    public int points;
    public int bought;

    public void Add(int amount)
    {
        points += amount;
    }

    // The shop's button calls this
    public void Buy()
    {
        if (points >= 3)
        {
            points -= 3;
            bought += 1;
        }
    }
}
