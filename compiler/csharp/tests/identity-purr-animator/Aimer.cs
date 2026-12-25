// IK in the tick: Unity's setters, the match's goals, solved on the pose this tick's code,
// the bones' colliders and the screen read. Places and turns are the world's, as Unity's, put into the animated
// object's space through the entity's matrix in the world; a limb is a humanoid's by AvatarIKGoal or AvatarIKHint, or
// any rig's by its end bone's path, a fact for the bake. SetLookAtWeight with each of its one to five numbers.

using PurrNet.Cheetah;
using UnityEngine;

public class Aimer : SimulatedIdentity
{
    PurrAnimator anim;
    public Vector3 enemy, elbow, ground;
    public Quaternion grip;
    public AvatarIKGoal reach;
    public float weight, look;
    public int part;

    void Awake() => anim = GetComponent<PurrAnimator>();

    [Simulate]
    void Aim()
    {
        anim.SetIKPosition(AvatarIKGoal.RightHand, enemy);
        anim.SetIKPositionWeight(AvatarIKGoal.RightHand, 1);
        anim.SetIKRotation(AvatarIKGoal.RightHand, grip);
        anim.SetIKRotationWeight(reach, weight); // A goal worked out while the game runs
        anim.SetIKHintPosition(AvatarIKHint.RightElbow, elbow);
        anim.SetIKHintPositionWeight(AvatarIKHint.RightElbow, weight);
        anim.SetLookAtPosition(enemy);
        if (part == 1) anim.SetLookAtWeight(look);
        if (part == 2) anim.SetLookAtWeight(look, 0.2f);
        if (part == 3) anim.SetLookAtWeight(look, 0.2f, 0.9f);
        if (part == 4) anim.SetLookAtWeight(look, 0.2f, 0.9f, 0.5f);
        if (part == 5) anim.SetLookAtWeight(look, 0.2f, 0.9f, 0.5f, 0.3f);
        Plant();
    }

    // A generic rig's foot by its path from the object, in a method the tick calls
    void Plant()
    {
        anim.SetIKPosition("Hips/LeftUpperLeg/LeftLowerLeg/LeftFoot", ground);
        anim.SetIKPositionWeight("Hips/LeftUpperLeg/LeftLowerLeg/LeftFoot", 1);
    }
}
