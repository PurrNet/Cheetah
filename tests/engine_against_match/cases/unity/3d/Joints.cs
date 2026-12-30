// Joints: each kind to the world and between bodies, its limits, springs and motors, and how it breaks
using System;
using EngineAgainstMatch;
using UnityEngine;

public class Joints3D : Cases3D
{
    protected override void Make()
    {
        Hinges();
        Fixed();
        Springs();
        Characters();
        Configurables();
        Broken();
        Coded();
    }

    // A plank 2 m long whose joint is at its left end, at (0, 5, 0)
    static GameObject Plank(string name = "Plank", float mass = 1, bool falls = true) => Body(Box(name, V(1, 5), V(2, 0.2f, 0.5f)), mass, falls);

    static T Joined<T>(GameObject on, Vector3 anchor, Vector3 axis, GameObject to = null) where T : Joint
    {
        var joint = on.AddComponent<T>();
        joint.anchor = anchor;
        joint.axis = axis;
        if (to != null) joint.connectedBody = to.GetComponent<Rigidbody>();
        return joint;
    }

    static readonly Vector3 End = new Vector3(-1, 0, 0), Z = Vector3.forward;

    void Hinged(string name, string says, Action<HingeJoint> set, bool falls = true, float seconds = 3, params Allowed[] allow)
    {
        Scenario("joints/hinge_" + name, seconds, says, allow.Length > 0 ? allow : new[] { Place(0.15f, 2), Turn(7, 2) });
        var plank = Plank(falls: falls);
        set(Joined<HingeJoint>(plank, End, Z));
        Watch(plank, "place turn");
    }

