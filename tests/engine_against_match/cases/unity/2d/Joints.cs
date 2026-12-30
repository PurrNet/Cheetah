// 2D joints: each kind, its limits, springs and motors, and how it breaks
using System;
using EngineAgainstMatch;
using UnityEngine;

public class Joints2D : Cases2D
{
    // A plank 2 m long with a joint at its left end, at (0, 5)
    void Hinged(string name, string says, Action<HingeJoint2D> set, float falls = 1, float seconds = 2)
    {
        Scenario("joints/hinge_" + name, seconds, says, Place(0.2f, 3), Turn(9, 3));
        var plank = Body(Box("Plank", V(1, 5), P(2, 0.2f)), 1, falls);
        var hinge = plank.AddComponent<HingeJoint2D>();
        hinge.anchor = P(-1, 0);
        set(hinge);
        Watch(plank, "place turn");
    }

    // A box on a joint of T to the world
    void Held<T>(string name, string says, Action<T> set, Vector2 hit, float seconds = 2, float falls = 0, params Allowed[] allow) where T : AnchoredJoint2D
    {
        Scenario("joints/" + name, seconds, says, allow.Length > 0 ? allow : new[] { Place(0.15f, 3), Turn(8, 3) });
        var box = Body(Box("Box", V(0, 5), Vector2.one), 1, falls);
        set(box.AddComponent<T>());
        Watch(hit == Vector2.zero ? box : Script(box, "RelativePusher2D", "hit", hit, "at", P(0.2f, 5.3f)), "place turn");
    }

