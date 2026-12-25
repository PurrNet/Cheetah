using UnityEngine;

// A torch that grows hotter, and whose flame shows its heat.
public class Torch : MonoBehaviour
{
    public int heat;
    public Animator flame;

    void Update()
    {
        heat += 1;
        flame.SetInteger("Heat", heat);
    }
}