    void Hinges()
    {
        Hinged("swings", "A plank swings from a hinge at its end.", h => { }, seconds: 2);
        Hinged("damped", "The same with an Angular Damping of 2.", h => h.GetComponent<Rigidbody>().angularDamping = 2);
        Hinged("limited", "Limits of -45 to 30 degrees stop it.", h => { h.useLimits = true; h.limits = new JointLimits { min = -45, max = 30 }; });
        Hinged("limited_above", "Limits of 20 to 60 degrees, which it isn't in as it starts.", h => { h.useLimits = true; h.limits = new JointLimits { min = 20, max = 60 }; });
        Hinged("bouncy_limits", "Limits with a Bounciness of 0.8.", h => { h.useLimits = true; h.limits = new JointLimits { min = -45, max = 30, bounciness = 0.8f, bounceMinVelocity = 0.2f }; });
        Hinged("motor", "A motor of 90 degrees a second turns it round, with no gravity.", h => { h.useMotor = true; h.motor = new JointMotor { targetVelocity = 90, force = 50 }; }, false, 2);
        Hinged("weak_motor", "A motor of 2 newton meters turns it slowly up to speed.", h => { h.useMotor = true; h.motor = new JointMotor { targetVelocity = 200, force = 1 }; }, false, 2);
        Hinged("motor_backwards", "A motor of -90 degrees a second.", h => { h.useMotor = true; h.motor = new JointMotor { targetVelocity = -90, force = 50 }; }, false, 2);
        Hinged("free_spin", "A motor with Free Spin on whose plank is given more speed than it asks.", h => { h.useMotor = true; h.motor = new JointMotor { targetVelocity = 60, force = 50, freeSpin = true }; Script(h.gameObject, "Spinner", "spin", V(0, 0, 4)); }, false, 2);
        Hinged("motor_to_limit", "A motor turns it to its limit and holds it there.", h => { h.useMotor = true; h.motor = new JointMotor { targetVelocity = 90, force = 20 }; h.useLimits = true; h.limits = new JointLimits { min = -10, max = 60 }; }, false, 3);
        Hinged("spring", "A spring holds it at 30 degrees against its weight.", h => { h.useSpring = true; h.spring = new JointSpring { spring = 100, damper = 10, targetPosition = 30 }; });
        Hinged("weak_spring", "A weak spring with no damper, so it swings.", h => { h.useSpring = true; h.spring = new JointSpring { spring = 20, damper = 0.2f, targetPosition = 0 }; }, true, 2);
        Hinged("spring_acceleration", "A spring with Use Acceleration on.", h => { h.useSpring = true; h.useAcceleration = true; h.spring = new JointSpring { spring = 50, damper = 5, targetPosition = 45 }; });
        Hinged("far_anchor", "A hinge whose Anchor is 2 m above it: a pendulum.", h => h.anchor = V(0, 2 / 0.2f * 0.2f), true, 2);

        foreach (var (name, axis) in new[] { ("x", V(1, 0, 0)), ("y", V(0, 1, 0)), ("tilted", V(1, 1, 0)) })
        {
            Scenario($"joints/hinge_axis_{name}", 1, $"A hinge about {axis} turned by a hit.", Place(0.2f, 3), Turn(12, 3));
            var plate = Body(Box("Plate", V(0, 0), V(1, 1, 1)), 1, false);
            Joined<HingeJoint>(plate, V(-0.5f, 0), axis);
            Watch(Script(plate, "PointPusher", "force", V(0.5f, 1, 2), "at", V(0.5f, 0.3f, -0.5f)), "place turn");
        }
        Scenario("joints/hinge_door", 3, "A ball flies at a door that hangs on a hinge with limits of 0 to 90.", Place(0.25f, 4), Turn(12, 4));
        var door = Body(Box("Door", V(0.5f, 1), V(1, 2, 0.1f)), 5, false);
        var hinge = Joined<HingeJoint>(door, V(-0.5f, 0), V(0, 1, 0));
        hinge.useLimits = true;
        hinge.limits = new JointLimits { min = -90, max = 0 };
        door.GetComponent<Rigidbody>().angularDamping = 1;
        Watch(door, "turn");
        Script(Body(Ball("Ball", V(0.7f, 1, -3), 0.2f), 1, false), "Spinner", "speed", V(0, 0, 6));
        Scenario("joints/hinge_between", 2, "Two planks end to end, a hinge between them, the first held by one to the world.", Place(0.25f, 3), Turn(12, 3));
        var first = Plank("First");
        Joined<HingeJoint>(first, End, Z);
        var second = Body(Box("Second", V(3, 5), V(2, 0.2f, 0.5f)));
        Joined<HingeJoint>(second, End, Z, first);
        Watch(first, "turn");
        Watch(second, "place turn");
        Scenario("joints/hinge_wheel", 3, "A cart of two wheels on hinges with motors drives along.", Place(0.4f, 5), Turn(10, 5));
        Ground();
        var cart = Body(Box("Cart", V(0, 0.8f), V(3, 0.4f, 1)), 5);
        foreach (var side in new[] { -1, 1 })
        {
            var wheel = Body(Ball("Wheel" + (side + 1), V(side * 1.2f, 0.4f), 0.4f));
            var turned = Joined<HingeJoint>(wheel, V(0, 0), Z, cart);
            turned.useMotor = true;
            turned.motor = new JointMotor { targetVelocity = -360, force = 5 };
        }
        Watch(cart, "place");
        Scenario("joints/hinge_kinematic", 3, "A lamp hangs on a hinge from a kinematic trolley that goes there and back.", Place(0.25f, 3), Turn(8, 3));
        var trolley = Script(Body(Box("Trolley", V(0, 5), V(1, 0.3f, 1)), 1, false, true), "Carrier");
        var lamp = Body(Box("Lamp", V(0, 4), V(0.3f, 1, 0.3f)));
        Joined<HingeJoint>(lamp, V(0, 1), Z, trolley);
        lamp.GetComponent<Rigidbody>().angularDamping = 0.5f;
        Watch(lamp, "place turn");
        foreach (var collide in new[] { false, true })
        {
            Scenario($"joints/hinge_collision_{(collide ? "on" : "off")}", 2, $"Two boxes on a hinge that touch as they fold, Enable Collision {(collide ? "on" : "off")}.", Place(0.25f, 3), Turn(15, 3));
            var held = Body(Box("Held", V(0, 5), V(1, 1, 1)), 1, false, true);
            var flap = Body(Box("Flap", V(1.2f, 5), V(1, 1, 1)));
            Joined<HingeJoint>(flap, V(-0.6f, 0), Z, held).enableCollision = collide;
            Watch(flap, "place turn");
        }
        Scenario("joints/hinge_connected_anchor", 2, "A hinge with Auto Configure Connected Anchor off, whose anchors are 1 m apart as it starts.", Place(0.25f, 3), Turn(10, 3));
        var pulled = Plank();
        var apart = Joined<HingeJoint>(pulled, End, Z);
        apart.autoConfigureConnectedAnchor = false;
        apart.connectedAnchor = V(0, 6);
        Watch(pulled, "place turn");
        // Joined to the world, a body that isn't at (0, 0, 0) of the world's turn
        Scenario("joints/hinge_of_a_turned_body", 2, "A plank that is turned a quarter about y in the scene, on a hinge to the world.", Place(0.3f, 3), Turn(9, 3));
        var quarter = Plank();
        quarter.transform.eulerAngles = V(0, 90, 0);
        Joined<HingeJoint>(quarter, End, Z);
        Watch(quarter, "place turn");
        Scenario("joints/fixed_of_a_turned_body", 2, "A box that is turned (0, 30, 45), fixed to the world.", Place(0.1f, 2), Turn(4, 2));
        quarter = Body(Box("Box", V(0, 5), V(1, 1, 1), V(0, 30, 45)));
        Joined<FixedJoint>(quarter, V(0, 0), V(1, 0, 0));
        Watch(quarter, "place turn");
        Scenario("joints/configurable_of_a_turned_body", 2, "A box that is turned (0, 30, 45), held to the world by a ConfigurableJoint with every motion Locked.", Place(0.1f, 2), Turn(4, 2));
        quarter = Body(Box("Box", V(0, 5), V(1, 1, 1), V(0, 30, 45)));
        var all = Joined<ConfigurableJoint>(quarter, V(0, 0), V(1, 0, 0));
        all.xMotion = all.yMotion = all.zMotion = all.angularXMotion = all.angularYMotion = all.angularZMotion = ConfigurableJointMotion.Locked;
        Watch(quarter, "place turn");
        foreach (var (kind, turned, scale) in new[] { ("moved", V(0, 0), V(1, 1, 1)), ("turned", V(0, 90, 0), V(1, 1, 1)), ("scaled", V(0, 0), V(2, 2, 2)), ("mirrored", V(0, 0), V(-1, 1, 1)) })
        {
            Scenario($"joints/hinge_under_{kind}", 2, $"A plank on a hinge under a plain parent that is {kind}.", Place(0.3f, 3), Turn(9, 3));
            var parent = Thing("Parent", V(1, 0, 0), turned);
            parent.transform.localScale = scale;
            var under = Plank();
            under.transform.SetParent(parent.transform, false);
            Joined<HingeJoint>(under, End, Z);
            Watch(under, "place turn");
        }
        Scenario("joints/hinge_in_prefab", 2, "Two instances of a prefab of a post and a sign on a hinge, one turned.", Place(0.2f, 3), Turn(8, 3));
        var post = Thing("Post");
        var held2 = Body(Box("Top", V(0, 5), V(0.3f, 0.3f, 0.3f), default, post), 1, false, true);
        var sign = Body(Box("Sign", V(1, 5), V(1.4f, 0.2f, 0.5f), default, post));
        Joined<HingeJoint>(sign, V(-1, 0), Z, held2);
        var made = Prefab(post);
        var one = Instance(made, "One", V(0, 0));
        one.transform.Find("Sign").name = "SignOne";
        var two = Instance(made, "Two", V(5, 0), V(0, 90, 0));
        two.transform.Find("Sign").name = "SignTwo";
        Watch(one.transform.Find("SignOne").gameObject, "place turn");
        Watch(two.transform.Find("SignTwo").gameObject, "place turn");
    }

