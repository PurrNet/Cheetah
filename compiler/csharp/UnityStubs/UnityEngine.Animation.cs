// Stand-ins for Unity's animation types that PurrAnimator's members take and give (Runtime/Api/PurrAnimator.cs): a
// controller, an avatar, the infos a state and a transition are read as, and HumanBodyBones, AvatarIKGoal and
// AvatarIKHint by Unity's numbers. The
// infos are laid out as Unity's are (UnityCsReference, Animator.bindings.cs), field for field, so PurrAnimator fills
// them the same way here and in Unity.

using System.Runtime.InteropServices;

namespace UnityEngine
{
    public class RuntimeAnimatorController : Object { }

    public class AnimatorOverrideController : RuntimeAnimatorController
    {
        public RuntimeAnimatorController runtimeAnimatorController { get; set; }
    }

    public class Avatar : Object
    {
        public bool isHuman => false;
        public bool isValid => true;
        public HumanDescription humanDescription => default;
    }

    // An avatar's human map: each of Unity's human bones (HumanTrait.BoneName) by the model's bone's name
    public struct HumanBone
    {
        public string humanName;
        public string boneName;
    }

    public struct HumanDescription
    {
        public HumanBone[] human;
    }

    public static class HumanTrait
    {
        public static string[] BoneName => System.Array.Empty<string>();
        public static int BoneCount => 0;
    }

    public class Motion : Object { }

    public class AnimationClip : Motion
    {
        public float length => 0;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct AnimatorStateInfo
    {
        int m_Name, m_Path, m_FullPath;
        float m_NormalizedTime, m_Length, m_Speed, m_SpeedMultiplier;
        int m_Tag, m_Loop;

        public bool IsName(string name)
        {
            var hash = Animator.StringToHash(name);
            return hash == m_FullPath || hash == m_Name || hash == m_Path;
        }

        public int fullPathHash => m_FullPath;
        public int nameHash => m_Path;
        public int shortNameHash => m_Name;
        public float normalizedTime => m_NormalizedTime;
        public float length => m_Length;
        public float speed => m_Speed;
        public float speedMultiplier => m_SpeedMultiplier;
        public int tagHash => m_Tag;
        public bool IsTag(string tag) => Animator.StringToHash(tag) == m_Tag;
        public bool loop => m_Loop != 0;
    }

    public enum DurationUnit { Fixed, Normalized }

    [StructLayout(LayoutKind.Sequential)]
    public struct AnimatorTransitionInfo
    {
        int m_FullPath, m_UserName, m_Name;
        bool m_HasFixedDuration;
        float m_Duration, m_NormalizedTime;
        bool m_AnyState;
        int m_TransitionType;

        public bool IsName(string name) => Animator.StringToHash(name) == m_Name || Animator.StringToHash(name) == m_FullPath;
        public bool IsUserName(string name) => Animator.StringToHash(name) == m_UserName;
        public int fullPathHash => m_FullPath;
        public int nameHash => m_Name;
        public int userNameHash => m_UserName;
        public DurationUnit durationUnit => m_HasFixedDuration ? DurationUnit.Fixed : DurationUnit.Normalized;
        public float duration => m_Duration;
        public float normalizedTime => m_NormalizedTime;
        public bool anyState => m_AnyState;
    }

    public enum HumanBodyBones
    {
        Hips, LeftUpperLeg, RightUpperLeg, LeftLowerLeg, RightLowerLeg, LeftFoot, RightFoot, Spine, Chest, Neck, Head,
        LeftShoulder, RightShoulder, LeftUpperArm, RightUpperArm, LeftLowerArm, RightLowerArm, LeftHand, RightHand,
        LeftToes, RightToes, LeftEye, RightEye, Jaw,
        LeftThumbProximal, LeftThumbIntermediate, LeftThumbDistal, LeftIndexProximal, LeftIndexIntermediate,
        LeftIndexDistal, LeftMiddleProximal, LeftMiddleIntermediate, LeftMiddleDistal, LeftRingProximal,
        LeftRingIntermediate, LeftRingDistal, LeftLittleProximal, LeftLittleIntermediate, LeftLittleDistal,
        RightThumbProximal, RightThumbIntermediate, RightThumbDistal, RightIndexProximal, RightIndexIntermediate,
        RightIndexDistal, RightMiddleProximal, RightMiddleIntermediate, RightMiddleDistal, RightRingProximal,
        RightRingIntermediate, RightRingDistal, RightLittleProximal, RightLittleIntermediate, RightLittleDistal,
        UpperChest, LastBone
    }

    // A humanoid's limb by its end, and the middle of one, as IK names them, by Unity's numbers
    public enum AvatarIKGoal { LeftFoot, RightFoot, LeftHand, RightHand }

    public enum AvatarIKHint { LeftKnee, RightKnee, LeftElbow, RightElbow }

    // A script on a state of Unity's controller, called by Unity's Animator (the lowering refuses one that reaches the
    // match's animator: Lowerer.Unity.Animator.cs)
    public abstract class StateMachineBehaviour : ScriptableObject
    {
        public virtual void OnStateEnter(Animator animator, AnimatorStateInfo stateInfo, int layerIndex) { }
        public virtual void OnStateUpdate(Animator animator, AnimatorStateInfo stateInfo, int layerIndex) { }
        public virtual void OnStateExit(Animator animator, AnimatorStateInfo stateInfo, int layerIndex) { }
    }

    public enum AnimatorCullingMode { AlwaysAnimate, CullUpdateTransforms, CullCompletely }
    public enum AnimatorUpdateMode { Normal, AnimatePhysics, UnscaledTime, Fixed = AnimatePhysics }
}
