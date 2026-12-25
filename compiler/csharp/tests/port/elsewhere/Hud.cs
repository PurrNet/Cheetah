using UnityEngine;

// Not chosen, and left as it is: a button's method that clears the score. Once the score is simulated, its write is
// refused here, which the port caused, so the port says it.
public class Hud : MonoBehaviour
{
    public Score score;

    public void Clear()
    {
        score.points = 0;
    }
}