    void Fixed()
    {
        Scenario("joints/fixed_world", 2, "A box fixed to the world stays.", Place(0.05f));
        var box = Body(Box("Box", V(0, 5), Vector3.one));
        box.AddComponent<FixedJoint>();
        Watch(box, "place turn");
        Scenario("joints/fixed_pair", 2, "Two boxes fixed to each other fall and land as one.", Place(0.2f, 4), Turn(8, 4));
        Ground();
        var first = Body(Box("First", V(0, 3), Vector3.one));
        var second = Body(Box("Second", V(1.5f, 3.5f), Vector3.one));
        second.AddComponent<FixedJoint>().connectedBody = first.GetComponent<Rigidbody>();
        Watch(first, "place");
        Watch(second, "place");
        Scenario("joints/fixed_beam", 2, "A heavy box fixed to the end of a beam that is fixed to the world: how far it sags.", Place(0.1f, 2), Turn(6, 2));
        var beam = Body(Box("Beam", V(1, 5), V(2, 0.2f, 0.2f)));
        beam.AddComponent<FixedJoint>();
        var weight = Body(Box("Weight", V(2.5f, 5), Vector3.one), 20);
        weight.AddComponent<FixedJoint>().connectedBody = beam.GetComponent<Rigidbody>();
        Watch(weight, "place turn");
        Scenario("joints/fixed_carried", 3, "A box fixed to a kinematic one is carried.", Place(0.15f, 2), Turn(6, 2));
        var carrier = Script(Body(Box("Carrier", V(0, 5), Vector3.one), 1, false, true), "Carrier");
        box = Body(Box("Box", V(0, 3.5f), Vector3.one));
        box.AddComponent<FixedJoint>().connectedBody = carrier.GetComponent<Rigidbody>();
        Watch(box, "place turn");
    }

