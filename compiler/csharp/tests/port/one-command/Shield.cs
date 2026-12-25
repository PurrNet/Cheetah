using UnityEngine;

public class Shield : MonoBehaviour
{
    public Fighter owner;

    // A button's: raises its owner's guard
    public void Raise()
    {
        owner.Guard(5);
    }
}
