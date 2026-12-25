using UnityEngine;

// Lit as it is made and as it is enabled: `Awake` and `OnEnable`, each its own form (`OnEnable`'s of `Enabled`)
public class Lamp : MonoBehaviour
{
    public int lit;

    void Awake()
    {
        lit += 1;
    }

    void OnEnable()
    {
        lit += 10;
    }
}