    void Sprung(string name, string says, Action<SpringJoint> set, float seconds = 4, params Allowed[] allow)
    {
        Scenario("joints/spring_" + name, seconds, says, allow.Length > 0 ? allow : new[] { Place(0.2f, 3) });
        var ball = Body(Ball("Ball", V(0, 4)));
        var joint = Joined<SpringJoint>(ball, V(0, 0), Z);
        joint.autoConfigureConnectedAnchor = false;
        joint.connectedAnchor = V(0, 5);
        set(joint);
        Watch(ball, "place");
    }

    void Springs()
    {
        Sprung("hangs", "A ball hangs from a spring of 50 with a damper of 5.", s => { s.spring = 50; s.damper = 5; });
        Sprung("stretched", "A ball hangs from a spring with no damper, and swings up and down.", s => { s.spring = 50; s.damper = 0; }, 2, Place(0.3f, 3));
        Sprung("rope", "A Max Distance of 2: it's slack until then.", s => { s.spring = 200; s.damper = 10; s.maxDistance = 2; });
        Sprung("pushes", "A Min and Max Distance of 2: it pushes the ball away as it starts.", s => { s.spring = 200; s.damper = 10; s.minDistance = 2; s.maxDistance = 2; });
        Sprung("tolerance", "A Tolerance of 0.5.", s => { s.spring = 100; s.damper = 5; s.tolerance = 0.5f; });
        Sprung("stiff", "A spring of 5000.", s => { s.spring = 5000; s.damper = 50; }, 2);
        Scenario("joints/spring_pair", 2, "Two balls with no gravity on a spring that's stretched as it starts.", Place(0.15f, 3));
        var first = Body(Ball("First", V(-1.5f, 0)), 1, false);
        var second = Body(Ball("Second", V(1.5f, 0)), 2, false);
        var joint = Joined<SpringJoint>(first, V(0, 0), Z, second);
        joint.spring = 20;
        joint.damper = 1;
        joint.autoConfigureConnectedAnchor = false;
        joint.connectedAnchor = V(0, 0);
        joint.maxDistance = 1.5f;
        Watch(first, "place");
        Watch(second, "place");
        Scenario("joints/spring_as_made", 3, "A ball on a spring as the Inspector adds one, to a box above it.", Place(0.15f, 3));
        var above = Body(Box("Above", V(0, 6), Vector3.one), 1, false, true);
        var hung = Body(Ball("Ball", V(0, 4)));
        hung.AddComponent<SpringJoint>().connectedBody = above.GetComponent<Rigidbody>();
        Watch(hung, "place");
    }

    void Characters()
    {
        Scenario("joints/character_limits", 3, "An arm on a character joint as the Inspector adds one, let fall from its side.", Place(0.2f, 4), Turn(12, 4));
        var arm = Body(Capsule("Arm", V(0.6f, 5), 0.15f, 1, V(0, 0, 90)));
        Joined<CharacterJoint>(arm, V(0, 0.6f), V(1, 0, 0));
        arm.GetComponent<Rigidbody>().angularDamping = 1;
        Watch(arm, "place turn");
        Scenario("joints/character_wide", 3, "The same with a Swing 1 Limit of 80.", Place(0.25f, 4), Turn(15, 4));
        arm = Body(Capsule("Arm", V(0.6f, 5), 0.15f, 1, V(0, 0, 90)));
        var joint = Joined<CharacterJoint>(arm, V(0, 0.6f), V(1, 0, 0));
        joint.swing1Limit = new SoftJointLimit { limit = 80 };
        joint.swing2Limit = new SoftJointLimit { limit = 80 };
        arm.GetComponent<Rigidbody>().angularDamping = 1;
        Watch(arm, "place turn");
        Scenario("joints/ragdoll", 2, "A body with a head and two arms on character joints falls on a floor.", Place(0.4f, 5));
        Ground();
        var chest = Body(Box("Chest", V(0, 3), V(0.5f, 0.8f, 0.3f)), 5);
        var head = Body(Ball("Head", V(0, 3.65f), 0.2f));
        Joined<CharacterJoint>(head, V(0, -0.22f), V(1, 0, 0), chest);
        Watch(chest, "place");
        Watch(head, "place");
        foreach (var side in new[] { -1, 1 })
        {
            arm = Body(Capsule(side < 0 ? "Left" : "Right", V(side * 0.6f, 3.2f), 0.1f, 0.6f, V(0, 0, 90)));
            Joined<CharacterJoint>(arm, V(0, side * 0.3f), V(1, 0, 0), chest);
            Watch(arm, "place");
        }
    }

