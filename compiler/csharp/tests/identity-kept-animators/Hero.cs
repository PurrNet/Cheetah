// The root's script drives its model's animator: by a field the Inspector fills, by a search of what is under it, by a
// list, a parameter, a test and `?.`, as Unity's code does.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Hero : SimulatedIdentity
{
    public PurrAnimator model;                  // Set in the Inspector
    public PurrAnimator weapon;                 // ...and by nothing else, so its names are held to that one's controller
    PurrAnimator found;                         // ...or found once
    readonly List<PurrAnimator> crowd = new List<PurrAnimator>();
    public float velocity, frames, speed, before;
    public bool punch, standing, there, onRoot;
    public int count;
    public Vector3 foot, moved, footGoal;

    // The model under its root, as a prefab has it
    [On<Events.EarlySpawned>]
    void Begin()
    {
        if (model == null) return;
        model.transform.SetParent(transform, false);
        if (model.TryGetComponent(out Model its)) its.hero = this;
    }

    [Simulate]
    void Find()
    {
        if (found == null) found = GetComponentInChildren<PurrAnimator>();
        crowd.Clear();
        foreach (var a in GetComponentsInChildren<PurrAnimator>()) crowd.Add(a);
    }

    // The two lines the question was about
    [Simulate, After(nameof(Find))]
    void Drive()
    {
        velocity += 1;
        model.SetFloat("Speed", velocity); // expect: PCS0938
        GetComponentInChildren<PurrAnimator>().SetFloat("Search", new Vector3(3, 0, 4).magnitude); // expect: PCS0938
        model.speed = 1.5f;
        if (punch) model.CrossFade("Stand", 0.1f);
    }

    [Simulate, After(nameof(Drive))]
    void Others()
    {
        foreach (var a in crowd)
            if (a != null) a.SetBool("Block", true);
        if (found != null) found.SetInteger("Combo", 2);
        found?.SetInteger("Chain", 3);
        if (weapon != null) weapon.SetTrigger("Punch");
        if (model.TryGetComponent(out PurrAnimator other)) other.SetFloat("Tried", 2);
        if (TryGetComponent(out PurrAnimator own)) own.SetFloat("Speed", 100); // expect: PCS0901
        Handed(model);
        var above = GetComponentInParent<PurrAnimator>();
        if (above) above.SetTrigger("Punch");
    }

    void Handed(PurrAnimator a) { if (a != null) a.SetFloat("Handed", 4); }

    [Simulate, After(nameof(Drive))]
    void Reach()
    {
        if (model == null) return;
        model.SetIKPosition(AvatarIKGoal.LeftFoot, footGoal);
        model.SetIKPositionWeight(AvatarIKGoal.LeftFoot, 1);
    }

    [Simulate]
    void Watch()
    {
        if (model == null) return;
        var state = model.GetCurrentAnimatorStateInfo(0);
        frames = state.normalizedTime;
        standing = state.IsName("Stand");
        foot = model.GetBoneTransform(HumanBodyBones.LeftFoot).position;
        moved = model.deltaPosition;
        there = found == model;
        onRoot = GetComponent<PurrAnimator>() != null; // expect: PCS0901
        count = FindObjectsByType<PurrAnimator>(FindObjectsSortMode.None).Length + model.layerCount; // expect: PCS0933
        speed = model.GetFloat("Speed");
        before = model.Previous().GetFloat("Speed");
    }
}
