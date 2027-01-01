// What the output holds of Unity's joints in simulated code (Unity.Physics.Joints.Code): Unity's values as the
// simulation's structs, and the functions that find, make, read and change a joint, each written once, where the code
// uses it, with those it uses. Every number a game hands one is made one the package takes (no NaN, no infinity, no
// limit past what Box3D holds, the lower first), so no value of the code's takes a joint away or reaches Box3D
// unchecked.

using System;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The object a call's receiver is (`gameObject.`, `other.`, nothing): its entity
        string JointObjectOf(Microsoft.CodeAnalysis.CSharp.Syntax.ExpressionSyntax receiver, Microsoft.CodeAnalysis.SyntaxNode at) =>
            receiver == null || SelfEntity(receiver, code) ? OwnEntity(at) : EntityText(receiver);

        // The finder of a kind's first joint on an object
        static string JointFinder(string kind) => kind switch
        {
            "HingeJoint" => "UnityHingeJointOn",
            "FixedJoint" => "UnityFixedJointOn",
            "SpringJoint" => "UnitySpringJointOn",
            "CharacterJoint" => "UnityCharacterJointOn",
            _ => "UnityJointOn",
        };

        string JointValueType(string unity) => JointHelper(JointValues[unity]);

        string JointMadeType() => JointHelper("UnityJointMade");

        // A finder of the first joint on an object whose settings are `settings` (any joint where null)
        static string JointFinderText(string name, string unity, string settings) =>
            $"// The first {unity} of an object, Unity's GetComponent<{unity}>(): the first entity under its that holds it by\n" +
            $"// {(settings == null ? "a joint" : settings)} (as purr unity bakes a scene's, and AddComponent makes the code's), or none\n" +
            $"Entity {name}(World world, Entity on)\n" +
            "{\n" +
            "    mut var child = world.FirstChild(on);\n" +
            "    while (child != default)\n" +
            "    {\n" +
            $"        if (world.Has<{settings ?? "Box3D.Joint"}>(child) && world.Get<Box3D.Joint>(child).b == on)\n" +
            "        {\n" +
            "            return child;\n" +
            "        }\n" +
            "        child = world.NextSibling(child);\n" +
            "    }\n" +
            "    return default;\n" +
            "}\n";

        // Writes the helper `name`, and those it uses, once: its name
        string JointHelper(string name)
        {
            if (helpers.ContainsKey(name))
                return name;
            switch (name)
            {
                case "UnityHingeJointOn": return Use(name, JointFinderText(name, "HingeJoint", "Box3D.RevoluteJoint"), "GetComponent<PurrHingeJoint>()");
                case "UnityFixedJointOn": return Use(name, JointFinderText(name, "FixedJoint", "Box3D.WeldJoint"), "GetComponent<PurrFixedJoint>()");
                case "UnitySpringJointOn": return Use(name, JointFinderText(name, "SpringJoint", "Box3D.DistanceJoint"), "GetComponent<PurrSpringJoint>()");
                case "UnityCharacterJointOn": return Use(name, JointFinderText(name, "CharacterJoint", "Box3D.SphericalJoint"), "GetComponent<PurrCharacterJoint>()");
                case "UnityJointOn": return Use(name, JointFinderText(name, "Joint", null), "GetComponent<PurrJoint>()");

                // ---- Unity's values ----
                case "UnityJointLimits": return Use(name, """
                    // Unity's JointLimits, a hinge's: degrees each way. Bounciness, its velocity and the contact distance are
                    // kept and do nothing: the simulation's limits are hard
                    struct UnityJointLimits
                    {
                        float min;
                        float max;
                        float bounciness;
                        float bounceMinVelocity;
                        float contactDistance;
                    }

                    """);
                case "UnityJointMotor": return Use(name, """
                    // Unity's JointMotor, a hinge's: the speed it drives to, in degrees a second, by a torque up to `force`. Free
                    // Spin is kept and does nothing: the simulation's motor brakes as well as drives
                    struct UnityJointMotor
                    {
                        float targetVelocity;
                        float force;
                        bool freeSpin;
                    }

                    """);
                case "UnitySoftJointLimit": return Use(name, """
                    // Unity's SoftJointLimit, a CharacterJoint's: degrees. Bounciness and the contact distance are kept and do
                    // nothing
                    struct UnitySoftJointLimit
                    {
                        float limit;
                        float bounciness;
                        float contactDistance;
                    }

                    """);
                case "UnityJointSpring": return Use(name, """
                    // Unity's JointSpring, a hinge's: newton meters a radian it pulls toward its target, in degrees, and its
                    // damper
                    struct UnityJointSpring
                    {
                        float spring;
                        float damper;
                        float targetPosition;
                    }

                    """);
                case "UnitySoftJointLimitSpring": return Use(name, """
                    // Unity's SoftJointLimitSpring: no joint the simulation's code reaches takes one
                    struct UnitySoftJointLimitSpring
                    {
                        float spring;
                        float damper;
                    }

                    """);
                case "UnityJointDrive": return Use(name, """
                    // Unity's JointDrive, a ConfigurableJoint's: newton meters a radian (newtons a meter) it pulls toward its
                    // target, its damper toward its target velocity, the most force it pushes with, and whether it's a stiffness
                    // of acceleration
                    struct UnityJointDrive
                    {
                        float positionSpring;
                        float positionDamper;
                        float maximumForce;
                        bool useAcceleration;
                    }

                    """);
                case "UnityAnchorKept": return Use(name, """
                    // A joint whose Connected Anchor is given, Unity's autoConfigureConnectedAnchor off (one its code turned off,
                    // or made so): its anchor moved, it stays where it is on the connected body
                    component UnityAnchorKept { }

                    """);
                case "UnityJointMade":
                    JointHelper("UnityJointLimits");
                    JointHelper("UnityJointMotor");
                    if (JointsSprung())
                        JointHelper("UnityJointSpring");
                    return Use(name, """
                        // A joint AddComponent makes: Unity's defaults (but its anchor at the object's place, where Unity's is at
                        // the top of its mesh's bounds), and what the lines right after it set
                        """ + (JointsSprung() ? " (its spring's too, a hinge's or a\n// SpringJoint's: the game's code reaches a spring)" : "") + """

                        struct UnityJointMade
                        {
                            Entity on;
                            Entity connectedBody;
                            float3 anchor;
                            float3 connectedAnchor;
                            bool autoConfigureConnectedAnchor = true;
                            float3 axis = float3(1, 0, 0);
                            float3 swingAxis = float3(0, 1, 0);
                            float breakForce = 3.4028235E+38;
                            float breakTorque = 3.4028235E+38;
                            bool enableCollision;
                            bool useLimits;
                            UnityJointLimits limits;
                            bool useMotor;
                            UnityJointMotor motor;
                            float lowTwist = -20;
                            float highTwist = 70;
                            float swing = 40;

                        """ + (JointsSprung() ? """
                            bool useSpring;
                            UnityJointSpring spring;
                            bool useAcceleration;
                            float stiffness = 10; // A SpringJoint's spring
                            float damper = 0.2;
                            float minDistance;
                            float maxDistance;
                            float tolerance = 0.025;

                        """ : "") + """
                        }

                        """);

                // ---- Numbers ----
                case "UnityJointNumber": return Use(name, """
                    // A number given a joint, as the simulation's joints hold one: NaN and an infinity are none (0), which Box3D
                    // would refuse, and the package take the joint away for
                    float UnityJointNumber(float x)
                    {
                        return Math.Abs(x) <= 3.4028235E+38 ? x : 0;
                    }

                    """);
                case "UnityJointVector":
                    JointHelper("UnityJointNumber");
                    return Use(name, """
                        float3 UnityJointVector(float3 v)
                        {
                            return float3(UnityJointNumber(v.x), UnityJointNumber(v.y), UnityJointNumber(v.z));
                        }

                        """);
                case "UnityJointAngle": return Use(name, """
                    // Degrees of a hinge's limit or a twist's, in the radians Box3D holds: none past 178.2 either way, as purr
                    // unity holds a scene's, and NaN none
                    float UnityJointAngle(float degrees)
                    {
                        float held = Math.Abs(degrees) <= 178.2 ? degrees : degrees > 0 ? 178.2 : degrees < 0 ? -178.2 : 0;
                        return Math.Radians(held);
                    }

                    """);
                case "UnityJointCone": return Use(name, """
                    // Degrees of a CharacterJoint's swing, as the cone Box3D holds: none past 90 degrees, which the package
                    // refuses, and NaN none
                    float UnityJointCone(float degrees)
                    {
                        float held = Math.Abs(degrees) <= 90 ? Math.Abs(degrees) : Math.Abs(degrees) > 90 ? 90 : 0;
                        return Math.Min(Math.Radians(held), 1.5707963);
                    }

                    """);
                case "UnityJointKept": return Use(name, """
                    // A number of a joint's spring given from code, as Unity's joint keeps one: NaN keeps `had`, the number it
                    // had, and an infinity is the largest float either way (a spring that stiff is as stiff as Box3D's gets)
                    float UnityJointKept(float x, float had)
                    {
                        return Math.Abs(x) <= 3.4028235E+38 ? x : x > 0 ? 3.4028235E+38 : x < 0 ? -3.4028235E+38 : had;
                    }

                    """);
                case "UnityJointSpeed": return Use(name, """
                    // A motor's speed, degrees a second, in the radians a second Box3D's motor turns at: NaN keeps `had`, the
                    // speed it had (radians), and past 1e12 either way, the most the package's joints take, 1e12
                    float UnityJointSpeed(float degrees, float had)
                    {
                        float radians = Math.Radians(degrees);
                        return Math.Abs(radians) <= 1e12 ? radians : radians > 0 ? 1e12 : radians < 0 ? -1e12 : had;
                    }

                    """);
                case "UnityJointForce": return Use(name, """
                    // A motor's force: none below 0, NaN keeps `had`, the force it had, and an infinity or one past 1e12 is
                    // 1e12, the most the package's joints take
                    float UnityJointForce(float force, float had)
                    {
                        return force >= 0 ? Math.Min(force, 1e12) : force < 0 ? 0 : had;
                    }

                    """);

                // ---- Frames ----
                case "UnityJointTurn": return Use(name, """
                    // Unity's joint axes in the object's space, as the turn of Box3D's frame on its body (purr unity's joint_axes
                    // and joint_turn_of): x the axis, y the secondary made square to it (none, or one along the axis: whichever
                    // of the object's y and z is further from the axis), z the two's cross product. Box3D's x, y and z are
                    // Unity's y, z and x, as its revolute and spherical joints turn about their frame's z
                    quaternion UnityJointTurn(float3 axis, float3 secondary)
                    {
                        mut float3 x = axis;
                        if (!(Math.Dot(x, x) > 1e-18 && Math.Dot(x, x) < 1e30))
                        {
                            x = float3(1, 0, 0);
                        }
                        x = Math.Normalize(x);
                        mut float3 y = secondary - Math.Dot(secondary, x) * x;
                        if (!(Math.Dot(y, y) > 1e-12 && Math.Dot(y, y) < 1e30))
                        {
                            float3 s = Math.Abs(x.y) < 0.9 ? float3(0, 1, 0) : float3(0, 0, 1);
                            y = s - Math.Dot(s, x) * x;
                        }
                        y = Math.Normalize(y);
                        return quaternion.LookRotation(x, Math.Cross(x, y));
                    }

                    """);
                case "UnityJointPoint": return Use(name, """
                    // A point of an object's space in the world, and back: by its body's place and turn, where PhysX holds a
                    // joint (as purr unity's joint_point has a scene's), and its object's scale, which an anchor is scaled by
                    float3 UnityJointPoint(World world, Entity of, float3 local)
                    {
                        var body = world.Get<Box3D.Body>(of);
                        return body.position + Math.Rotate(body.rotation, local * UnityJointScale(world, of));
                    }

                    float3 UnityJointLocal(World world, Entity of, float3 point)
                    {
                        float3 scale = UnityJointScale(world, of);
                        float3 at = Box3D.PointOn(world.Get<Box3D.Body>(of), point);
                        return float3(scale.x > 0 ? at.x / scale.x : 0, scale.y > 0 ? at.y / scale.y : 0, scale.z > 0 ? at.z / scale.z : 0);
                    }

                    // An object's scale in the world: its Transform's, through those above it (none for an entity with none)
                    float3 UnityJointScale(World world, Entity of)
                    {
                        float4x4 m = world.LocalToWorld(of);
                        return float3(Math.Length(m.c0.xyz), Math.Length(m.c1.xyz), Math.Length(m.c2.xyz));
                    }

                    """);

                // ---- Made ----
                case "UnityJointMadeHold":
                    JointHelper("UnityJointMade");
                    JointHelper("UnityJointVector");
                    JointHelper("UnityJointPoint");
                    return Use(name, """
                        // The Box3D joint a made one holds its object's body by (`b`), its frame turned by `turn` on it, and where
                        // the static body of its own goes: to its connected body (`a`), or to none (`a` none, for the world: the
                        // static body, which the maker puts where its anchor is, or where a given Connected Anchor is). A connected
                        // body that's the object's own, or that has no body, is none, as Unity has it
                        Box3D.Joint UnityJointMadeHold(World world, UnityJointMade made, quaternion turn, out float3 at)
                        {
                            var bodyB = world.Get<Box3D.Body>(made.on);
                            float3 point = UnityJointPoint(world, made.on, UnityJointVector(made.anchor));
                            quaternion turned = Math.Mul(bodyB.rotation, turn);
                            float3 given = UnityJointVector(made.connectedAnchor);
                            at = point;
                            if (made.connectedBody == made.on || !world.Has<Box3D.Body>(made.connectedBody))
                            {
                                if (!made.autoConfigureConnectedAnchor)
                                {
                                    at = given;
                                }
                                return Box3D.Joint { b = made.on, anchorB = Box3D.PointOn(bodyB, point), rotationA = turned, rotationB = turn, collideConnected = made.enableCollision };
                            }
                            var bodyA = world.Get<Box3D.Body>(made.connectedBody);
                            float3 held = made.autoConfigureConnectedAnchor ? point : UnityJointPoint(world, made.connectedBody, given);
                            return Box3D.Joint { a = made.connectedBody, b = made.on, anchorA = Box3D.PointOn(bodyA, held), anchorB = Box3D.PointOn(bodyB, point), rotationA = Math.Mul(Math.Inverse(bodyA.rotation), turned), rotationB = turn, collideConnected = made.enableCollision };
                        }

                        """);
                case "UnityJointMadeEnd":
                    JointHelper("UnityJointMade");
                    JointHelper("UnityAnchorKept");
                    return Use(name, "// A made joint's entity, spawned: its Box3D joint (to its own static body, for the world), " +
                        (JointsMeasured() ? "measured as Unity's Break\n// Force and Break Torque are (Box3D.Measured: the code reads or sets what breaks a joint), " : "") +
                        "and under its\n// object, as purr unity puts a scene's\n" + """
                        void UnityJointMadeEnd(Entity joint, UnityJointMade made, Box3D.Joint held)
                        {
                            mut var hold = held;
                            if (hold.a == default)
                            {
                                hold.a = joint;
                            }
                            joint.Add(hold);

                        """ + (JointsMeasured() ? "    joint.Add(Box3D.Measured { breakForce = made.breakForce, breakTorque = made.breakTorque, own = true });\n" : "") + """
                            if (!made.autoConfigureConnectedAnchor)
                            {
                                joint.Add(UnityAnchorKept);
                            }
                            joint.SetParent(made.on, false);
                        }

                        """);
                case "UnityAddFixedJoint":
                    JointHelper("UnityJointMadeHold");
                    JointHelper("UnityJointMadeEnd");
                    return Use(name, """
                        // Unity's AddComponent<FixedJoint>(): made at the end of the tick, holding its object where it is to its
                        // connected body or the world. None where the object has no body (Unity's would give it a Rigidbody)
                        Entity UnityAddFixedJoint(World world, UnityJointMade made)
                        {
                            if (!world.Has<Box3D.Body>(made.on))
                            {
                                return default;
                            }
                            mut var at = made;
                            at.anchor = float3(0);
                            at.autoConfigureConnectedAnchor = true;
                            var held = UnityJointMadeHold(world, at, quaternion.identity, out float3 place);
                            var joint = Spawn(Box3D.Body { type = Box3D.BodyType.Static, position = place }, Box3D.WeldJoint);
                            UnityJointMadeEnd(joint, at, held);
                            return joint;
                        }

                        """);
                case "UnityAddHingeJoint":
                    JointHelper("UnityJointMadeHold");
                    JointHelper("UnityJointMadeEnd");
                    JointHelper("UnityJointTurn");
                    JointHelper("UnityJointAngle");
                    JointHelper("UnityJointSpeed");
                    JointHelper("UnityJointForce");
                    if (JointsSprung())
                    {
                        JointHelper("UnityJointSprung");
                        JointHelper("UnityJointKept");
                    }
                    return Use(name, """
                        // Unity's AddComponent<HingeJoint>(): made at the end of the tick, turning about its axis from where it is
                        """ + (JointsSprung() ? "\n// (and springing, where its spring is on: UnityJointSprungSet)" : "") + """
                        .
                        // None where the object has no body (Unity's would give it a Rigidbody)
                        Entity UnityAddHingeJoint(World world, UnityJointMade made)
                        {
                            if (!world.Has<Box3D.Body>(made.on))
                            {
                                return default;
                            }
                            float low = UnityJointAngle(made.limits.min);
                            float high = UnityJointAngle(made.limits.max);
                            var held = UnityJointMadeHold(world, made, UnityJointTurn(UnityJointVector(made.axis), float3(0)), out float3 place);
                        """ + "\n    var joint = Spawn(Box3D.Body { type = Box3D.BodyType.Static, position = place }, Box3D.RevoluteJoint { enableLimit = made.useLimits, lowerAngle = Math.Min(low, high), upperAngle = Math.Max(low, high), enableMotor = made.useMotor, motorSpeed = UnityJointSpeed(made.motor.targetVelocity, 0), maxMotorTorque = UnityJointForce(made.motor.force, 0)" + (JointsSprung() ? ", targetAngle = UnityJointAngle(made.spring.targetPosition)" : "") + " });\n"
                        + (JointsSprung() ? "    var sprung = UnityJointSprung { use = made.useSpring, spring = UnityJointKept(made.spring.spring, 0), damper = UnityJointKept(made.spring.damper, 0), targetPosition = UnityJointKept(made.spring.targetPosition, 0), acceleration = made.useAcceleration };\n    joint.Add(sprung);\n    joint.Add(UnityJointPulls(sprung));\n" : "") + """
                            UnityJointMadeEnd(joint, made, held);
                            return joint;
                        }

                        """);
                case "UnityAddCharacterJoint":
                    JointHelper("UnityJointMadeHold");
                    JointHelper("UnityJointMadeEnd");
                    JointHelper("UnityJointTurn");
                    JointHelper("UnityJointAngle");
                    JointHelper("UnityJointCone");
                    return Use(name, """
                        // Unity's AddComponent<CharacterJoint>(): made at the end of the tick, twisting about its axis and swinging
                        // in a cone as far as its swing limit. None where the object has no body (Unity's would give it a Rigidbody)
                        Entity UnityAddCharacterJoint(World world, UnityJointMade made)
                        {
                            if (!world.Has<Box3D.Body>(made.on))
                            {
                                return default;
                            }
                            float low = UnityJointAngle(made.lowTwist);
                            float high = UnityJointAngle(made.highTwist);
                            var held = UnityJointMadeHold(world, made, UnityJointTurn(UnityJointVector(made.axis), UnityJointVector(made.swingAxis)), out float3 place);
                            var joint = Spawn(Box3D.Body { type = Box3D.BodyType.Static, position = place }, Box3D.SphericalJoint { enableConeLimit = true, coneAngle = UnityJointCone(made.swing), enableTwistLimit = true, lowerTwistAngle = Math.Min(low, high), upperTwistAngle = Math.Max(low, high) });
                            UnityJointMadeEnd(joint, made, held);
                            return joint;
                        }

                        """);

                // ---- Read ----
                case "UnityJointObject": return Use(name, """
                    // The object a joint is on, which it moves (Unity's joint.gameObject): its Box3D joint's `b`
                    Entity UnityJointObject(World world, Entity joint)
                    {
                        return world.Get<Box3D.Joint>(joint).b;
                    }

                    """);
                case "UnityJointAnchor":
                    JointHelper("UnityJointPoint");
                    return Use(name, """
                        // Unity's joint.anchor: where the joint is on its object, in the object's space
                        float3 UnityJointAnchor(World world, Entity joint)
                        {
                            var held = world.Get<Box3D.Joint>(joint);
                            var body = world.Get<Box3D.Body>(held.b);
                            return UnityJointLocal(world, held.b, body.position + Math.Rotate(body.rotation, held.anchorB));
                        }

                        """);
                case "UnityJointConnectedAnchor":
                    JointHelper("UnityJointPoint");
                    return Use(name, """
                        // Unity's joint.connectedAnchor: where the joint is on its connected body, in that object's space, or in the
                        // world's for a joint to the world
                        float3 UnityJointConnectedAnchor(World world, Entity joint)
                        {
                            var held = world.Get<Box3D.Joint>(joint);
                            var body = world.Get<Box3D.Body>(held.a);
                            float3 at = body.position + Math.Rotate(body.rotation, held.anchorA);
                            return held.a == joint ? at : UnityJointLocal(world, held.a, at);
                        }

                        """);
                case "UnityJointAxis": return Use(name, """
                    // Unity's joint.axis, in its object's space: a hinge's and a CharacterJoint's, its frame's z on its body. A
                    // FixedJoint and a SpringJoint have none that does anything, and read Unity's default
                    float3 UnityJointAxis(World world, Entity joint)
                    {
                        if (!world.Has<Box3D.RevoluteJoint>(joint) && !world.Has<Box3D.SphericalJoint>(joint))
                        {
                            return float3(1, 0, 0);
                        }
                        return Math.Rotate(world.Get<Box3D.Joint>(joint).rotationB, float3(0, 0, 1));
                    }

                    """);
                case "UnityJointSwingAxis": return Use(name, """
                    // Unity's CharacterJoint.swingAxis, in its object's space: its frame's x on its body
                    float3 UnityJointSwingAxis(World world, Entity joint)
                    {
                        if (!world.Has<Box3D.SphericalJoint>(joint))
                        {
                            return float3(0, 1, 0);
                        }
                        return Math.Rotate(world.Get<Box3D.Joint>(joint).rotationB, float3(1, 0, 0));
                    }

                    """);
                case "UnityJointConnected": return Use(name, """
                    // Unity's joint.connectedBody: the body it holds its object to, or none for the world (a joint to its own
                    // static body)
                    Entity<Box3D.Body> UnityJointConnected(World world, Entity joint)
                    {
                        var held = world.Get<Box3D.Joint>(joint);
                        if (held.a == joint)
                        {
                            return default;
                        }
                        return Entity<Box3D.Body>(held.a);
                    }

                    """);
                case "UnityJointBreakForce":
                case "UnityJointBreakTorque":
                    Use("UnityJointBreakTorque", "");
                    Use("UnityJointBreakForce", """
                        // Unity's joint.breakForce and breakTorque: Infinity (the largest float, as Mathf.Infinity is in the
                        // simulation's code) where it's not measured
                        float UnityJointBreakForce(World world, Entity joint)
                        {
                            if (world.TryGet<Box3D.Measured>(joint, out var measured))
                            {
                                return measured.breakForce;
                            }
                            return 3.4028235E+38;
                        }

                        float UnityJointBreakTorque(World world, Entity joint)
                        {
                            if (world.TryGet<Box3D.Measured>(joint, out var measured))
                            {
                                return measured.breakTorque;
                            }
                            return 3.4028235E+38;
                        }

                        """);
                    return name;
                case "UnityHingeAngle": return Use(name, """
                    // Unity's HingeJoint.angle: how far its object has turned about its axis from where it was when the joint was
                    // made (or connected, or turned), in degrees from -180 to 180
                    float UnityHingeAngle(World world, Entity joint)
                    {
                        var held = world.Get<Box3D.Joint>(joint);
                        quaternion turnA = Math.Mul(world.Get<Box3D.Body>(held.a).rotation, held.rotationA);
                        quaternion turnB = Math.Mul(world.Get<Box3D.Body>(held.b).rotation, held.rotationB);
                        return Box3D.TurnAbout(turnA, turnB, float3(0, 0, 1));
                    }

                    """);
                case "UnityHingeVelocity": return Use(name, """
                    // Unity's HingeJoint.velocity: how fast its object turns about its axis against its connected body, in
                    // degrees a second
                    float UnityHingeVelocity(World world, Entity joint)
                    {
                        var held = world.Get<Box3D.Joint>(joint);
                        var bodyB = world.Get<Box3D.Body>(held.b);
                        float3 axis = Math.Rotate(Math.Mul(bodyB.rotation, held.rotationB), float3(0, 0, 1));
                        return Math.Degrees(Math.Dot(bodyB.angularVelocity - world.Get<Box3D.Body>(held.a).angularVelocity, axis));
                    }

                    """);
                case "UnityHingeLimits":
                    JointHelper("UnityJointLimits");
                    return Use(name, """
                        // Unity's HingeJoint.limits, in degrees
                        UnityJointLimits UnityHingeLimits(World world, Entity joint)
                        {
                            var hinge = world.Get<Box3D.RevoluteJoint>(joint);
                            return UnityJointLimits { min = Math.Degrees(hinge.lowerAngle), max = Math.Degrees(hinge.upperAngle) };
                        }

                        """);
                case "UnityHingeMotor":
                    JointHelper("UnityJointMotor");
                    return Use(name, """
                        // Unity's HingeJoint.motor: its speed in degrees a second, and its torque
                        UnityJointMotor UnityHingeMotor(World world, Entity joint)
                        {
                            var hinge = world.Get<Box3D.RevoluteJoint>(joint);
                            return UnityJointMotor { targetVelocity = Math.Degrees(hinge.motorSpeed), force = hinge.maxMotorTorque };
                        }

                        """);
                case "UnityTwistLimit":
                    JointHelper("UnitySoftJointLimit");
                    return Use(name, """
                        // Unity's CharacterJoint.lowTwistLimit and highTwistLimit, in degrees
                        UnitySoftJointLimit UnityTwistLimit(World world, Entity joint, bool low)
                        {
                            var held = world.Get<Box3D.SphericalJoint>(joint);
                            return UnitySoftJointLimit { limit = Math.Degrees(low ? held.lowerTwistAngle : held.upperTwistAngle) };
                        }

                        """);
                case "UnitySwingLimit":
                    JointHelper("UnitySoftJointLimit");
                    return Use(name, """
                        // Unity's CharacterJoint.swing1Limit and swing2Limit: the one cone it swings in, in degrees
                        UnitySoftJointLimit UnitySwingLimit(World world, Entity joint)
                        {
                            return UnitySoftJointLimit { limit = Math.Degrees(world.Get<Box3D.SphericalJoint>(joint).coneAngle) };
                        }

                        """);

                // ---- Set ----
                case "UnityJointTurned": return Use(name, """
                    // A joint's frame turned on its object's body: the other frame turned to be one with it as the bodies are now,
                    // so its angle counts from here
                    void UnityJointTurned(mut World world, Entity joint, quaternion turn)
                    {
                        var held = world.Get<Box3D.Joint>(joint);
                        quaternion turned = Math.Mul(world.Get<Box3D.Body>(held.b).rotation, turn);
                        quaternion other = Math.Mul(Math.Inverse(world.Get<Box3D.Body>(held.a).rotation), turned);
                        world.Edit<Box3D.Joint>(joint, changed)
                        {
                            changed.rotationA = other;
                            changed.rotationB = turn;
                        }
                    }

                    """);
                case "UnityJointHeldAt":
                    JointHelper("UnityJointPoint");
                    return Use(name, """
                        // The joint held on its connected body at `point` of the world: for the world, its own static body moved
                        // there
                        void UnityJointHeldAt(mut World world, Entity joint, float3 point)
                        {
                            var held = world.Get<Box3D.Joint>(joint);
                            if (held.a == joint)
                            {
                                world.Edit<Box3D.Body>(joint, own)
                                {
                                    own.position = point;
                                }
                                world.Edit<Box3D.Joint>(joint, changed)
                                {
                                    changed.anchorA = float3(0);
                                }
                                return;
                            }
                            float3 there = Box3D.PointOn(world.Get<Box3D.Body>(held.a), point);
                            world.Edit<Box3D.Joint>(joint, changed)
                            {
                                changed.anchorA = there;
                            }
                        }

                        """);
                case "UnityJointSetAnchor":
                    JointHelper("UnityJointVector");
                    JointHelper("UnityJointHeldAt");
                    JointHelper("UnityAnchorKept");
                    return Use(name, """
                        // Unity's joint.anchor, set: where the joint is on its object, its angle counting as it did; where the
                        // Connected Anchor is automatic, there on the connected body too. A FixedJoint holds at its object's
                        // place, as purr unity bakes one
                        void UnityJointSetAnchor(mut World world, Entity joint, float3 anchor)
                        {
                            if (!world.Has<Box3D.Joint>(joint) || world.Has<Box3D.WeldJoint>(joint))
                            {
                                return;
                            }
                            var held = world.Get<Box3D.Joint>(joint);
                            float3 point = UnityJointPoint(world, held.b, UnityJointVector(anchor));
                            float3 on = Box3D.PointOn(world.Get<Box3D.Body>(held.b), point);
                            world.Edit<Box3D.Joint>(joint, changed)
                            {
                                changed.anchorB = on;
                            }
                            if (!world.Has<UnityAnchorKept>(joint))
                            {
                                UnityJointHeldAt(world, joint, point);
                            }
                        }

                        """);
                case "UnityJointSetConnectedAnchor":
                    JointHelper("UnityJointVector");
                    JointHelper("UnityJointHeldAt");
                    return Use(name, """
                        // Unity's joint.connectedAnchor, set: where the joint is on its connected body, in that object's space, or
                        // in the world's
                        void UnityJointSetConnectedAnchor(mut World world, Entity joint, float3 anchor)
                        {
                            if (!world.Has<Box3D.Joint>(joint))
                            {
                                return;
                            }
                            var held = world.Get<Box3D.Joint>(joint);
                            float3 given = UnityJointVector(anchor);
                            UnityJointHeldAt(world, joint, held.a == joint ? given : UnityJointPoint(world, held.a, given));
                        }

                        """);
                case "UnityJointSetAutoAnchor":
                    JointHelper("UnityAnchorKept");
                    JointHelper("UnityJointHeldAt");
                    return Use(name, """
                        // Unity's joint.autoConfigureConnectedAnchor, set: off, the Connected Anchor stays where it is however the
                        // anchor moves; on, it's where the anchor is
                        void UnityJointSetAutoAnchor(mut World world, Entity joint, bool automatic)
                        {
                            if (!world.Has<Box3D.Joint>(joint) || world.Has<UnityAnchorKept>(joint) != automatic)
                            {
                                return;
                            }
                            if (!automatic)
                            {
                                joint.Add(UnityAnchorKept);
                                return;
                            }
                            joint.Remove(UnityAnchorKept);
                            var held = world.Get<Box3D.Joint>(joint);
                            var body = world.Get<Box3D.Body>(held.b);
                            UnityJointHeldAt(world, joint, body.position + Math.Rotate(body.rotation, held.anchorB));
                        }

                        """);
                case "UnityJointSetAxis":
                case "UnityJointSetSwingAxis":
                    JointHelper("UnityJointVector");
                    JointHelper("UnityJointTurn");
                    JointHelper("UnityJointTurned");
                    Use("UnityJointSetSwingAxis", "");
                    Use("UnityJointSetAxis", """
                        // Unity's joint.axis, set: a hinge and a CharacterJoint turn about it from where they are now. A
                        // FixedJoint's and a SpringJoint's does nothing
                        void UnityJointSetAxis(mut World world, Entity joint, float3 axis)
                        {
                            if (!world.Has<Box3D.RevoluteJoint>(joint) && !world.Has<Box3D.SphericalJoint>(joint))
                            {
                                return;
                            }
                            float3 swing = world.Has<Box3D.SphericalJoint>(joint) ? Math.Rotate(world.Get<Box3D.Joint>(joint).rotationB, float3(1, 0, 0)) : float3(0);
                            UnityJointTurned(world, joint, UnityJointTurn(UnityJointVector(axis), swing));
                        }

                        // Unity's CharacterJoint.swingAxis, set
                        void UnityJointSetSwingAxis(mut World world, Entity joint, float3 swing)
                        {
                            if (!world.Has<Box3D.SphericalJoint>(joint))
                            {
                                return;
                            }
                            float3 axis = Math.Rotate(world.Get<Box3D.Joint>(joint).rotationB, float3(0, 0, 1));
                            UnityJointTurned(world, joint, UnityJointTurn(axis, UnityJointVector(swing)));
                        }

                        """);
                    return name;
                case "UnityJointConnect":
                    JointHelper("UnityAnchorKept");
                    JointHelper("UnityJointConnectedAnchor");
                    JointHelper("UnityJointPoint");
                    return Use(name, """
                        // Unity's joint.connectedBody, set: the joint holds its object to that body from where the two are now, its
                        // angle counting from here; to none, the object's own or one destroyed, to the world, by the static body of
                        // the joint's own (purr unity gives every joint one where the code connects joints, and AddComponent makes
                        // each with one). Where the Connected Anchor is given, it is the same numbers on the new body
                        void UnityJointConnect(mut World world, Entity joint, Entity body)
                        {
                            if (!world.Has<Box3D.Joint>(joint) || !world.Has<Box3D.Body>(joint))
                            {
                                return;
                            }
                            var held = world.Get<Box3D.Joint>(joint);
                            Entity to = body != held.b && world.Has<Box3D.Body>(body) ? body : joint;
                            if (to == held.a)
                            {
                                return;
                            }
                            var bodyB = world.Get<Box3D.Body>(held.b);
                            quaternion turned = Math.Mul(bodyB.rotation, held.rotationB);
                            mut float3 point = bodyB.position + Math.Rotate(bodyB.rotation, held.anchorB);
                            if (world.Has<UnityAnchorKept>(joint))
                            {
                                float3 given = UnityJointConnectedAnchor(world, joint);
                                point = to == joint ? given : UnityJointPoint(world, to, given);
                            }
                            if (to == joint)
                            {
                                world.Edit<Box3D.Body>(joint, own)
                                {
                                    own.position = point;
                                    own.rotation = quaternion.identity;
                                }
                                world.Edit<Box3D.Joint>(joint, changed)
                                {
                                    changed.a = joint;
                                    changed.anchorA = float3(0);
                                    changed.rotationA = turned;
                                }
                                return;
                            }
                            var bodyA = world.Get<Box3D.Body>(to);
                            float3 there = Box3D.PointOn(bodyA, point);
                            quaternion other = Math.Mul(Math.Inverse(bodyA.rotation), turned);
                            world.Edit<Box3D.Joint>(joint, changed)
                            {
                                changed.a = to;
                                changed.anchorA = there;
                                changed.rotationA = other;
                            }
                        }

                        """);
                case "UnityJointSetBreakForce":
                case "UnityJointSetBreakTorque":
                    Use("UnityJointSetBreakTorque", "");
                    Use("UnityJointSetBreakForce", """
                        // Unity's joint.breakForce and breakTorque, set: measured from here (Box3D.Measured), where it wasn't, and its
                        // object's own
                        void UnityJointSetBreakForce(mut World world, Entity joint, float force)
                        {
                            if (world.Has<Box3D.Measured>(joint))
                            {
                                world.Edit<Box3D.Measured>(joint, measured)
                                {
                                    measured.breakForce = force;
                                }
                            }
                            else if (world.Has<Box3D.Joint>(joint))
                            {
                                joint.Add(Box3D.Measured { breakForce = force, own = true });
                            }
                        }

                        void UnityJointSetBreakTorque(mut World world, Entity joint, float torque)
                        {
                            if (world.Has<Box3D.Measured>(joint))
                            {
                                world.Edit<Box3D.Measured>(joint, measured)
                                {
                                    measured.breakTorque = torque;
                                }
                            }
                            else if (world.Has<Box3D.Joint>(joint))
                            {
                                joint.Add(Box3D.Measured { breakTorque = torque, own = true });
                            }
                        }

                        """);
                    return name;
                case "UnityJointSetCollision": return Use(name, """
                    // Unity's joint.enableCollision, set: whether the two bodies it holds meet
                    void UnityJointSetCollision(mut World world, Entity joint, bool collide)
                    {
                        world.Edit<Box3D.Joint>(joint, changed)
                        {
                            changed.collideConnected = collide;
                        }
                    }

                    """);
                case "UnityHingeSetUseLimits":
                case "UnityHingeSetUseMotor":
                    Use("UnityHingeSetUseMotor", "");
                    Use("UnityHingeSetUseLimits", """
                        // Unity's HingeJoint.useLimits and useMotor, set
                        void UnityHingeSetUseLimits(mut World world, Entity joint, bool on)
                        {
                            world.Edit<Box3D.RevoluteJoint>(joint, hinge)
                            {
                                hinge.enableLimit = on;
                            }
                        }

                        void UnityHingeSetUseMotor(mut World world, Entity joint, bool on)
                        {
                            world.Edit<Box3D.RevoluteJoint>(joint, hinge)
                            {
                                hinge.enableMotor = on;
                            }
                        }

                        """);
                    return name;
                case "UnityHingeSetLimits":
                    JointHelper("UnityJointLimits");
                    JointHelper("UnityJointAngle");
                    return Use(name, """
                        // Unity's HingeJoint.limits, set: degrees, as far as 178.2 either way, the lower first
                        void UnityHingeSetLimits(mut World world, Entity joint, UnityJointLimits limits)
                        {
                            float low = UnityJointAngle(limits.min);
                            float high = UnityJointAngle(limits.max);
                            world.Edit<Box3D.RevoluteJoint>(joint, hinge)
                            {
                                hinge.lowerAngle = Math.Min(low, high);
                                hinge.upperAngle = Math.Max(low, high);
                            }
                        }

                        """);
                case "UnityHingeSetMotor":
                    JointHelper("UnityJointMotor");
                    JointHelper("UnityJointSpeed");
                    JointHelper("UnityJointForce");
                    return Use(name, """
                        // Unity's HingeJoint.motor, set: the speed it drives to, degrees a second, by a torque up to its force
                        void UnityHingeSetMotor(mut World world, Entity joint, UnityJointMotor motor)
                        {
                            world.Edit<Box3D.RevoluteJoint>(joint, hinge)
                            {
                                hinge.motorSpeed = UnityJointSpeed(motor.targetVelocity, hinge.motorSpeed);
                                hinge.maxMotorTorque = UnityJointForce(motor.force, hinge.maxMotorTorque);
                            }
                        }

                        """);
                case "UnitySetLowTwist":
                case "UnitySetHighTwist":
                case "UnitySetSwingLimit":
                    JointHelper("UnitySoftJointLimit");
                    JointHelper("UnityJointAngle");
                    JointHelper("UnityJointCone");
                    Use("UnitySetHighTwist", "");
                    Use("UnitySetSwingLimit", "");
                    Use("UnitySetLowTwist", """
                        // Unity's CharacterJoint.lowTwistLimit and highTwistLimit, set: degrees, as far as 178.2 either way; the
                        // other moved to it where it would be past it
                        void UnitySetLowTwist(mut World world, Entity joint, UnitySoftJointLimit limit)
                        {
                            float low = UnityJointAngle(limit.limit);
                            world.Edit<Box3D.SphericalJoint>(joint, held)
                            {
                                held.lowerTwistAngle = low;
                                held.upperTwistAngle = Math.Max(held.upperTwistAngle, low);
                            }
                        }

                        void UnitySetHighTwist(mut World world, Entity joint, UnitySoftJointLimit limit)
                        {
                            float high = UnityJointAngle(limit.limit);
                            world.Edit<Box3D.SphericalJoint>(joint, held)
                            {
                                held.upperTwistAngle = high;
                                held.lowerTwistAngle = Math.Min(held.lowerTwistAngle, high);
                            }
                        }

                        // Unity's CharacterJoint.swing1Limit and swing2Limit, set: the one cone it swings in, the last set, as far
                        // as 90 degrees
                        void UnitySetSwingLimit(mut World world, Entity joint, UnitySoftJointLimit limit)
                        {
                            float cone = UnityJointCone(limit.limit);
                            world.Edit<Box3D.SphericalJoint>(joint, held)
                            {
                                held.coneAngle = cone;
                            }
                        }

                        """);
                    return name;

                // ---- Springs ----
                case "UnityJointDriveSet": return Use(name, """
                    // The package's drive beside a joint, set: now where it has one, as purr unity gives each joint whose
                    // spring or drive the code reaches, and at the end of the tick where it hasn't. A joint's alone: what code
                    // adds to an entity of any kind doubles the kinds there are
                    void UnityJointDriveSet(mut World world, Entity joint, Box3D.JointDrive drive)
                    {
                        if (world.Has<Box3D.JointDrive>(joint))
                        {
                            world.Set<Box3D.JointDrive>(joint, drive);
                            return;
                        }
                        Entity<Box3D.Joint>(joint).Add(drive);
                    }

                    // A stiffness, a damper or a most force as the drive takes one: none below 0 or for a number that isn't
                    // one, and 1e12 at the most
                    float UnityJointPull(float x)
                    {
                        return x > 0 ? Math.Min(x, 1e12) : 0;
                    }

                    """);
                case "UnityJointSprung":
                    JointHelper("UnityJointNumber");
                    JointHelper("UnityJointKept");
                    JointHelper("UnityJointAngle");
                    JointHelper("UnityJointDriveSet");
                    Use(name, """
                        // Unity's spring of a joint, as Unity has it: a hinge's (HingeJoint.useSpring, spring and useAcceleration) or a
                        // SpringJoint's.
                        // purr unity gives every hinge and SpringJoint one where the code reaches a spring (the facts'
                        // "jointsSprung"), and AddComponent each it makes, for what the code reads back; the package's drive
                        // beside the joint (Box3D.JointDrive) is what pulls, and is set with it (UnityJointSprungSet)
                        component UnityJointSprung
                        {
                            bool use; // A hinge's useSpring
                            float spring; // Newton meters a radian (a hinge's), newtons a meter (a SpringJoint's)
                            float damper;
                            float targetPosition; // A hinge's, degrees
                            float minDistance; // A SpringJoint's, meters
                            float maxDistance;
                            float tolerance;
                            bool acceleration; // A hinge's useAcceleration: its spring a stiffness of acceleration, whatever the bodies weigh
                        }

                        // How a joint's spring pulls: Unity's stiffness and damper as they are. None where a hinge's is off
                        Box3D.JointDrive UnityJointPulls(UnityJointSprung sprung)
                        {
                            if (!sprung.use)
                            {
                                return Box3D.JointDrive { };
                            }
                            return Box3D.JointDrive { stiffness = UnityJointPull(sprung.spring), damping = UnityJointPull(sprung.damper), acceleration = sprung.acceleration };
                        }

                        // How long a SpringJoint's distance joint is: Max Distance and its Tolerance, where PhysX's starts to pull,
                        // no shorter than the least the package takes and no longer than the most, 1e12
                        float UnitySpringLength(UnityJointSprung sprung)
                        {
                            return Math.Min(Math.Max(Math.Max(UnityJointNumber(sprung.maxDistance), 0) + Math.Max(UnityJointNumber(sprung.tolerance), 0), 0.005), 1e12);
                        }

                        // ...and the most it pushes: nothing, where it only pulls (under Min Distance less its Tolerance, PhysX's
                        // pushes, which the simulation's doesn't), as purr unity makes a scene's
                        float UnitySpringUpper(UnityJointSprung sprung)
                        {
                            float tolerance = Math.Max(UnityJointNumber(sprung.tolerance), 0);
                            float high = Math.Max(UnityJointNumber(sprung.maxDistance), 0) + tolerance;
                            float low = Math.Max(UnityJointNumber(sprung.minDistance), 0) - tolerance;
                            return low < high ? 0 : 1e12;
                        }

                        // A joint's spring as Unity has it, set, and what of it the joint itself has: how it pulls, a hinge's
                        // target and how long a SpringJoint is. The numbers now where it has them, and at the end of the tick
                        // where it hasn't (a scene's hinge where no code reached a spring when the game was built)
                        void UnityJointSprungSet(mut World world, Entity joint, UnityJointSprung sprung)
                        {
                            if (world.Has<UnityJointSprung>(joint))
                            {
                                world.Set<UnityJointSprung>(joint, sprung);
                            }
                            else
                            {
                                joint.Add(sprung);
                            }
                            UnityJointDriveSet(world, joint, UnityJointPulls(sprung));
                            if (world.Has<Box3D.RevoluteJoint>(joint))
                            {
                                world.Edit<Box3D.RevoluteJoint>(joint, hinge)
                                {
                                    hinge.targetAngle = UnityJointAngle(sprung.targetPosition);
                                }
                            }
                            else if (world.Has<Box3D.DistanceJoint>(joint))
                            {
                                world.Edit<Box3D.DistanceJoint>(joint, spring)
                                {
                                    spring.length = UnitySpringLength(sprung);
                                    spring.upperSpringForce = UnitySpringUpper(sprung);
                                }
                            }
                        }

                        """);
                    return name;
                case "UnityHingeUseSpring":
                case "UnityHingeSpring":
                    JointHelper("UnityJointSprung");
                    JointHelper("UnityJointSpring");
                    Use("UnityHingeSpring", "");
                    Use("UnityHingeUseSpring", """
                        // Unity's HingeJoint.useSpring and spring, read: as the code or the scene set them
                        bool UnityHingeUseSpring(World world, Entity joint)
                        {
                            return world.Has<UnityJointSprung>(joint) ? world.Get<UnityJointSprung>(joint).use : world.Has<Box3D.JointDrive>(joint);
                        }

                        UnityJointSpring UnityHingeSpring(World world, Entity joint)
                        {
                            var sprung = world.Get<UnityJointSprung>(joint);
                            return UnityJointSpring { spring = sprung.spring, damper = sprung.damper, targetPosition = sprung.targetPosition };
                        }

                        """);
                    return name;
                case "UnityHingeSetUseSpring":
                case "UnityHingeSetSpring":
                    JointHelper("UnityJointSprung");
                    JointHelper("UnityJointSpring");
                    Use("UnityHingeSetSpring", "");
                    Use("UnityHingeSetUseSpring", """
                        // Unity's HingeJoint.useSpring and spring, set: from the next step
                        void UnityHingeSetUseSpring(mut World world, Entity joint, bool on)
                        {
                            if (!world.Has<Box3D.RevoluteJoint>(joint))
                            {
                                return;
                            }
                            mut var sprung = world.Get<UnityJointSprung>(joint);
                            sprung.use = on;
                            UnityJointSprungSet(world, joint, sprung);
                        }

                        void UnityHingeSetSpring(mut World world, Entity joint, UnityJointSpring spring)
                        {
                            if (!world.Has<Box3D.RevoluteJoint>(joint))
                            {
                                return;
                            }
                            mut var sprung = world.Get<UnityJointSprung>(joint);
                            if (!world.Has<UnityJointSprung>(joint))
                            {
                                sprung.use = world.Has<Box3D.JointDrive>(joint);
                            }
                            sprung.spring = UnityJointKept(spring.spring, sprung.spring);
                            sprung.damper = UnityJointKept(spring.damper, sprung.damper);
                            sprung.targetPosition = UnityJointKept(spring.targetPosition, sprung.targetPosition);
                            UnityJointSprungSet(world, joint, sprung);
                        }

                        """);
                    return name;
                case "UnityHingeSetUseAcceleration":
                    JointHelper("UnityJointSprung");
                    return Use(name, """
                        // Unity's HingeJoint.useAcceleration, set: its spring a stiffness of acceleration, or of force, from the
                        // next step
                        void UnityHingeSetUseAcceleration(mut World world, Entity joint, bool on)
                        {
                            if (!world.Has<Box3D.RevoluteJoint>(joint))
                            {
                                return;
                            }
                            mut var sprung = world.Get<UnityJointSprung>(joint);
                            sprung.acceleration = on;
                            UnityJointSprungSet(world, joint, sprung);
                        }

                        """);
                case "UnitySpringSetSpring":
                case "UnitySpringSetDamper":
                case "UnitySpringSetMinDistance":
                case "UnitySpringSetMaxDistance":
                case "UnitySpringSetTolerance":
                {
                    JointHelper("UnityJointSprung");
                    string field = name.Substring("UnitySpringSet".Length);
                    field = char.ToLowerInvariant(field[0]) + field.Substring(1);
                    return Use(name, $$"""
                        // Unity's SpringJoint.{{field}}, set: from the next step
                        void {{name}}(mut World world, Entity joint, float value)
                        {
                            if (!world.Has<Box3D.DistanceJoint>(joint))
                            {
                                return;
                            }
                            mut var sprung = world.Get<UnityJointSprung>(joint);
                            sprung.{{field}} = UnityJointKept(value, sprung.{{field}});
                            UnityJointSprungSet(world, joint, sprung);
                        }

                        """);
                }
                case "UnityAddSpringJoint":
                    JointHelper("UnityJointMadeHold");
                    JointHelper("UnityJointMadeEnd");
                    JointHelper("UnityJointSprung");
                    return Use(name, """
                        // Unity's AddComponent<SpringJoint>(): made at the end of the tick, pulling its object to its connected body
                        // or the world where the two are further apart than Max Distance and its Tolerance. None where the object
                        // has no body (Unity's would give it a Rigidbody)
                        Entity UnityAddSpringJoint(World world, UnityJointMade made)
                        {
                            if (!world.Has<Box3D.Body>(made.on))
                            {
                                return default;
                            }
                            var held = UnityJointMadeHold(world, made, quaternion.identity, out float3 place);
                            var sprung = UnityJointSprung { use = true, spring = UnityJointKept(made.stiffness, 10), damper = UnityJointKept(made.damper, 0.2), minDistance = UnityJointKept(made.minDistance, 0), maxDistance = UnityJointKept(made.maxDistance, 0), tolerance = UnityJointKept(made.tolerance, 0.025) };
                            var joint = Spawn(Box3D.Body { type = Box3D.BodyType.Static, position = place }, Box3D.DistanceJoint { length = UnitySpringLength(sprung), upperSpringForce = UnitySpringUpper(sprung) }, UnityJointPulls(sprung), sprung);
                            UnityJointMadeEnd(joint, made, held);
                            return joint;
                        }

                        """);
            }
            return JointDriveHelper(name) ?? throw new InvalidOperationException("No joint helper " + name);
        }
    }
}