    void Motions(string name, string says, Action<ConfigurableJoint> set, Vector3 hit, float seconds = 2, bool falls = false)
    {
        Scenario("joints/configurable_" + name, seconds, says, Place(0.15f, 3), Turn(8, 3));
        var box = Body(Box("Box", V(0, 0), Vector3.one), 1, falls);
        box.GetComponent<Rigidbody>().angularDamping = 0.5f;
        var joint = box.AddComponent<ConfigurableJoint>();
        joint.anchor = Vector3.zero;
        set(joint);
        Watch(hit == Vector3.zero ? box : Script(box, "PointPusher", "force", hit, "at", V(0.2f, 0.5f, 0.1f)), "place turn");
    }

    static void Lock(ConfigurableJoint joint, bool linear, bool angular)
    {
        if (linear) joint.xMotion = joint.yMotion = joint.zMotion = ConfigurableJointMotion.Locked;
        if (angular) joint.angularXMotion = joint.angularYMotion = joint.angularZMotion = ConfigurableJointMotion.Locked;
    }

    void Configurables()
    {
        Motions("weld", "All motions Locked: a hit moves it nowhere.", j => Lock(j, true, true), V(2, 3, 1));
        Motions("ball", "Linear motions Locked: a hit turns it about its anchor.", j => Lock(j, true, false), V(2, 0, 1));
        Motions("slider", "X Free and the rest Locked: a hit slides it along x.", j => { Lock(j, true, true); j.xMotion = ConfigurableJointMotion.Free; }, V(2, 3, 1));
        Motions("slider_limited", "X Limited to 0.5: it slides that far.", j => { Lock(j, true, true); j.xMotion = ConfigurableJointMotion.Limited; j.linearLimit = new SoftJointLimit { limit = 0.5f }; }, V(3, 0));
        Motions("rope", "X, Y and Z Limited to 1: a rope.", j =>
        {
            Lock(j, false, true);
            j.xMotion = j.yMotion = j.zMotion = ConfigurableJointMotion.Limited;
            j.linearLimit = new SoftJointLimit { limit = 1 };
        }, V(0, 0), 2, true);
        Motions("plane", "X and Y Free, Z and the turns Locked: it stays in a plane.", j => { Lock(j, true, true); j.xMotion = j.yMotion = ConfigurableJointMotion.Free; }, V(1, 2, 3));
        Motions("hinge", "Angular X Free and the rest Locked: a hinge about x.", j => { Lock(j, true, true); j.angularXMotion = ConfigurableJointMotion.Free; }, V(0, 0, 2));
        Motions("hinge_limited", "Angular X Limited from -20 to 40.", j =>
        {
            Lock(j, true, true);
            j.angularXMotion = ConfigurableJointMotion.Limited;
            j.lowAngularXLimit = new SoftJointLimit { limit = -20 };
            j.highAngularXLimit = new SoftJointLimit { limit = 40 };
        }, V(0, 0, 2));
        Motions("drive", "An X Drive takes it to a Target Position of (2, 0, 0).", j =>
        {
            Lock(j, true, true);
            j.xMotion = ConfigurableJointMotion.Free;
            j.xDrive = new JointDrive { positionSpring = 50, positionDamper = 10, maximumForce = 1000 };
            j.targetPosition = V(2, 0);
        }, V(0, 0), 3);
        Motions("drive_velocity", "An X Drive of a damper alone gives it a Target Velocity of (1, 0, 0).", j =>
        {
            Lock(j, true, true);
            j.xMotion = ConfigurableJointMotion.Free;
            j.xDrive = new JointDrive { positionDamper = 100, maximumForce = 1000 };
            j.targetVelocity = V(1, 0);
        }, V(0, 0), 3);
        Motions("slerp_drive", "A Slerp Drive turns a ball joint to a Target Rotation.", j =>
        {
            Lock(j, true, false);
            j.rotationDriveMode = RotationDriveMode.Slerp;
            j.slerpDrive = new JointDrive { positionSpring = 50, positionDamper = 10, maximumForce = 1000 };
            j.targetRotation = Quaternion.Euler(0, 45, 0);
        }, V(0, 0), 3);
        Motions("free", "All motions Free: the joint does nothing.", j => { }, V(1, 2, 0));
    }

