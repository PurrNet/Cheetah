using UnityEngine;

// Hung by a joint that breaks: Unity hands OnJointBreak the force the joint held, which the lamp keeps. Its form takes
// the physics' JointBroke, and the force is its first line
public class Lamp : MonoBehaviour
{
    public int broken;
    public float force;

    void OnJointBreak(float breakForce)
    {
        broken += 1;
        force = breakForce;
    }
}