    protected override void Make()
    {
        Hinged("swings", "A plank swings from a hinge at its end.", h => { });
        Hinged("limited", "Limits of -30 to 45 degrees stop it.", h => { h.useLimits = true; h.limits = new JointAngleLimits2D { min = -30, max = 45 }; });
        Hinged("limited_wide", "Limits of -120 to 120 degrees.", h => { h.useLimits = true; h.limits = new JointAngleLimits2D { min = -120, max = 120 }; });
        Hinged("motor", "A motor of 90 degrees a second.", h => { h.useMotor = true; h.motor = new JointMotor2D { motorSpeed = 90, maxMotorTorque = 100 }; }, 0);
        Hinged("weak_motor", "A motor of a tenth of the torque it needs.", h => { h.useMotor = true; h.motor = new JointMotor2D { motorSpeed = 300, maxMotorTorque = 1 }; }, 0);
        Hinged("motor_to_limit", "A motor turns it to its limit.", h => { h.useMotor = true; h.motor = new JointMotor2D { motorSpeed = -90, maxMotorTorque = 100 }; h.useLimits = true; h.limits = new JointAngleLimits2D { min = -60, max = 60 }; }, 0);
        Hinged("connected_anchor", "Its anchors are 1 m apart as it starts.", h => { h.autoConfigureConnectedAnchor = false; h.connectedAnchor = P(0, 6); }, 0);
        Scenario("joints/hinge_chain", 2, "Five links of a chain hang and swing.", Place(0.35f, 4), Turn(20, 4));
        GameObject before = null;
        for (var i = 0; i < 5; i++)
        {
            var link = Body(Box("Link" + i, V(0.5f + i, 5), P(1, 0.2f)));
            var hinge = link.AddComponent<HingeJoint2D>();
            hinge.anchor = P(-0.5f, 0);
            if (before != null) hinge.connectedBody = before.GetComponent<Rigidbody2D>();
            before = link;
        }
        Watch(before, "place");
        Scenario("joints/hinge_under_parent", 2, "A plank on a hinge under a plain parent that is turned 90 degrees and scaled 2.", Place(0.3f, 3), Turn(9, 3));
        var parent = Thing("Parent", V(1, 0), V(0, 0, 90));
        parent.transform.localScale = V(2, 2, 2);
        var plank = Body(Box("Plank", V(1, 2), P(2, 0.2f), 0, parent));
        plank.AddComponent<HingeJoint2D>().anchor = P(-1, 0);
        Watch(plank, "place turn");
        Scenario("joints/hinge_of_a_turned_body", 2, "A plank that is turned 60 degrees in the scene, on a hinge to the world.", Place(0.3f, 3), Turn(9, 3));
        plank = Body(Box("Plank", V(1, 5), P(2, 0.2f), 60));
        var turnedHinge = plank.AddComponent<HingeJoint2D>();
        turnedHinge.anchor = P(-1, 0);
        turnedHinge.useLimits = true;
        turnedHinge.limits = new JointAngleLimits2D { min = -90, max = 90 };
        Watch(plank, "place turn");
        Scenario("joints/fixed_of_a_turned_body", 2, "A box that is turned 30 degrees, fixed to the world.", Place(0.15f, 3), Turn(8, 3));
        plank = Body(Box("Box", V(0, 5), Vector2.one, 30));
        plank.AddComponent<FixedJoint2D>();
        Watch(plank, "place turn");
        Scenario("joints/hinge_in_prefab", 2, "Two instances of a prefab of a post and a sign on a hinge, one turned.", Place(0.25f, 3), Turn(9, 3));
        var post = Thing("Post");
        var top = Kinematic(Box("Top", V(0, 5), P(0.3f, 0.3f), 0, post));
        var sign = Body(Box("Sign", V(1, 5), P(1.4f, 0.2f), 0, post));
        var held = sign.AddComponent<HingeJoint2D>();
        held.anchor = P(-1, 0);
        held.connectedBody = top.GetComponent<Rigidbody2D>();
        var made = Prefab(post);
        foreach (var (name, turned) in new[] { ("One", 0), ("Two", 90) })
        {
            var one = Instance(made, name, V(turned / 9f, 0), V(0, 0, turned));
            var its = one.transform.Find("Sign").gameObject;
            its.name = "Sign" + name;
            Watch(its, "place turn");
        }
        Scenario("joints/hinge_coded", 3, "A script reads a hinge's jointAngle and turns its motor round.", Turn(12, 4), Number(10, 4));
        plank = Body(Box("Plank", V(1, 5), P(2, 0.2f)), 1, 0);
        plank.AddComponent<HingeJoint2D>().anchor = P(-1, 0);
        Watch(Script(plank, "Swinger2D"), "turn angle");
        Scenario("joints/car", 3, "A car on two WheelJoint2D with motors drives over a bump.", Place(0.5f, 6), Turn(15, 6));
        Ground();
        Edge("Bump", V(4, 0), P(-1, 0), P(0, 0.3f), P(1, 0));
        var car = Body(Box("Car", V(0, 1), P(3, 0.5f)), 5);
        foreach (var x in new[] { -1, 1 })
        {
            var wheel = Body(Ball("Wheel" + (x + 1), V(x, 0.42f), 0.4f));
            var joint = car.AddComponent<WheelJoint2D>();
            joint.connectedBody = wheel.GetComponent<Rigidbody2D>();
            joint.anchor = P(x, -0.58f);
            joint.suspension = new JointSuspension2D { angle = 90, frequency = 4, dampingRatio = 0.7f };
            joint.useMotor = true;
            joint.motor = new JointMotor2D { motorSpeed = 500, maxMotorTorque = 20 };
        }
        Watch(car, "place turn");

        Held<DistanceJoint2D>("distance", "A box hangs from a rod.", j => { j.autoConfigureConnectedAnchor = false; j.connectedAnchor = P(1, 7); j.autoConfigureDistance = true; }, Vector2.zero, 2, 1);
        Held<DistanceJoint2D>("distance_max", "A rope, Max Distance Only on, that is slack as it starts.", j => { j.autoConfigureConnectedAnchor = false; j.connectedAnchor = P(1, 5); j.autoConfigureDistance = false; j.distance = 2; j.maxDistanceOnly = true; }, Vector2.zero, 2, 1);
        Held<SpringJoint2D>("spring", "A box hangs from a spring of 1 Hz.", j => { j.autoConfigureConnectedAnchor = false; j.connectedAnchor = P(0, 7); j.autoConfigureDistance = false; j.distance = 2; j.frequency = 1; j.dampingRatio = 0.2f; }, Vector2.zero, 3, 1);
        Held<SpringJoint2D>("spring_stiff", "...of 8 Hz with a Damping Ratio of 0.7.", j => { j.autoConfigureConnectedAnchor = false; j.connectedAnchor = P(0, 7); j.autoConfigureDistance = false; j.distance = 1; j.frequency = 8; j.dampingRatio = 0.7f; }, Vector2.zero, 2, 1);
        Held<FixedJoint2D>("fixed", "A box fixed to the world is hit.", j => { }, P(5, 3));
        Held<FixedJoint2D>("fixed_soft", "A box on a fixed joint of 2 Hz is hit.", j => { j.frequency = 2; j.dampingRatio = 0.2f; }, P(3, 2));
        Held<SliderJoint2D>("slider", "A box on a slider of 0 degrees is hit up and along.", j => { j.autoConfigureConnectedAnchor = false; j.connectedAnchor = P(0, 5); j.autoConfigureAngle = false; j.angle = 0; }, P(2, 2));
        Held<SliderJoint2D>("slider_turned", "A box falls along a slider of 45 degrees.", j => { j.autoConfigureConnectedAnchor = false; j.connectedAnchor = P(0, 5); j.autoConfigureAngle = false; j.angle = 45; }, Vector2.zero, 1, 1);
        Held<SliderJoint2D>("slider_limited", "...with limits of -1 to 0.5.", j => { j.autoConfigureConnectedAnchor = false; j.connectedAnchor = P(0, 5); j.autoConfigureAngle = false; j.angle = 90; j.useLimits = true; j.limits = new JointTranslationLimits2D { min = -1, max = 0.5f }; }, Vector2.zero, 2, 1);
        Held<SliderJoint2D>("slider_motor", "A slider's motor lifts a box.", j => { j.autoConfigureConnectedAnchor = false; j.connectedAnchor = P(0, 5); j.autoConfigureAngle = false; j.angle = 90; j.useMotor = true; j.motor = new JointMotor2D { motorSpeed = 1, maxMotorTorque = 100 }; }, Vector2.zero, 2, 1);
        Held<FrictionJoint2D>("friction", "A box on a friction joint is hit and slows down.", j => { j.maxForce = 2; j.maxTorque = 0.5f; }, P(3, 0));
        Held<RelativeJoint2D>("relative", "A box on a RelativeJoint2D is hit.", P(3, 0));
        Held<TargetJoint2D>("target", "A box is pulled to a TargetJoint2D's Target, where a ball is.");
        Watch(Body(Ball("Ball", V(2, 6)), 1, 0), "place");
        foreach (var how in new[] { JointBreakAction2D.Destroy, JointBreakAction2D.Disable, JointBreakAction2D.Ignore })
            Held<DistanceJoint2D>($"breaks_{how.ToString().ToLower()}", $"A rope with a Break Force its load goes past, its Break Action {how}.", j => { j.autoConfigureConnectedAnchor = false; j.connectedAnchor = P(1, 5); j.autoConfigureDistance = false; j.distance = 2; j.maxDistanceOnly = true; j.breakForce = 30; j.breakAction = how; }, Vector2.zero, 2, 1, Place(0.4f, 6));
        Held<DistanceJoint2D>("breaks_by_weight", "A rod with a Break Force of 30 holds 1 kg, and one of 5 kg breaks.", j => { j.autoConfigureConnectedAnchor = false; j.connectedAnchor = P(0, 7); j.autoConfigureDistance = false; j.distance = 2; j.breakForce = 30; }, Vector2.zero, 2, 1);
        var heavy = Body(Box("Heavy", V(4, 5), Vector2.one), 5);
        var rod = heavy.AddComponent<DistanceJoint2D>();
        rod.autoConfigureConnectedAnchor = false;
        rod.connectedAnchor = P(4, 7);
        rod.autoConfigureDistance = false;
        rod.distance = 2;
        rod.breakForce = 30;
        Watch(heavy, "place");
        foreach (var collide in new[] { false, true })
        {
            Scenario($"joints/hinge_collision_{(collide ? "on" : "off")}", 2, $"Two boxes on a hinge that touch as they fold, Enable Collision {(collide ? "on" : "off")}.", Place(0.25f, 3), Turn(15, 3));
            var still = Kinematic(Box("Held", V(0, 5), Vector2.one));
            var flap = Body(Box("Flap", V(1.2f, 5), Vector2.one));
            var hinge = flap.AddComponent<HingeJoint2D>();
            hinge.anchor = P(-0.6f, 0);
            hinge.connectedBody = still.GetComponent<Rigidbody2D>();
            hinge.enableCollision = collide;
            Watch(flap, "place turn");
        }
    }

    void Held<T>(string name, string says, Vector2 hit = default) where T : Joint2D
    {
        Scenario("joints/" + name, 2, says, Place(0.2f, 3), Turn(8, 3));
        var box = Body(Box("Box", V(0, 5), Vector2.one), 1, 0);
        var joint = box.AddComponent<T>();
        if (joint is TargetJoint2D target) { target.autoConfigureTarget = false; target.target = P(2, 6); }
        Watch(hit == default ? box : Script(box, "RelativePusher2D", "hit", hit, "at", P(0.2f, 5.3f)), "place turn");
    }
}