    void Broken()
    {
        Scenario("joints/breaks_by_force", 3, "A ball falls on a rope of a Break Force it goes past, and hears OnJointBreak.", Place(0.25f, 4), Count(6), Flag(6));
        var ball = Body(Ball("Ball", V(0, 5)), 2);
        var joint = Joined<SpringJoint>(ball, V(0, 0), Z);
        joint.autoConfigureConnectedAnchor = false;
        joint.connectedAnchor = V(0, 5);
        joint.maxDistance = 2;
        joint.spring = 300;
        joint.damper = 5;
        joint.breakForce = 60;
        Watch(Script(ball, "BreakListener"), "place breaks");
        Scenario("joints/breaks_by_hit", 2, "A sign on a fixed joint is hit by a heavy ball and comes off.", Place(0.4f, 6), Count(6));
        var sign = Body(Box("Sign", V(0, 3), V(1, 1, 0.2f)));
        var held = sign.AddComponent<FixedJoint>();
        held.breakForce = 200;
        held.breakTorque = 200;
        Watch(Script(sign, "BreakListener"), "breaks");
        Script(Body(Ball("Ball", V(0, 3, -4)), 10, false), "Spinner", "speed", V(0, 0, 10));
        Scenario("joints/holds", 2, "A box on a fixed joint whose Break Force its weight isn't past.", Place(0.05f));
        var box = Body(Box("Box", V(0, 5), Vector3.one));
        box.AddComponent<FixedJoint>().breakForce = 20;
        Watch(Script(box, "BreakListener"), "place breaks");
        Scenario("joints/connected_destroyed", 2, "The body a box hangs from is destroyed.", Place(0.15f, 3));
        var above = Body(Box("Above", V(0, 7), Vector3.one), 1, false, true);
        box = Body(Box("Box", V(0, 5), Vector3.one));
        box.AddComponent<FixedJoint>().connectedBody = above.GetComponent<Rigidbody>();
        Watch(box, "place");
        Script(Thing("Ender"), "Ender", "target", above);
    }

    void Coded()
    {
        Scenario("joints/grabs", 3, "A kinematic hand grabs a box by a fixed joint it adds, carries it, and lets it go by Destroy.", Place(0.2f, 4), Turn(10, 4));
        Ground();
        var box = Body(Box("Box", V(0, 0.5f), Vector3.one));
        Watch(box, "place turn");
        Script(Body(Ball("Hand", V(0, 1.5f), 0.2f), 1, false, true), "Grabber", "box", box);
        Scenario("joints/hinge_coded", 3, "A script reads a hinge's angle and velocity and turns its motor round at its ends.", Place(0.25f, 4), Turn(12, 4), Number(8, 4));
        var plank = Plank("Plank", 1, false);
        var hinge = Joined<HingeJoint>(plank, End, Z);
        hinge.useLimits = true;
        hinge.limits = new JointLimits { min = -60, max = 60 };
        Watch(Script(plank, "Wiper"), "turn angle");
        Scenario("joints/spring_coded", 3, "A script winds a rope in: a spring joint's maxDistance.", Place(0.2f, 4));
        var ball = Body(Ball("Ball", V(0, 1)));
        var joint = Joined<SpringJoint>(ball, V(0, 0), Z);
        joint.autoConfigureConnectedAnchor = false;
        joint.connectedAnchor = V(0, 5);
        joint.maxDistance = 4;
        joint.spring = 300;
        joint.damper = 20;
        Watch(Script(ball, "Winch"), "place");
    }
}
