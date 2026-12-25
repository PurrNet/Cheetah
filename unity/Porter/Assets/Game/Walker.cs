using UnityEngine;

// A MonoBehaviour as a tutorial writes it, before it is made simulated: it walks to the right at the speed the
// Inspector gives it and counts its steps from the number the Inspector starts it at. The porter's test
// (unity/tests/run.mjs --project unity/Porter) makes it simulated through the package's "Make Simulated" function
// before the game is built, and then plays it: the prefab's values (2.5 and 7) and the scene's override of one of them
// (4) are the simulation's.
public class Walker : MonoBehaviour
{
    public float speed = 1f;
    public int steps;

    void Update()
    {
        steps += 1;
        transform.localPosition += Vector3.right * speed * Time.deltaTime;
    }
}
