// IK in the tick, run (compiler/tests/e2e/identity_purr_animator_ik_test.c, which puts it on a humanoid turned a
// quarter about y and twice the size): goals in the world, as Unity's, reached in the world as GetBoneTransform reads
// it, in the same tick. A left foot by its AvatarIKGoal, a left hand by its bone's path, a right hand turned. The
// package's namespace and UnityEngine's are both in hand, and AvatarIKGoal is Unity's alone. Reach, ordered after
// Count, is still before the animator's step: the foot's weight it gives from the second tick is that tick's.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Animator;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "PurrAnimator IK", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }

// The test's Purr gives it the humanoid, its place and its goals (identity_purr_animator_ik.purr)
public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Spawn(new Reacher(), new Animated(), new PurrNet.Cheetah.Builtins.Transform());
}

public class Reacher : SimulatedIdentity
{
    PurrAnimator anim;
    public Vector3 footGoal, handGoal, foot, hand;
    public Quaternion grip, turned;
    public int ticks;

    void Awake() => anim = GetComponent<PurrAnimator>();

    [Simulate] void Count() => ticks += 1;

    [Simulate, After(nameof(Count))]
    void Reach()
    {
        anim.SetIKPosition(AvatarIKGoal.LeftFoot, footGoal);
        anim.SetIKPositionWeight(AvatarIKGoal.LeftFoot, ticks >= 2 ? 1 : 0);
        anim.SetIKPosition("Hips/Spine/Chest/LeftUpperArm/LeftLowerArm/LeftHand", handGoal);
        anim.SetIKPositionWeight("Hips/Spine/Chest/LeftUpperArm/LeftLowerArm/LeftHand", 1);
        anim.SetIKRotation(AvatarIKGoal.RightHand, grip);
        anim.SetIKRotationWeight(AvatarIKGoal.RightHand, 1);
    }

    [Simulate]
    void Read()
    {
        foot = anim.GetBoneTransform(HumanBodyBones.LeftFoot).position;
        hand = anim.GetBoneTransform(HumanBodyBones.LeftHand).position;
        turned = anim.GetBoneTransform(HumanBodyBones.RightHand).rotation;
    }
}
