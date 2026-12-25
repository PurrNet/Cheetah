using UnityEngine;

// Takes nothing: its form is the name and the event alone
public class Sign : MonoBehaviour
{
    public bool fallen;

    void OnJointBreak() => fallen = true;
}
