// A script of the game's own on an effect's prefab: a MonoBehaviour that is no simulated class, plain C# the shown
// line calls.

using UnityEngine;

public class Spark : MonoBehaviour
{
    public int count;

    public void Burst(int shots) => count += shots;
}
