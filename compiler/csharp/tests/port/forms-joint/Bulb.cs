using UnityEngine;

// An expression's body that reads the force: its form's body is a block of the force's line and the expression
public class Bulb : MonoBehaviour
{
    public float held;

    void OnJointBreak(float force) => held = force;
}
