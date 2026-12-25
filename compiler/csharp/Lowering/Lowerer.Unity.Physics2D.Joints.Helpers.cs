// What the output holds of the package's 2D joints in simulated code (Unity.Physics2D.Joints): Unity's values as the
// simulation's structs, and the functions that find, read and change a joint, each written once, where the code uses
// it, with those it uses. Every number a game hands one is made one the Box2D package takes (no NaN, nothing past
// 1e12, a length of at least 0.005, the lower limit first), since the package takes a joint away for one it refuses.
// Unity's 2D joints are Box2D 2's, whose body A is the joint's own: the package's `a` is the object's body and `b` the
// connected one, so a hinge's angle is `b`'s turn from `a`'s, as Unity's is.

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The finder of a kind's first joint on an object
        static string Joint2DFinder(string kind) => kind switch
        {
            "HingeJoint2D" => "UnityHingeJoint2DOn",
            "FixedJoint2D" => "UnityFixedJoint2DOn",
            "DistanceJoint2D" => "UnityDistanceJoint2DOn",
            "SpringJoint2D" => "UnitySpringJoint2DOn",
            "SliderJoint2D" => "UnitySliderJoint2DOn",
            "WheelJoint2D" => "UnityWheelJoint2DOn",
            "FrictionJoint2D" => "UnityFrictionJoint2DOn",
            _ => "UnityJoint2DOn",
        };

        // A finder of the first joint on an object whose settings are `settings` (any joint where null), and `also` a
        // test of the joint `child` besides
        static string Joint2DFinderText(string name, string unity, string settings, string also = null) =>
            $"// The first {unity} of an object, Unity's GetComponent<{unity}>(): the first entity under it that holds it by\n" +
            $"// {(settings == null ? "a joint" : settings)} (as purr unity bakes a scene's), or none\n" +
            $"Entity {name}(World world, Entity on)\n" +
            "{\n" +
            "    mut var child = world.FirstChild(on);\n" +
            "    while (child != default)\n" +
            "    {\n" +
            $"        if (world.Has<{settings ?? "Box2D.Joint"}>(child) && world.Has<Box2D.Joint>(child) && world.Get<Box2D.Joint>(child).a == on{also})\n" +
            "        {\n" +
            "            return child;\n" +
            "        }\n" +
            "        child = world.NextSibling(child);\n" +
            "    }\n" +
            "    return default;\n" +
            "}\n";

        // Writes the helper `name`, and those it uses, once: its name
        string Joint2DHelper(string name)
        {
            if (helpers.ContainsKey(name))
                return name;
            switch (name)
            {
                case "UnityHingeJoint2DOn": return Use(name, Joint2DFinderText(name, "HingeJoint2D", "Box2D.RevoluteJoint"), "GetComponent<PurrHingeJoint2D>()");
                case "UnityFixedJoint2DOn": return Use(name, Joint2DFinderText(name, "FixedJoint2D", "Box2D.WeldJoint"), "GetComponent<PurrFixedJoint2D>()");
                case "UnitySliderJoint2DOn": return Use(name, Joint2DFinderText(name, "SliderJoint2D", "Box2D.PrismaticJoint"), "GetComponent<PurrSliderJoint2D>()");
                case "UnityWheelJoint2DOn": return Use(name, Joint2DFinderText(name, "WheelJoint2D", "Box2D.WheelJoint"), "GetComponent<PurrWheelJoint2D>()");
                case "UnityFrictionJoint2DOn": return Use(name, Joint2DFinderText(name, "FrictionJoint2D", "Box2D.MotorJoint"), "GetComponent<PurrFrictionJoint2D>()");
                case "UnityJoint2DOn": return Use(name, Joint2DFinderText(name, "Joint2D", null), "GetComponent<PurrJoint2D>()");
                case "UnityDistanceJoint2DOn":
                    Joint2DHelper("UnityJoint2DSprung");
                    return Use(name, Joint2DFinderText(name, "DistanceJoint2D", "Box2D.DistanceJoint", " && !UnityJoint2DSprung(world, child)"), "GetComponent<PurrDistanceJoint2D>()");
                case "UnitySpringJoint2DOn":
                    Joint2DHelper("UnityJoint2DSprung");
                    return Use(name, Joint2DFinderText(name, "SpringJoint2D", "Box2D.DistanceJoint", " && UnityJoint2DSprung(world, child)"), "GetComponent<PurrSpringJoint2D>()");
                case "UnityJoint2DSprung": return Use(name, """
                    // Whether a Box2D distance joint is a SpringJoint2D's: on its spring, and no rope (a DistanceJoint2D's Max
                    // Distance Only is a spring of nothing between its limits). A spring of no frequency holds its length
                    // between limits that are one
                    bool UnityJoint2DSprung(World world, Entity joint)
                    {
                        var distance = world.Get<Box2D.DistanceJoint>(joint);
                        return distance.enableSpring && !(distance.enableLimit && distance.minLength < distance.maxLength);
                    }

                    """);

                // ---- Unity's values ----
                case "UnityJointMotor2D": return Use(name, """
                    // Unity's JointMotor2D: the speed it drives to (degrees a second of a hinge's and a wheel's, meters a second
                    // of a slider's) by up to `maxMotorTorque` (newtons of a slider's)
                    struct UnityJointMotor2D
                    {
                        float motorSpeed;
                        float maxMotorTorque;
                    }

                    """);
                case "UnityJointAngleLimits2D": return Use(name, """
                    // Unity's JointAngleLimits2D, a hinge's: degrees
                    struct UnityJointAngleLimits2D
                    {
                        float min;
                        float max;
                    }

                    """);
                case "UnityJointTranslationLimits2D": return Use(name, """
                    // Unity's JointTranslationLimits2D, a slider's: meters
                    struct UnityJointTranslationLimits2D
                    {
                        float min;
                        float max;
                    }

                    """);
                case "UnityJointSuspension2D": return Use(name, """
                    // Unity's JointSuspension2D, a wheel's: its spring's damping ratio and hertz, and its line's angle in degrees
                    struct UnityJointSuspension2D
                    {
                        float dampingRatio;
                        float frequency;
                        float angle;
                    }

                    """);

                // ---- Numbers held ----
                case "UnityJoint2DNumber": return Use(name, """
                    // A number given a 2D joint, as the package takes one: NaN keeps `had`, and past 1e12 either way is 1e12
                    float UnityJoint2DNumber(float x, float had)
                    {
                        return Math.Abs(x) <= 1e12 ? x : x > 0 ? 1e12 : x < 0 ? -1e12 : had;
                    }

                    """);
                case "UnityJoint2DPositive": return Use(name, """
                    // ...and one that is none below 0 (a force, a frequency, a damping ratio)
                    float UnityJoint2DPositive(float x, float had)
                    {
                        return x >= 0 ? Math.Min(x, 1e12) : x < 0 ? 0 : had;
                    }

                    """);
                case "UnityJoint2DLength": return Use(name, """
                    // ...and a length, at least 0.005 as Unity's
                    float UnityJoint2DLength(float x, float had)
                    {
                        return x >= 0.005 ? Math.Min(x, 1e12) : x < 0.005 ? 0.005 : had;
                    }

                    """);
                case "UnityJoint2DWrap": return Use(name, """
                    // An angle in radians as one from -pi to pi
                    float UnityJoint2DWrap(float radians)
                    {
                        return Math.Atan2(Math.Sin(radians), Math.Cos(radians));
                    }

                    """);
                case "UnityJoint2DTurned": return Use(name, """
                    // A vector turned by an angle in radians
                    float2 UnityJoint2DTurned(float angle, float2 v)
                    {
                        float c = Math.Cos(angle);
                        float s = Math.Sin(angle);
                        return float2(c * v.x - s * v.y, s * v.x + c * v.y);
                    }

                    """);

                // ---- Read ----
                case "UnityJoint2DObject": return Use(name, """
                    // The object a 2D joint is on (Unity's joint.gameObject): its Box2D joint's `a`
                    Entity UnityJoint2DObject(World world, Entity joint)
                    {
                        return world.Get<Box2D.Joint>(joint).a;
                    }

                    """);
                case "UnityJoint2DConnected": return Use(name, """
                    // Unity's joint.connectedBody: the body it holds its object to, or none for the world (a joint to its own
                    // static body)
                    Entity<Box2D.Body> UnityJoint2DConnected(World world, Entity joint)
                    {
                        var held = world.Get<Box2D.Joint>(joint);
                        if (held.b == joint)
                        {
                            return default;
                        }
                        return Entity<Box2D.Body>(held.b);
                    }

                    """);
                case "UnityJoint2DBreakForce":
                case "UnityJoint2DBreakTorque":
                    Use("UnityJoint2DBreakTorque", "");
                    Use("UnityJoint2DBreakForce", """
                        // Unity's joint.breakForce and breakTorque: Infinity (the largest float, as Mathf.Infinity is in the
                        // simulation's code) where it doesn't break
                        float UnityJoint2DBreakForce(World world, Entity joint)
                        {
                            if (world.TryGet<Box2D.Breakable>(joint, out var breakable))
                            {
                                return breakable.breakForce;
                            }
                            return 3.4028235E+38;
                        }

                        float UnityJoint2DBreakTorque(World world, Entity joint)
                        {
                            if (world.TryGet<Box2D.Breakable>(joint, out var breakable))
                            {
                                return breakable.breakTorque;
                            }
                            return 3.4028235E+38;
                        }

                        """);
                    return name;
                case "UnityJoint2DAngle":
                    Joint2DHelper("UnityJoint2DWrap");
                    return Use(name, """
                        // Unity's HingeJoint2D.jointAngle: how far the connected end has turned from the object's since the joint
                        // was made, in degrees from -180 to 180 (Box2D's hinge doesn't count turns)
                        float UnityJoint2DAngle(World world, Entity joint)
                        {
                            var held = world.Get<Box2D.Joint>(joint);
                            float a = world.Get<Box2D.Body>(held.a).angle + held.angleA;
                            float b = world.Get<Box2D.Body>(held.b).angle + held.angleB;
                            return Math.Degrees(UnityJoint2DWrap(b - a));
                        }

                        """);
                case "UnityWheel2DAngle":
                    Joint2DHelper("UnityJoint2DWrap");
                    return Use(name, """
                        // Unity's WheelJoint2D.jointAngle: the connected body's turn from the object's body's, in degrees from
                        // -180 to 180
                        float UnityWheel2DAngle(World world, Entity joint)
                        {
                            var held = world.Get<Box2D.Joint>(joint);
                            return Math.Degrees(UnityJoint2DWrap(world.Get<Box2D.Body>(held.b).angle - world.Get<Box2D.Body>(held.a).angle));
                        }

                        """);
                case "UnityJoint2DSpeed": return Use(name, """
                    // Unity's jointSpeed of a hinge and a wheel: how fast the connected body turns against the object's, in
                    // degrees a second
                    float UnityJoint2DSpeed(World world, Entity joint)
                    {
                        var held = world.Get<Box2D.Joint>(joint);
                        return Math.Degrees(world.Get<Box2D.Body>(held.b).spin - world.Get<Box2D.Body>(held.a).spin);
                    }

                    """);
                case "UnityJoint2DReference":
                    Joint2DHelper("UnityJoint2DWrap");
                    return Use(name, """
                        // Unity's referenceAngle: the connected body's turn from the object's as the joint was made, in degrees
                        float UnityJoint2DReference(World world, Entity joint)
                        {
                            var held = world.Get<Box2D.Joint>(joint);
                            return Math.Degrees(UnityJoint2DWrap(held.angleA - held.angleB));
                        }

                        """);
                case "UnityJoint2DTranslation":
                    Joint2DHelper("UnityJoint2DTurned");
                    return Use(name, """
                        // Unity's jointTranslation of a slider and a wheel: how far the connected end is along the joint's line
                        // from the object's, in meters
                        float UnityJoint2DTranslation(World world, Entity joint)
                        {
                            var held = world.Get<Box2D.Joint>(joint);
                            var bodyA = world.Get<Box2D.Body>(held.a);
                            var bodyB = world.Get<Box2D.Body>(held.b);
                            float2 d = bodyB.position + UnityJoint2DTurned(bodyB.angle, held.anchorB) - bodyA.position - UnityJoint2DTurned(bodyA.angle, held.anchorA);
                            return Math.Dot(d, UnityJoint2DTurned(bodyA.angle + held.angleA, float2(1, 0)));
                        }

                        """);
                case "UnityJoint2DLinearSpeed":
                    Joint2DHelper("UnityJoint2DTurned");
                    return Use(name, """
                        // Unity's jointSpeed of a slider (a wheel's jointLinearSpeed): how fast the connected end goes along the
                        // joint's line from the object's, in meters a second, as Box2D works it out
                        float UnityJoint2DLinearSpeed(World world, Entity joint)
                        {
                            var held = world.Get<Box2D.Joint>(joint);
                            var bodyA = world.Get<Box2D.Body>(held.a);
                            var bodyB = world.Get<Box2D.Body>(held.b);
                            float2 rA = UnityJoint2DTurned(bodyA.angle, held.anchorA);
                            float2 rB = UnityJoint2DTurned(bodyB.angle, held.anchorB);
                            float2 d = bodyB.position + rB - bodyA.position - rA;
                            float2 axis = UnityJoint2DTurned(bodyA.angle + held.angleA, float2(1, 0));
                            float2 vA = bodyA.velocity + float2(-bodyA.spin * rA.y, bodyA.spin * rA.x);
                            float2 vB = bodyB.velocity + float2(-bodyB.spin * rB.y, bodyB.spin * rB.x);
                            return Math.Dot(d, float2(-bodyA.spin * axis.y, bodyA.spin * axis.x)) + Math.Dot(axis, vB - vA);
                        }

                        """);
                case "UnityHinge2DMotor":
                    Joint2DHelper("UnityJointMotor2D");
                    return Use(name, """
                        // Unity's HingeJoint2D.motor: degrees a second, by up to its torque
                        UnityJointMotor2D UnityHinge2DMotor(World world, Entity joint)
                        {
                            var hinge = world.Get<Box2D.RevoluteJoint>(joint);
                            return UnityJointMotor2D { motorSpeed = Math.Degrees(hinge.motorSpeed), maxMotorTorque = hinge.maxMotorTorque };
                        }

                        """);
                case "UnityHinge2DLimits":
                    Joint2DHelper("UnityJointAngleLimits2D");
                    return Use(name, """
                        // Unity's HingeJoint2D.limits: degrees
                        UnityJointAngleLimits2D UnityHinge2DLimits(World world, Entity joint)
                        {
                            var hinge = world.Get<Box2D.RevoluteJoint>(joint);
                            return UnityJointAngleLimits2D { min = Math.Degrees(hinge.lowerAngle), max = Math.Degrees(hinge.upperAngle) };
                        }

                        """);
                case "UnitySlider2DMotor":
                    Joint2DHelper("UnityJointMotor2D");
                    return Use(name, """
                        // Unity's SliderJoint2D.motor: meters a second, by up to its force
                        UnityJointMotor2D UnitySlider2DMotor(World world, Entity joint)
                        {
                            var slider = world.Get<Box2D.PrismaticJoint>(joint);
                            return UnityJointMotor2D { motorSpeed = slider.motorSpeed, maxMotorTorque = slider.maxMotorForce };
                        }

                        """);
                case "UnitySlider2DLimits":
                    Joint2DHelper("UnityJointTranslationLimits2D");
                    return Use(name, """
                        // Unity's SliderJoint2D.limits: meters
                        UnityJointTranslationLimits2D UnitySlider2DLimits(World world, Entity joint)
                        {
                            var slider = world.Get<Box2D.PrismaticJoint>(joint);
                            return UnityJointTranslationLimits2D { min = slider.lowerTranslation, max = slider.upperTranslation };
                        }

                        """);
                case "UnityWheel2DMotor":
                    Joint2DHelper("UnityJointMotor2D");
                    return Use(name, """
                        // Unity's WheelJoint2D.motor: degrees a second, by up to its torque
                        UnityJointMotor2D UnityWheel2DMotor(World world, Entity joint)
                        {
                            var wheel = world.Get<Box2D.WheelJoint>(joint);
                            return UnityJointMotor2D { motorSpeed = Math.Degrees(wheel.motorSpeed), maxMotorTorque = wheel.maxMotorTorque };
                        }

                        """);
                case "UnityWheel2DSuspension":
                    Joint2DHelper("UnityJointSuspension2D");
                    return Use(name, """
                        // Unity's WheelJoint2D.suspension: its spring (a frequency of 0 where it's off) and its line's angle in
                        // degrees, on the object's body
                        UnityJointSuspension2D UnityWheel2DSuspension(World world, Entity joint)
                        {
                            var wheel = world.Get<Box2D.WheelJoint>(joint);
                            float frequency = wheel.enableSpring ? wheel.hertz : 0;
                            return UnityJointSuspension2D { dampingRatio = wheel.dampingRatio, frequency = frequency, angle = Math.Degrees(world.Get<Box2D.Joint>(joint).angleA) };
                        }

                        """);
                case "UnityDistance2DRope": return Use(name, """
                    // Unity's DistanceJoint2D.maxDistanceOnly: a rope, no further apart than its distance and slack nearer
                    bool UnityDistance2DRope(World world, Entity joint)
                    {
                        var distance = world.Get<Box2D.DistanceJoint>(joint);
                        return distance.enableSpring && distance.enableLimit && distance.minLength < distance.maxLength;
                    }

                    """);

                // ---- Set ----
                case "UnityJoint2DConnect":
                    Joint2DHelper("UnityJoint2DTurned");
                    return Use(name, """
                        // Unity's joint.connectedBody, set: the joint holds its object to that body from where the two are now, its
                        // angle counting from here; to none, the object's own or one destroyed, to the world where the joint has a
                        // static body of its own (one purr unity baked to the world): one baked to a body has none, and stays
                        void UnityJoint2DConnect(mut World world, Entity joint, Entity body)
                        {
                            if (!world.Has<Box2D.Joint>(joint))
                            {
                                return;
                            }
                            var held = world.Get<Box2D.Joint>(joint);
                            mut Entity to = joint;
                            if (body != held.a && body != joint && world.Has<Box2D.Body>(body))
                            {
                                to = body;
                            }
                            else if (!world.Has<Box2D.Body>(joint))
                            {
                                return;
                            }
                            if (to == held.b)
                            {
                                return;
                            }
                            var bodyA = world.Get<Box2D.Body>(held.a);
                            float turned = bodyA.angle + held.angleA;
                            float2 point = bodyA.position + UnityJoint2DTurned(bodyA.angle, held.anchorA);
                            if (to == joint)
                            {
                                world.Edit<Box2D.Body>(joint, own)
                                {
                                    own.position = point;
                                    own.angle = 0;
                                }
                                world.Edit<Box2D.Joint>(joint, changed)
                                {
                                    changed.b = joint;
                                    changed.anchorB = float2(0, 0);
                                    changed.angleB = turned;
                                }
                                return;
                            }
                            var bodyB = world.Get<Box2D.Body>(to);
                            float2 there = UnityJoint2DTurned(-bodyB.angle, point - bodyB.position);
                            world.Edit<Box2D.Joint>(joint, changed)
                            {
                                changed.b = to;
                                changed.anchorB = there;
                                changed.angleB = turned - bodyB.angle;
                            }
                        }

                        """);
                case "UnityJoint2DSetCollision": return Use(name, """
                    // Unity's joint.enableCollision, set: whether the two bodies it holds meet
                    void UnityJoint2DSetCollision(mut World world, Entity joint, bool collide)
                    {
                        world.Edit<Box2D.Joint>(joint, changed)
                        {
                            changed.collideConnected = collide;
                        }
                    }

                    """);
                case "UnityJoint2DSetEnabled": return Use(name, """
                    // Unity's joint.enabled, set: a joint turned off holds nothing, and holds again from where its bodies are
                    void UnityJoint2DSetEnabled(mut World world, Entity joint, bool on)
                    {
                        world.Edit<Box2D.Joint>(joint, changed)
                        {
                            changed.enabled = on;
                        }
                    }

                    """);
                case "UnityJoint2DSetBreakForce":
                case "UnityJoint2DSetBreakTorque":
                    Use("UnityJoint2DSetBreakTorque", "");
                    Use("UnityJoint2DSetBreakForce", """
                        // Unity's joint.breakForce and breakTorque, set: what the joint holds by past which it breaks, from the
                        // next step (Box2D.Breakable, added where it hadn't one); none below 0, and NaN keeps what it was
                        void UnityJoint2DSetBreakForce(mut World world, Entity joint, float force)
                        {
                            if (world.Has<Box2D.Breakable>(joint))
                            {
                                world.Edit<Box2D.Breakable>(joint, breakable)
                                {
                                    breakable.breakForce = force >= 0 ? force : force < 0 ? 0 : breakable.breakForce;
                                }
                            }
                            else if (world.Has<Box2D.Joint>(joint) && force == force)
                            {
                                joint.Add(Box2D.Breakable { breakForce = Math.Max(force, 0) });
                            }
                        }

                        void UnityJoint2DSetBreakTorque(mut World world, Entity joint, float torque)
                        {
                            if (world.Has<Box2D.Breakable>(joint))
                            {
                                world.Edit<Box2D.Breakable>(joint, breakable)
                                {
                                    breakable.breakTorque = torque >= 0 ? torque : torque < 0 ? 0 : breakable.breakTorque;
                                }
                            }
                            else if (world.Has<Box2D.Joint>(joint) && torque == torque)
                            {
                                joint.Add(Box2D.Breakable { breakTorque = Math.Max(torque, 0) });
                            }
                        }

                        """);
                    return name;
                case "UnityHinge2DSetUseMotor": return Use(name, """
                    // Unity's HingeJoint2D.useMotor, set
                    void UnityHinge2DSetUseMotor(mut World world, Entity joint, bool on)
                    {
                        world.Edit<Box2D.RevoluteJoint>(joint, hinge)
                        {
                            hinge.enableMotor = on;
                        }
                    }

                    """);
                case "UnityHinge2DSetUseLimits": return Use(name, """
                    // Unity's HingeJoint2D.useLimits, set
                    void UnityHinge2DSetUseLimits(mut World world, Entity joint, bool on)
                    {
                        world.Edit<Box2D.RevoluteJoint>(joint, hinge)
                        {
                            hinge.enableLimit = on;
                        }
                    }

                    """);
                case "UnityHinge2DSetMotor":
                    Joint2DHelper("UnityJointMotor2D");
                    JointHelper("UnityJointSpeed");
                    Joint2DHelper("UnityJoint2DPositive");
                    return Use(name, """
                        // Unity's HingeJoint2D.motor, set: the speed it drives to, degrees a second, by a torque up to its most
                        void UnityHinge2DSetMotor(mut World world, Entity joint, UnityJointMotor2D motor)
                        {
                            world.Edit<Box2D.RevoluteJoint>(joint, hinge)
                            {
                                hinge.motorSpeed = UnityJointSpeed(motor.motorSpeed, hinge.motorSpeed);
                                hinge.maxMotorTorque = UnityJoint2DPositive(motor.maxMotorTorque, hinge.maxMotorTorque);
                            }
                        }

                        """);
                case "UnityHinge2DSetLimits":
                    Joint2DHelper("UnityJointAngleLimits2D");
                    JointHelper("UnityJointAngle");
                    return Use(name, """
                        // Unity's HingeJoint2D.limits, set: degrees, as far as 178.2 either way, the lower first
                        void UnityHinge2DSetLimits(mut World world, Entity joint, UnityJointAngleLimits2D limits)
                        {
                            float low = UnityJointAngle(limits.min);
                            float high = UnityJointAngle(limits.max);
                            world.Edit<Box2D.RevoluteJoint>(joint, hinge)
                            {
                                hinge.lowerAngle = Math.Min(low, high);
                                hinge.upperAngle = Math.Max(low, high);
                            }
                        }

                        """);
                case "UnitySlider2DSetUseMotor": return Use(name, """
                    // Unity's SliderJoint2D.useMotor, set
                    void UnitySlider2DSetUseMotor(mut World world, Entity joint, bool on)
                    {
                        world.Edit<Box2D.PrismaticJoint>(joint, slider)
                        {
                            slider.enableMotor = on;
                        }
                    }

                    """);
                case "UnitySlider2DSetUseLimits": return Use(name, """
                    // Unity's SliderJoint2D.useLimits, set
                    void UnitySlider2DSetUseLimits(mut World world, Entity joint, bool on)
                    {
                        world.Edit<Box2D.PrismaticJoint>(joint, slider)
                        {
                            slider.enableLimit = on;
                        }
                    }

                    """);
                case "UnitySlider2DSetMotor":
                    Joint2DHelper("UnityJointMotor2D");
                    Joint2DHelper("UnityJoint2DNumber");
                    Joint2DHelper("UnityJoint2DPositive");
                    return Use(name, """
                        // Unity's SliderJoint2D.motor, set: meters a second, by a force up to its most
                        void UnitySlider2DSetMotor(mut World world, Entity joint, UnityJointMotor2D motor)
                        {
                            world.Edit<Box2D.PrismaticJoint>(joint, slider)
                            {
                                slider.motorSpeed = UnityJoint2DNumber(motor.motorSpeed, slider.motorSpeed);
                                slider.maxMotorForce = UnityJoint2DPositive(motor.maxMotorTorque, slider.maxMotorForce);
                            }
                        }

                        """);
                case "UnitySlider2DSetLimits":
                    Joint2DHelper("UnityJointTranslationLimits2D");
                    Joint2DHelper("UnityJoint2DNumber");
                    return Use(name, """
                        // Unity's SliderJoint2D.limits, set: meters, the lower first
                        void UnitySlider2DSetLimits(mut World world, Entity joint, UnityJointTranslationLimits2D limits)
                        {
                            float low = UnityJoint2DNumber(limits.min, 0);
                            float high = UnityJoint2DNumber(limits.max, 0);
                            world.Edit<Box2D.PrismaticJoint>(joint, slider)
                            {
                                slider.lowerTranslation = Math.Min(low, high);
                                slider.upperTranslation = Math.Max(low, high);
                            }
                        }

                        """);
                case "UnityWheel2DSetUseMotor": return Use(name, """
                    // Unity's WheelJoint2D.useMotor, set
                    void UnityWheel2DSetUseMotor(mut World world, Entity joint, bool on)
                    {
                        world.Edit<Box2D.WheelJoint>(joint, wheel)
                        {
                            wheel.enableMotor = on;
                        }
                    }

                    """);
                case "UnityWheel2DSetMotor":
                    Joint2DHelper("UnityJointMotor2D");
                    JointHelper("UnityJointSpeed");
                    Joint2DHelper("UnityJoint2DPositive");
                    return Use(name, """
                        // Unity's WheelJoint2D.motor, set: degrees a second, by a torque up to its most
                        void UnityWheel2DSetMotor(mut World world, Entity joint, UnityJointMotor2D motor)
                        {
                            world.Edit<Box2D.WheelJoint>(joint, wheel)
                            {
                                wheel.motorSpeed = UnityJointSpeed(motor.motorSpeed, wheel.motorSpeed);
                                wheel.maxMotorTorque = UnityJoint2DPositive(motor.maxMotorTorque, wheel.maxMotorTorque);
                            }
                        }

                        """);
                case "UnityWheel2DSetSuspension":
                    Joint2DHelper("UnityJointSuspension2D");
                    Joint2DHelper("UnityJoint2DPositive");
                    Joint2DHelper("UnityJoint2DWrap");
                    return Use(name, """
                        // Unity's WheelJoint2D.suspension, set: its spring (off at a frequency of 0, free along its line) and its
                        // line's angle on the object's body, in degrees
                        void UnityWheel2DSetSuspension(mut World world, Entity joint, UnityJointSuspension2D suspension)
                        {
                            world.Edit<Box2D.WheelJoint>(joint, wheel)
                            {
                                wheel.hertz = UnityJoint2DPositive(suspension.frequency, wheel.hertz);
                                wheel.enableSpring = wheel.hertz > 0;
                                wheel.dampingRatio = UnityJoint2DPositive(suspension.dampingRatio, wheel.dampingRatio);
                            }
                            if (Math.Abs(suspension.angle) <= 1e12)
                            {
                                world.Edit<Box2D.Joint>(joint, held)
                                {
                                    held.angleA = UnityJoint2DWrap(Math.Radians(suspension.angle));
                                }
                            }
                        }

                        """);
                case "UnityDistance2DSetDistance":
                    Joint2DHelper("UnityJoint2DLength");
                    return Use(name, """
                        // Unity's DistanceJoint2D.distance, set: a rope's longest too
                        void UnityDistance2DSetDistance(mut World world, Entity joint, float length)
                        {
                            world.Edit<Box2D.DistanceJoint>(joint, distance)
                            {
                                distance.length = UnityJoint2DLength(length, distance.length);
                                if (distance.enableLimit)
                                {
                                    distance.maxLength = distance.length;
                                }
                            }
                        }

                        """);
                case "UnityDistance2DSetRope": return Use(name, """
                    // Unity's DistanceJoint2D.maxDistanceOnly, set: a rope, a spring of nothing between no length and its
                    // distance, or a rod of its distance
                    void UnityDistance2DSetRope(mut World world, Entity joint, bool rope)
                    {
                        world.Edit<Box2D.DistanceJoint>(joint, distance)
                        {
                            distance.enableSpring = rope;
                            distance.enableLimit = rope;
                            distance.hertz = 0;
                            distance.minLength = 0;
                            distance.maxLength = rope ? distance.length : 1e6;
                        }
                    }

                    """);
                case "UnitySpring2DSetDistance":
                    Joint2DHelper("UnityJoint2DLength");
                    return Use(name, """
                        // Unity's SpringJoint2D.distance, set: where the spring rests (a spring of no frequency holds it)
                        void UnitySpring2DSetDistance(mut World world, Entity joint, float length)
                        {
                            world.Edit<Box2D.DistanceJoint>(joint, distance)
                            {
                                distance.length = UnityJoint2DLength(length, distance.length);
                                if (distance.enableLimit)
                                {
                                    distance.minLength = distance.length;
                                    distance.maxLength = distance.length;
                                }
                            }
                        }

                        """);
                case "UnitySpring2DSetFrequency":
                    Joint2DHelper("UnityJoint2DPositive");
                    return Use(name, """
                        // Unity's SpringJoint2D.frequency, set: hertz, and a frequency of 0 holds the distance, as Unity's
                        void UnitySpring2DSetFrequency(mut World world, Entity joint, float frequency)
                        {
                            world.Edit<Box2D.DistanceJoint>(joint, distance)
                            {
                                distance.hertz = UnityJoint2DPositive(frequency, distance.hertz);
                                distance.enableSpring = true;
                                distance.enableLimit = distance.hertz == 0;
                                distance.minLength = distance.hertz == 0 ? distance.length : 0;
                                distance.maxLength = distance.hertz == 0 ? distance.length : 1e6;
                            }
                        }

                        """);
                case "UnitySpring2DSetDampingRatio":
                    Joint2DHelper("UnityJoint2DPositive");
                    return Use(name, """
                        // Unity's SpringJoint2D.dampingRatio, set
                        void UnitySpring2DSetDampingRatio(mut World world, Entity joint, float ratio)
                        {
                            world.Edit<Box2D.DistanceJoint>(joint, distance)
                            {
                                distance.dampingRatio = UnityJoint2DPositive(ratio, distance.dampingRatio);
                            }
                        }

                        """);
                case "UnityFixed2DSetFrequency":
                    Joint2DHelper("UnityJoint2DPositive");
                    return Use(name, """
                        // Unity's FixedJoint2D.frequency, set: how softly it holds its turn, as Box2D's weld does (0 is hard)
                        void UnityFixed2DSetFrequency(mut World world, Entity joint, float frequency)
                        {
                            world.Edit<Box2D.WeldJoint>(joint, weld)
                            {
                                weld.angularHertz = UnityJoint2DPositive(frequency, weld.angularHertz);
                            }
                        }

                        """);
                case "UnityFixed2DSetDampingRatio":
                    Joint2DHelper("UnityJoint2DPositive");
                    return Use(name, """
                        // Unity's FixedJoint2D.dampingRatio, set
                        void UnityFixed2DSetDampingRatio(mut World world, Entity joint, float ratio)
                        {
                            world.Edit<Box2D.WeldJoint>(joint, weld)
                            {
                                weld.angularDampingRatio = UnityJoint2DPositive(ratio, weld.angularDampingRatio);
                            }
                        }

                        """);
                case "UnityFriction2DSetForce":
                    Joint2DHelper("UnityJoint2DPositive");
                    return Use(name, """
                        // Unity's FrictionJoint2D.maxForce, set: newtons that slow its body's going
                        void UnityFriction2DSetForce(mut World world, Entity joint, float force)
                        {
                            world.Edit<Box2D.MotorJoint>(joint, friction)
                            {
                                friction.maxVelocityForce = UnityJoint2DPositive(force, friction.maxVelocityForce);
                            }
                        }

                        """);
                case "UnityFriction2DSetTorque":
                    Joint2DHelper("UnityJoint2DPositive");
                    return Use(name, """
                        // Unity's FrictionJoint2D.maxTorque, set: newton meters that slow its body's turning
                        void UnityFriction2DSetTorque(mut World world, Entity joint, float torque)
                        {
                            world.Edit<Box2D.MotorJoint>(joint, friction)
                            {
                                friction.maxVelocityTorque = UnityJoint2DPositive(torque, friction.maxVelocityTorque);
                            }
                        }

                        """);
            }
            throw new System.InvalidOperationException("no 2D joint helper " + name);
        }
    }
}
