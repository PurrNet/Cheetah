// A ConfigurableJoint's drives in simulated code: its targets (`targetRotation`,
// `targetPosition`, `targetVelocity`, `targetAngularVelocity`), its six JointDrives and its rotationDriveMode, read and
// set. purr unity joins a ConfigurableJoint by its motions as a hinge, a slider or a ball joint (compiler/cli/
// unity_joints.inc, joint_configurable), whose drive is the package's beside it (Box3D.JointDrive): where the game's code
// reaches a drive (the facts' "jointsDriven") it gives every ConfigurableJoint Unity's numbers of its drives
// (UnityJointDriven) too, which the code reads back, and sets with the package's (UnityJointDrivenSet).

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The members of a ConfigurableJoint the code reaches, each UnityJointDriven's field of the same name, but
        // rotationDriveMode's (`mode`)
        static readonly string[] JointDriveMembers =
        {
            "targetRotation", "targetPosition", "targetVelocity", "targetAngularVelocity", "rotationDriveMode",
            "xDrive", "yDrive", "zDrive", "angularXDrive", "angularYZDrive", "slerpDrive",
        };

        static bool IsJointDriveMember(string key) =>
            key.StartsWith("ConfigurableJoint.", StringComparison.Ordinal) && Array.IndexOf(JointDriveMembers, key.Substring("ConfigurableJoint.".Length)) >= 0;

        // `joint.targetRotation` read: Unity's number of it, as the code or the scene set it (none on a joint that isn't a
        // ConfigurableJoint)
        string JointDriveRead(string member, string world, string joint) =>
            JointHelper("UnityJointDrivenOf") + "(" + world + ", " + joint + ")." + (member == "rotationDriveMode" ? "mode" : member);

        // ...and set: the helper that sets it
        static string JointDriveSetter(string member) => "UnityConfigurableSet" + char.ToUpperInvariant(member[0]) + member.Substring(1);

        // Its code reads or sets a ConfigurableJoint's drive: purr unity gives every ConfigurableJoint Unity's numbers of
        // its drives (UnityJointDriven)
        bool? jointsDriven;

        bool JointsDriven() => jointsDriven ??= NamesConfigurableMember(JointDriveMembers);

        bool NamesConfigurableMember(string[] names)
        {
            foreach (var tree in GameTrees(names))
            {
                var m = ModelOf(tree);
                foreach (var name in tree.All<IdentifierNameSyntax>())
                    if (Array.IndexOf(names, name.Identifier.ValueText) >= 0 && m.GetSymbolInfo(name).Symbol is IPropertySymbol p
                        && p.ContainingType != null && PhysicsName(p.ContainingType) == "ConfigurableJoint" && IsUnityJoint(p.ContainingType))
                        return true;
            }
            return false;
        }

        // The drives' helpers, or null for a name that isn't one
        string JointDriveHelper(string name)
        {
            if (name == "UnityJointDrivenOf" || name.StartsWith("UnityConfigurableSet", StringComparison.Ordinal))
            {
                JointHelper("UnityJointDriven");
                Use("UnityJointDrivenOf", "");
                var setters = new StringBuilder();
                foreach (var member in JointDriveMembers)
                {
                    string setter = JointDriveSetter(member), field = member == "rotationDriveMode" ? "mode" : member;
                    string type = member == "targetRotation" ? "quaternion" : member == "rotationDriveMode" ? "int" : member.EndsWith("Drive", StringComparison.Ordinal) ? "UnityJointDrive" : "float3";
                    string repair = member == "targetRotation" ? $"UnityDriveTurn(value, driven.{field})" : member == "rotationDriveMode" ? "value == 1 ? 1 : 0"
                        : type == "UnityJointDrive" ? $"UnityDriveOf(value, driven.{field})" : $"UnityDriveVector(value, driven.{field})";
                    Use(setter, "");
                    setters.Append($"void {setter}(mut World world, Entity joint, {type} value)\n{{\n    if (!world.Has<UnityJointDriven>(joint))\n    {{\n        return;\n    }}\n" +
                                   $"    mut var driven = world.Get<UnityJointDriven>(joint);\n    driven.{field} = {repair};\n    UnityJointDrivenSet(world, joint, driven);\n}}\n\n");
                }
                Use("UnityJointDrivenOf", """
                    // A ConfigurableJoint's drives as Unity has them, read: as the code or the scene set them. A joint that isn't a
                    // ConfigurableJoint has none: Unity's defaults
                    UnityJointDriven UnityJointDrivenOf(World world, Entity joint)
                    {
                        return world.Has<UnityJointDriven>(joint) ? world.Get<UnityJointDriven>(joint) : UnityJointDriven { };
                    }

                    // ...and set, each, of a ConfigurableJoint, from the next step (UnityJointDrivenSet). The numbers held as
                    // the simulation's joints hold them: a NaN keeps the number the joint had, a target's part is held to a
                    // million either way, a turn that isn't one keeps the joint's, a drive's spring, damper and force below 0
                    // are none and an infinity the largest float, a rotationDriveMode not Slerp XYAndZ

                    """ + setters.ToString());
                return name;
            }
            if (name != "UnityJointDriven")
                return null;
            JointHelper("UnityJointDrive");
            JointHelper("UnityJointDriveSet");
            return Use(name, """
                // Unity's drives of a ConfigurableJoint, as Unity has them: its rotationDriveMode (0 X and YZ, 1 Slerp), each
                // JointDrive and its targets, which of its axes the simulation's joint turns about or slides along (0 Unity's
                // X, its Axis; 1 Y; 2 Z) and its Swap Bodies; each drive Unity's default, a Maximum Force of the largest
                // float, where nothing sets it. purr unity gives every ConfigurableJoint one where the code
                // reaches a drive (the facts' "jointsDriven"), for what the code reads back
                component UnityJointDriven
                {
                    int mode;
                    UnityJointDrive xDrive = UnityJointDrive { maximumForce = 3.4028235E+38 };
                    UnityJointDrive yDrive = UnityJointDrive { maximumForce = 3.4028235E+38 };
                    UnityJointDrive zDrive = UnityJointDrive { maximumForce = 3.4028235E+38 };
                    UnityJointDrive angularXDrive = UnityJointDrive { maximumForce = 3.4028235E+38 };
                    UnityJointDrive angularYZDrive = UnityJointDrive { maximumForce = 3.4028235E+38 };
                    UnityJointDrive slerpDrive = UnityJointDrive { maximumForce = 3.4028235E+38 };
                    float3 targetPosition;
                    float3 targetVelocity;
                    quaternion targetRotation = quaternion.identity;
                    float3 targetAngularVelocity; // Radians a second
                    int axis;
                    bool swapped;
                }

                // A number of a drive's target, as the simulation's joints hold one: NaN keeps `had`, the number it had, and
                // none past a million either way
                float UnityDriveNumber(float x, float had)
                {
                    return Math.Abs(x) <= 1e6 ? x : x > 0 ? 1e6 : x < 0 ? -1e6 : had;
                }

                float3 UnityDriveVector(float3 v, float3 had)
                {
                    return float3(UnityDriveNumber(v.x, had.x), UnityDriveNumber(v.y, had.y), UnityDriveNumber(v.z, had.z));
                }

                // A target's turn: `had`, the turn it had, for one with a part that isn't a number or one too short to be a
                // turn, and the unit turn of any other, made small before it's squared so that a part past the largest
                // float's root doesn't overflow
                quaternion UnityDriveTurn(quaternion q, quaternion had)
                {
                    float4 v = q.value;
                    if (!(Math.Abs(v.x) <= 3.4028235E+38 && Math.Abs(v.y) <= 3.4028235E+38 && Math.Abs(v.z) <= 3.4028235E+38 && Math.Abs(v.w) <= 3.4028235E+38))
                    {
                        return had;
                    }
                    float most = Math.Max(Math.Max(Math.Abs(v.x), Math.Abs(v.y)), Math.Max(Math.Abs(v.z), Math.Abs(v.w)));
                    if (!(most > 0))
                    {
                        return had;
                    }
                    return Math.Normalize(quaternion(v.x / most, v.y / most, v.z / most, v.w / most));
                }

                // A drive's spring, damper and most force: below 0 none, NaN keeps `had`, the number it had, and an infinity
                // is the largest float (what pulls is held to 1e12, UnityJointPull)
                float UnityDriveAmount(float x, float had)
                {
                    return x >= 0 ? Math.Min(x, 3.4028235E+38) : x < 0 ? 0 : had;
                }

                UnityJointDrive UnityDriveOf(UnityJointDrive d, UnityJointDrive had)
                {
                    return UnityJointDrive { positionSpring = UnityDriveAmount(d.positionSpring, had.positionSpring), positionDamper = UnityDriveAmount(d.positionDamper, had.positionDamper), maximumForce = UnityDriveAmount(d.maximumForce, had.maximumForce), useAcceleration = d.useAcceleration };
                }

                // The drive of a hinge about Unity's axis `axis`: Slerp's in Slerp mode, else Angular X's about X and Angular
                // YZ's about Y or Z
                UnityJointDrive UnityDriveOfTurn(UnityJointDriven d)
                {
                    return d.mode == 1 ? d.slerpDrive : d.axis == 0 ? d.angularXDrive : d.angularYZDrive;
                }

                UnityJointDrive UnityDriveOfSlide(UnityJointDriven d)
                {
                    return d.axis == 0 ? d.xDrive : d.axis == 1 ? d.yDrive : d.zDrive;
                }

                float UnityDrivePart(float3 v, int axis)
                {
                    return axis == 0 ? v.x : axis == 1 ? v.y : v.z;
                }

                // Unity's targets as the turn and the place of the joint's object from its connected body, which Box3D's
                // joint measures (its b's frame from its a's): measured in Unity 6000.0, PhysX drives the connected body to
                // the target from the object's, the other way; with Swap Bodies, the object to it
                float UnityDriveSense(bool swapped)
                {
                    return swapped ? 1 : -1;
                }

                quaternion UnityDriveSensed(quaternion q, float sense)
                {
                    return sense > 0 ? q : Math.Conjugate(q);
                }

                // The angle a turn makes about Unity's joint axis `axis` (its twist about it), from -pi to pi
                float UnityDriveTwist(quaternion q, int axis)
                {
                    float4 v = q.value.w < 0 ? -q.value : q.value;
                    return 2 * Math.Atan2(UnityDrivePart(v.xyz, axis), v.w);
                }

                // Unity's drives of a ConfigurableJoint, set, and what of them the joint itself has: how it pulls (the package's
                // drive beside it) and its target, as purr unity makes a scene's (joint_drives). A hinge and a slider have
                // the one drive of their axis; a ball joint Angular X Drive's twist and Angular YZ Drive's swing, or Slerp's
                // of both, Box3D's frame's x, y and z along Unity's joint y, z and x (purr unity's JOINT_FRAME_YZX)
                void UnityJointDrivenSet(mut World world, Entity joint, UnityJointDriven driven)
                {
                    world.Set<UnityJointDriven>(joint, driven);
                    float sense = UnityDriveSense(driven.swapped);
                    if (world.Has<Box3D.RevoluteJoint>(joint))
                    {
                        UnityJointDriveSet(world, joint, UnityDrivePull(UnityDriveOfTurn(driven), sense * UnityDrivePart(driven.targetAngularVelocity, driven.axis)));
                        world.Edit<Box3D.RevoluteJoint>(joint, hinge)
                        {
                            hinge.targetAngle = UnityDriveTwist(UnityDriveSensed(driven.targetRotation, sense), driven.axis);
                        }
                    }
                    else if (world.Has<Box3D.PrismaticJoint>(joint))
                    {
                        UnityJointDriveSet(world, joint, UnityDrivePull(UnityDriveOfSlide(driven), sense * UnityDrivePart(driven.targetVelocity, driven.axis)));
                        world.Edit<Box3D.PrismaticJoint>(joint, slider)
                        {
                            slider.targetTranslation = sense * UnityDrivePart(driven.targetPosition, driven.axis);
                        }
                    }
                    else if (world.Has<Box3D.SphericalJoint>(joint))
                    {
                        var swing = driven.mode == 1 ? driven.slerpDrive : driven.angularYZDrive;
                        var twist = driven.mode == 1 ? driven.slerpDrive : driven.angularXDrive;
                        mut var pulls = UnityDrivePull(swing, 0);
                        var twists = UnityDrivePull(twist, 0);
                        pulls.twistStiffness = twists.stiffness;
                        pulls.twistDamping = twists.damping;
                        pulls.twistMaxForce = twists.maxForce;
                        pulls.acceleration = pulls.stiffness > 0 || pulls.damping > 0 ? pulls.acceleration : twists.acceleration;
                        float3 spin = sense * driven.targetAngularVelocity;
                        pulls.velocity = float3(spin.y, spin.z, spin.x);
                        UnityJointDriveSet(world, joint, pulls);
                        var turn = UnityDriveSensed(driven.targetRotation, sense).value;
                        world.Edit<Box3D.SphericalJoint>(joint, ball)
                        {
                            ball.targetRotation = quaternion(turn.y, turn.z, turn.x, turn.w);
                        }
                    }
                }

                // A JointDrive as the package's: its spring, its damper and its Maximum Force as they are, that force newtons
                // with Use Acceleration too, as PhysX's is. One whose Maximum Force is none doesn't drive, as Unity's doesn't
                Box3D.JointDrive UnityDrivePull(UnityJointDrive drive, float speed)
                {
                    if (!(drive.maximumForce > 0))
                    {
                        return Box3D.JointDrive { };
                    }
                    return Box3D.JointDrive { stiffness = UnityJointPull(drive.positionSpring), damping = UnityJointPull(drive.positionDamper), maxForce = UnityJointPull(drive.maximumForce), speed = speed, acceleration = drive.useAcceleration, forceLimit = true };
                }

                """);
        }
    }
}
