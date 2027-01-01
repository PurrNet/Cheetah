// Plain C#'s PurrRigidbody: the fixture's Gauge, a plain script that reads and writes one, and Roller, a simulated
// class whose [Simulate] method reaches its own (Weaver.Bodies), woven with no facts; the IL read back, where the
// post-processor makes nothing of a body's calls, then the woven assembly run against the stand-in host, where the
// package's class answers from the match's body. What each check would catch is said where it is made.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using Mono.Cecil;
using Mono.Cecil.Cil;
using PurrNet.Cheetah.CodeGen;
using Sim = PurrNet.Cheetah;

namespace WeaverTests
{
    static class Bodies
    {
        const string Purr = "PurrNet.Cheetah.PurrRigidbody";

        public static void Run()
        {
            var said = new List<WeaveMessage>();
            Program.Check(Program.Weave("Weaver.Bodies", null, "woven", said), "the bodies' fixture is woven");
            // (With no facts, the simulated class is said to get no [RequireComponent], and nothing else is said)
            Program.Same(said.Count(m => !m.Text.Contains("compiled without Library/Purr/csharp/")), 0, "nothing is said of the PurrRigidbody" + Program.Told(said));

            using var resolver = new DefaultAssemblyResolver();
            resolver.AddSearchDirectory(Path.Combine(Program.Here, "woven"));
            resolver.AddSearchDirectory(Program.Here);
            using (var before = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "Weaver.Bodies.dll"), new ReaderParameters { AssemblyResolver = resolver }))
            using (var after = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "woven", "Weaver.Bodies.dll"), new ReaderParameters { AssemblyResolver = resolver }))
            {
                var was = before.MainModule.GetType("Gauged.Gauge");
                var gauge = after.MainModule.GetType("Gauged.Gauge");
                // The package's class answers plain C# itself: every call of it is as compiled, and nothing of the
                // package's is called in its place (a call made another's would read or push something else)
                Program.Set(Calls(gauge, "Read", Purr), "get_linearVelocity get_velocity get_drag get_angularVelocity get_position get_rotation IsSleeping get_automaticCenterOfMass get_centerOfMass",
                    "a plain script's reads of a PurrRigidbody are its own members'");
                Program.Set(Calls(gauge, "Push", Purr, true), "AddForce/1 AddForce/2 AddForce/3 AddTorque/4 set_linearVelocity/1 set_isKinematic/1 set_mass/1 MovePosition/1 Sleep/0",
                    "...and its writes, each overload its own");
                foreach (var name in new[] { "Read", "Own", "Push" })
                {
                    Program.Check(Lines(gauge, name).SequenceEqual(Lines(was, name)), $"Gauge.{name} is as compiled, each instruction");
                }
                // What the simulation runs is lowered, and Unity never runs its body: it is left as compiled
                var roll = after.MainModule.GetType("Gauged.Roller").Methods.Single(m => m.Name.EndsWith("Roll", StringComparison.Ordinal));
                Program.Set(CallsIn(roll, Purr, false), "get_linearVelocity AddForce", "a [Simulate] method's PurrRigidbody is left as compiled");
                // ...and so are Spinner's `[Simulate]` OnTick and `[On<Events.Spawned>]` OnSpawned: lowered, and left as compiled
                var spinner = after.MainModule.GetType("Gauged.Spinner");
                Program.Set(CallsIn(spinner.Methods.Single(m => m.Name.EndsWith("OnTick", StringComparison.Ordinal)), Purr, false), "get_linearVelocity AddForce", "[Simulate] OnTick is lowered, and its PurrRigidbody left as compiled");
                Program.Set(CallsIn(spinner.Methods.Single(m => m.Name.EndsWith("OnSpawned", StringComparison.Ordinal)), Purr, false), "get_linearVelocity", "[On<Events.Spawned>] OnSpawned is lowered, and its PurrRigidbody left as compiled");
                // Nothing in the woven assembly reaches Unity's own Rigidbody, which is Unity's physics' alone
                Program.Check(!after.MainModule.GetMemberReferences().Any(m => m.DeclaringType.FullName == "UnityEngine.Rigidbody"), "the woven assembly names nothing of Unity's Rigidbody");
            }
            var again = new List<WeaveMessage>();
            Program.Check(!Program.Weave("Weaver.Bodies", null, null, again, "woven"), "a woven assembly weaves to nothing more");

            Program.Part("plain C#'s PurrRigidbody, run", Ran);
            Program.Part("plain C#'s PurrRigidbody2D and 2D joints, run", Ran2D);
            Program.Part("plain C#'s 3D joints, run", RanJoints3D);
            Program.Part("plain C#'s PurrWheelCollider, run", RanWheels);
            Program.Part("plain C#'s PurrCar, run", RanCar);
            Program.Part("plain C#'s PurrCharacterController2D, run", RanRunner);
        }

        // Plain C# reads a 2D character the match has as the frame has it; what it does to one is left undone and said once a
        // member; and one no match has reads and sets what the Inspector shows, and stands on nothing
        static void RanRunner()
        {
            var woven = new WovenBodies().LoadFromAssemblyPath(Path.Combine(Program.Here, "woven", "Weaver.Bodies.dll"));
            var type = woven.GetType("Gauged.Gauge", true);
            object Field(object on, string name) => type.GetField(name).GetValue(on);
            var runner = new Sim.PurrCharacterController2D();
            using var host = new Host();
            host.Controllers2D[runner] = new Sim.IdentityController2D { GroundSpeed = 12, SlopeLimit = 60, Grounded = true };
            var shown = Activator.CreateInstance(type);
            type.GetField("runner").SetValue(shown, runner);
            void Run(string method) => type.GetMethod(method).Invoke(shown, null);
            Sim.IdentityHost.Current = host;
            try
            {
                Run("Runner");
                Program.Same((float)Field(shown, "groundSpeed"), 12f, "PurrCharacterController2D.groundSpeed is the match's");
                Program.Same((float)Field(shown, "slopeLimit"), 60f, "...and its slope limit");
                Program.Same((bool)Field(shown, "stands"), true, "...and whether it stands");
                Run("Run");
                Run("Run");
                Program.Same(host.Said.Count(s => s.Contains("SimpleMove")), 1, "a SimpleMove plain C# asks of the match's character is said, once" + string.Join("\n", host.Said));
                Program.Same(host.Said.Count(s => s.Contains("slopeLimit")), 1, "...and a slope limit");

                // No match has it: the Inspector's, as Unity adds one
                host.Controllers2D.Remove(runner);
                Run("Runner");
                Program.Same((float)Field(shown, "slopeLimit"), 45f, "a character no match has reads its own slope limit, which the write to the match's left");
                Program.Same((float)Field(shown, "groundSpeed"), 0f, "...and doesn't move");
                Program.Same((bool)Field(shown, "stands"), false, "...or stand");
                Run("Run");
                Run("Runner");
                Program.Same((float)Field(shown, "slopeLimit"), 30f, "...and one set of it is kept");
            }
            finally
            {
                Sim.IdentityHost.Current = null;
            }
        }

        // Plain C# reads a car the match has as the frame has it; what it writes of one is left undone and said once a
        // member; and one no match has reads and sets what the Inspector shows, with nobody at its pedals
        static void RanCar()
        {
            var woven = new WovenBodies().LoadFromAssemblyPath(Path.Combine(Program.Here, "woven", "Weaver.Bodies.dll"));
            var type = woven.GetType("Gauged.Gauge", true);
            object Field(object on, string name) => type.GetField(name).GetValue(on);
            var car = new Sim.PurrCar();
            using var host = new Host();
            host.Cars[car] = new Sim.IdentityCar { Throttle = 0.5f, Steer = -1, Handbrake = true, Speed = 12, TopSpeed = 50, Drive = Sim.CarDrive.Front };
            var shown = Activator.CreateInstance(type);
            type.GetField("car").SetValue(shown, car);
            void Run(string method) => type.GetMethod(method).Invoke(shown, null);
            Sim.IdentityHost.Current = host;
            try
            {
                Run("Car");
                Program.Same((float)Field(shown, "throttle"), 0.5f, "PurrCar.throttle is the match's");
                Program.Same((float)Field(shown, "steer"), -1f, "...and its steer");
                Program.Same((bool)Field(shown, "handbrake"), true, "...and its handbrake");
                Program.Same((float)Field(shown, "carSpeed"), 12f, "...and how fast it goes");
                Program.Same((float)Field(shown, "topSpeed"), 50f, "...and what it's tuned to");
                Program.Same((Sim.CarDrive)Field(shown, "drive"), Sim.CarDrive.Front, "...and which wheels drive it");
                Run("Tune");
                Run("Tune");
                Program.Same(host.Said.Count(s => s.Contains("throttle")), 1, "a throttle plain C# gives the match's car is said, once" + string.Join("\n", host.Said));
                Program.Same(host.Said.Count(s => s.Contains("topSpeed")), 1, "...and a top speed");

                // No match has it: the Inspector's, as Unity adds one
                host.Cars.Remove(car);
                Run("Car");
                Program.Same((float)Field(shown, "topSpeed"), 40f, "a car no match has reads its own top speed, which the write to the match's left");
                Program.Same((float)Field(shown, "throttle") + (float)Field(shown, "carSpeed"), 0f, "...with nobody at its pedals");
                Run("Tune");
                Run("Car");
                Program.Same((float)Field(shown, "topSpeed"), 60f, "...and one set of it is kept");
                Program.Same((Sim.CarDrive)Field(shown, "drive"), Sim.CarDrive.All, "...and which wheels drive it");
            }
            finally
            {
                Sim.IdentityHost.Current = null;
            }
        }

        // Plain C# reads a wheel the match has as the frame has it, in Unity's units; what it writes of one is left
        // undone and said once a member; and one no match has reads and sets what the Inspector shows, on no ground
        static void RanWheels()
        {
            var woven = new WovenBodies().LoadFromAssemblyPath(Path.Combine(Program.Here, "woven", "Weaver.Bodies.dll"));
            var type = woven.GetType("Gauged.Gauge", true);
            const BindingFlags Fields = BindingFlags.Instance | BindingFlags.Public;
            object Field(object on, string name) => type.GetField(name, Fields).GetValue(on);
            var wheel = new Sim.PurrWheelCollider();
            using var host = new Host();
            var friction = default(UnityEngine.WheelFrictionCurve);
            friction.stiffness = 1.5f;
            host.Wheels[wheel] = new Sim.IdentityWheel
            {
                Mass = 25, MotorTorque = 400, Spin = (float)(2 * Math.PI), SidewaysFriction = friction, Grounded = true, SidewaysSlip = 0.25f, Force = 3000, Point = V(1, 0, 2),
            };
            var shown = Activator.CreateInstance(type);
            type.GetField("wheel", Fields).SetValue(shown, wheel);
            Sim.IdentityHost.Current = host;
            try
            {
                type.GetMethod("Wheel").Invoke(shown, null);
                Near((float)Field(shown, "rpm"), 60, "a turn a second is 60 rpm");
                Program.Same((float)Field(shown, "wheelMass"), 25f, "PurrWheelCollider.mass is the match's");
                Program.Same((float)Field(shown, "motor"), 400f, "...and what drives it");
                Program.Same((float)Field(shown, "stiffness"), 1.5f, "...and its curves");
                Program.Same((bool)Field(shown, "grounded") && (bool)Field(shown, "on"), true, "it stands on the ground");
                Program.Same((float)Field(shown, "slip"), 0.25f, "GetGroundHit gives how it slips");
                Program.Same((float)Field(shown, "force"), 3000f, "...how hard it pushes");
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "touches")), "(1, 0, 2)", "...and where");
                type.GetMethod("Drive").Invoke(shown, null);
                type.GetMethod("Drive").Invoke(shown, null);
                Program.Same(host.Said.Count(s => s.Contains("motorTorque")), 1, "a torque plain C# gives the match's wheel is said, once" + string.Join("\n", host.Said));
                Program.Same(host.Said.Count(s => s.Contains("mass")), 1, "...and a mass");

                // No match has it: the Inspector's, as Unity adds one
                host.Wheels.Remove(wheel);
                type.GetMethod("Wheel").Invoke(shown, null);
                type.GetMethod("OwnWheel").Invoke(shown, null);
                Program.Same((float)Field(shown, "radius"), 0.5f, "an object no match has reads its own radius");
                Program.Same((float)Field(shown, "wheelMass"), 20f, "...and its own mass, which the write to the match's left");
                Program.Same((float)Field(shown, "motor") + (float)Field(shown, "rpm"), 0f, "...drives nothing and stands still");
                Program.Same((bool)Field(shown, "on"), false, "...on no ground");
                type.GetMethod("Drive").Invoke(shown, null);
                type.GetMethod("OwnWheel").Invoke(shown, null);
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "wheelAt")), Of(UnityEngine.Vector3.up), "...and a center set of it is kept");
            }
            finally
            {
                Sim.IdentityHost.Current = null;
            }
        }

        // Plain C# reads a 3D joint's angle, velocity, force and torque from the match's joint, which the host finds by
        // the component and the package's settings of its kind (a configurable joint's by none): the hinge's angle is
        // its object's frame from the connected one's about the joint's axis, as simulated code's UnityHingeAngle, and
        // its velocity the two bodies' spin about that axis; the force the joint's Measured where it has one, otherwise
        // the Joint's own. One the host hasn't, or with no game, reads zero
        static void RanJoints3D()
        {
            var woven = new WovenBodies().LoadFromAssemblyPath(Path.Combine(Program.Here, "woven", "Weaver.Bodies.dll"));
            var type = woven.GetType("Gauged.Gauge", true);
            const BindingFlags Fields = BindingFlags.Instance | BindingFlags.Public;
            object Field(object on, string name) => type.GetField(name, Fields).GetValue(on);
            var hinge = new Sim.PurrHingeJoint();
            var weld = new Sim.PurrFixedJoint();
            var configured = new Sim.PurrConfigurableJoint();
            UnityEngine.Quaternion Q(float x, float y, float z, float w)
            {
                var q = default(UnityEngine.Quaternion);
                q.x = x;
                q.y = y;
                q.z = z;
                q.w = w;
                return q;
            }
            var none = Q(0, 0, 0, 1);
            // A quarter turn about z, and a quarter turn about x
            var s = (float)Math.Sqrt(0.5);
            using var host = new Host();
            // The object's body (B) turned a quarter about z from the world's frame (A), spinning 2 radians a second about
            // z, the connected one half a radian: 90 degrees, and 1.5 radians a second, 85.94 degrees
            host.Joints3D[hinge] = ("Box3D.RevoluteJoint", new Sim.IdentityJoint3D
            {
                A = new Sim.IdentityBody { Rotation = none, AngularVelocity = V(0, 0, 0.5f) },
                B = new Sim.IdentityBody { Rotation = Q(0, 0, s, s), AngularVelocity = V(0, 0, 2) },
                RotationA = none, RotationB = none, Force = V(9, 9, 9), Torque = V(8, 8, 8),
                Measured = true, MeasuredForce = V(1, 2, 3), MeasuredTorque = V(0, 0, -1), Enabled = true,
            });
            // ...a weld with no Measured: the Joint's own
            host.Joints3D[weld] = ("Box3D.WeldJoint", new Sim.IdentityJoint3D
            {
                A = new Sim.IdentityBody { Rotation = none }, B = new Sim.IdentityBody { Rotation = none },
                RotationA = none, RotationB = none, Force = V(4, 5, 6), Torque = V(0, 7, 0), Enabled = true,
            });
            // ...and a configurable joint, asked by no kind
            host.Joints3D[configured] = (null, new Sim.IdentityJoint3D
            {
                A = new Sim.IdentityBody { Rotation = none }, B = new Sim.IdentityBody { Rotation = none },
                RotationA = none, RotationB = none, Force = V(0, 12, 0), Enabled = true,
            });
            Sim.IdentityHost.Current = host;
            try
            {
                var shown = Activator.CreateInstance(type);
                type.GetField("hinge", Fields).SetValue(shown, hinge);
                type.GetField("weld", Fields).SetValue(shown, weld);
                type.GetField("configured", Fields).SetValue(shown, configured);
                type.GetMethod("Joints").Invoke(shown, null);
                Program.Same(Math.Round((float)Field(shown, "hingeAngle"), 3), 90.0, "PurrHingeJoint.angle is the object's frame from the connected one's about z");
                Program.Same(Math.Round((float)Field(shown, "hingeSpeed"), 2), 85.94, "PurrHingeJoint.velocity is the two bodies' spin about the axis, in degrees");
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "hingeForce")), "(1, 2, 3)", "PurrJoint.currentForce is what the joint's Measured held over the step");
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "hingeTorque")), "(0, 0, -1)", "...and currentTorque");
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "weldForce")), "(4, 5, 6)", "...and where it has no Measured, the Joint's own force");
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "weldTorque")), "(0, 7, 0)", "...and torque");
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "configuredForce")), "(0, 12, 0)", "a configurable joint is found by no kind, its settings choosing it");
                // Turned the other way, past the half turn's sign: -90
                host.Joints3D[hinge] = ("Box3D.RevoluteJoint", new Sim.IdentityJoint3D
                {
                    A = new Sim.IdentityBody { Rotation = Q(0, 0, s, s) }, B = new Sim.IdentityBody { Rotation = Q(0, 0, -s, -s) },
                    RotationA = none, RotationB = Q(0, 0, -s, s), Enabled = true,
                });
                type.GetMethod("Joints").Invoke(shown, null);
                Program.Same(Math.Round((float)Field(shown, "hingeAngle"), 3), -90.0, "...the other way round, whatever the quaternions' signs");

                // A joint the match hasn't reads zero, and with no game every one does
                host.Joints3D.Remove(weld);
                type.GetMethod("Joints").Invoke(shown, null);
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "weldForce")), "(0, 0, 0)", "a joint the match hasn't holds nothing");
                Sim.IdentityHost.Current = null;
                type.GetMethod("Joints").Invoke(shown, null);
                Program.Same((float)Field(shown, "hingeAngle"), 0f, "with no game running, a hinge is turned nowhere");
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "hingeForce")), "(0, 0, 0)", "...and holds nothing");
            }
            finally
            {
                Sim.IdentityHost.Current = null;
            }
        }

        // The names of the calls a method of `type` makes of `on`'s methods; `counted`: each with its parameters' count
        static List<string> Calls(TypeDefinition type, string method, string on, bool counted = false) =>
            CallsIn(type.Methods.Single(m => m.Name == method), on, counted);

        static List<string> CallsIn(MethodDefinition method, string on, bool counted) =>
            method.Body.Instructions.Where(i => (i.OpCode.Code == Code.Call || i.OpCode.Code == Code.Callvirt) && i.Operand is MethodReference m && m.DeclaringType.FullName == on)
                .Select(i => (MethodReference)i.Operand).Select(m => counted ? m.Name + "/" + m.Parameters.Count : m.Name).ToList();

        // A method's instructions, each as its code and what it names
        static List<string> Lines(TypeDefinition type, string method) =>
            type.Methods.Single(m => m.Name == method).Body.Instructions.Select(i => i.OpCode.Code + " " + (i.Operand is MemberReference named ? named.FullName : i.Operand is Instruction ? "" : i.Operand?.ToString())).ToList();

        sealed class WovenBodies : System.Runtime.Loader.AssemblyLoadContext
        {
            public WovenBodies() : base("woven bodies") { }

            protected override Assembly Load(AssemblyName name)
            {
                var path = Path.Combine(Program.Here, "woven", name.Name + ".dll");
                return name.Name == "Weaver.Bodies" && File.Exists(path) ? LoadFromAssemblyPath(path) : null;
            }
        }

        static UnityEngine.Vector3 V(float x, float y, float z)
        {
            var v = default(UnityEngine.Vector3); // The stand-in's constructor stores nothing
            v.x = x;
            v.y = y;
            v.z = z;
            return v;
        }

        static string Of(UnityEngine.Vector3 v) => $"({v.x}, {v.y}, {v.z})";

        static UnityEngine.Vector2 V2(float x, float y)
        {
            var v = default(UnityEngine.Vector2);
            v.x = x;
            v.y = y;
            return v;
        }

        static string Of(UnityEngine.Vector2 v) => $"({v.x}, {v.y})";

        static void Near(float v, float want, string what) =>
            Program.Check(Math.Abs(v - want) <= 1e-4f * Math.Max(1f, Math.Abs(want)), $"{what}: {v}, not {want}");

        // A PurrRigidbody2D and three of the package's 2D joints whose object the match has: each read is the frame's
        // (the Box2D package's Body and Joint, IdentityHost.Body2D and Joint2D), worked out as Unity's members are (degrees,
        // the joint's angle the connected body's turn from the object's); one no entity shows reads the Inspector's
        static void Ran2D()
        {
            var woven = new WovenBodies().LoadFromAssemblyPath(Path.Combine(Program.Here, "woven", "Weaver.Bodies.dll"));
            var type = woven.GetType("Gauged.Gauge2D", true);
            const BindingFlags Fields = BindingFlags.Instance | BindingFlags.Public;
            object Field(object on, string name) => type.GetField(name, Fields).GetValue(on);
            float Number(object on, string name) => (float)Field(on, name);
            var body = new Sim.PurrRigidbody2D();
            var hinge = new Sim.PurrHingeJoint2D();
            var slider = new Sim.PurrSliderJoint2D();
            var wheel = new Sim.PurrWheelJoint2D();
            using var host = new Host();
            host.Bodies2D[body] = new Sim.IdentityBody2D
            {
                Position = V2(1, 2), Angle = (float)(Math.PI / 2), Velocity = V2(3, -4), Spin = (float)Math.PI, Type = 1,
                GravityScale = 0.5f, LinearDamping = 0.25f, AngularDamping = 0.75f, Asleep = true, Paused = true,
            };
            host.Joints2D[hinge] = ("Box2D.RevoluteJoint", -1, new Sim.IdentityJoint2D
            {
                A = new Sim.IdentityBody2D { Angle = 0.2f, Spin = 0.5f }, B = new Sim.IdentityBody2D { Position = V2(1, 0), Angle = 0.9f, Spin = 1.5f },
                AngleA = 0.1f, AngleB = -0.1f, Force = V2(10, -5), Torque = 2, Enabled = true,
            });
            host.Joints2D[slider] = ("Box2D.PrismaticJoint", -1, new Sim.IdentityJoint2D
            {
                A = new Sim.IdentityBody2D(), B = new Sim.IdentityBody2D { Position = V2(2, 1), Velocity = V2(0.5f, 3) },
                AngleA = (float)(Math.PI / 2), AngleB = (float)(Math.PI / 2), Enabled = true,
            });
            host.Joints2D[wheel] = ("Box2D.WheelJoint", -1, new Sim.IdentityJoint2D
            {
                A = new Sim.IdentityBody2D(), B = new Sim.IdentityBody2D { Position = V2(0, -1), Velocity = V2(0, -0.5f), Angle = 1f, Spin = -2f },
                AngleA = (float)(Math.PI / 2), Enabled = true,
            });
            Sim.IdentityHost.Current = host;
            try
            {
                var shown = Activator.CreateInstance(type);
                type.GetField("watched", Fields).SetValue(shown, body);
                type.GetField("hinge", Fields).SetValue(shown, hinge);
                type.GetField("slider", Fields).SetValue(shown, slider);
                type.GetField("wheel", Fields).SetValue(shown, wheel);
                type.GetMethod("Read").Invoke(shown, null);
                // Each read the match's body: one of the component's own fields would be the Inspector's (zero speeds,
                // dynamic, a gravity of 1, simulated, awake)
                Program.Same(Of((UnityEngine.Vector2)Field(shown, "speed")), "(3, -4)", "PurrRigidbody2D.linearVelocity is the match's");
                Near(Number(shown, "speedX"), 3, "...linearVelocityX");
                Near(Number(shown, "speedY"), -4, "...linearVelocityY");
                Near(Number(shown, "spin"), 180, "...angularVelocity, in degrees a second");
                Program.Same(Of((UnityEngine.Vector2)Field(shown, "at")), "(1, 2)", "...position");
                Near(Number(shown, "turned"), 90, "...rotation, in degrees");
                Program.Same((UnityEngine.RigidbodyType2D)Field(shown, "kind"), UnityEngine.RigidbodyType2D.Kinematic, "...bodyType");
                Near(Number(shown, "gravity"), 0.5f, "...gravityScale");
                Near(Number(shown, "damping"), 0.25f, "...linearDamping");
                Near(Number(shown, "turning"), 0.75f, "...angularDamping");
                Program.Same((bool)Field(shown, "asleep"), true, "...IsSleeping");
                Program.Same((bool)Field(shown, "awake"), false, "...IsAwake");
                Program.Same((bool)Field(shown, "simulated"), false, "...simulated, a body paused");

                type.GetMethod("Joints").Invoke(shown, null);
                Near(Number(shown, "hingeAngle"), 28.6478897f, "PurrHingeJoint2D.jointAngle is the connected end's turn from the object's, in degrees");
                Near(Number(shown, "hingeSpeed"), 57.2957795f, "...jointSpeed");
                Near(Number(shown, "hingeReference"), 11.4591559f, "...referenceAngle");
                Program.Same(Of((UnityEngine.Vector2)Field(shown, "force")), "(10, -5)", "PurrJoint2D.reactionForce is what the step held by");
                Near(Number(shown, "torque"), 2, "...reactionTorque");
                Near(Number(shown, "slid"), 1, "PurrSliderJoint2D.jointTranslation is along its line");
                Near(Number(shown, "sliding"), 3, "...jointSpeed");
                Near(Number(shown, "wheelAngle"), 57.2957795f, "PurrWheelJoint2D.jointAngle is the wheel's turn from the object's");
                Near(Number(shown, "wheelSpin"), -114.591559f, "...jointSpeed");
                Near(Number(shown, "wheelSlid"), -1, "...jointTranslation, along its suspension");
                Near(Number(shown, "wheelSliding"), -0.5f, "...jointLinearSpeed");
                Program.Same(host.Said.Count, 0, "a read says nothing");

                // Ones no entity shows read the Inspector's, and what the match alone knows reads zero
                var plain = Activator.CreateInstance(type);
                type.GetField("watched", Fields).SetValue(plain, new Sim.PurrRigidbody2D());
                type.GetField("hinge", Fields).SetValue(plain, new Sim.PurrHingeJoint2D());
                type.GetField("slider", Fields).SetValue(plain, new Sim.PurrSliderJoint2D());
                type.GetField("wheel", Fields).SetValue(plain, new Sim.PurrWheelJoint2D());
                type.GetMethod("Own").Invoke(plain, null);
                type.GetMethod("Joints").Invoke(plain, null);
                Program.Same(Of((UnityEngine.Vector2)Field(plain, "speed")), "(0, 0)", "a 2D body no match has moves nowhere");
                Program.Same((float)Field(plain, "gravity"), 1f, "...and its gravity is its own field's");
                Program.Same((bool)Field(plain, "simulated"), true, "...as is simulated");
                Program.Same((float)Field(plain, "hingeAngle"), 0f, "a joint no match has is turned nowhere");
            }
            finally
            {
                Sim.IdentityHost.Current = null;
            }
        }

        static void Ran()
        {
            var woven = new WovenBodies().LoadFromAssemblyPath(Path.Combine(Program.Here, "woven", "Weaver.Bodies.dll"));
            var type = woven.GetType("Gauged.Gauge", true);
            const BindingFlags Fields = BindingFlags.Instance | BindingFlags.Public;
            object Field(object on, string name) => type.GetField(name, Fields).GetValue(on);
            var simulated = new Sim.PurrRigidbody();
            var own = new Sim.PurrRigidbody();
            var turn = default(UnityEngine.Quaternion);
            turn.x = 0.5f;
            turn.y = 0.5f;
            turn.z = 0.5f;
            turn.w = 0.5f;
            using var host = new Host();
            host.Bodies[simulated] = new Sim.IdentityBody
            {
                Velocity = V(1, -2, 3), AngularVelocity = V(0, 4, 0), Position = V(5, 6, 7), Rotation = turn,
                Kinematic = false, Gravity = false, Asleep = true, LinearDamping = 0.25f, AngularDamping = 0.5f,
                Mass = 3.5f, AutomaticCenterOfMass = false, CenterOfMass = V(0, -1, 0), MaxAngularVelocity = 12,
            };
            Sim.IdentityHost.Current = host;
            try
            {
                var shown = Activator.CreateInstance(type);
                type.GetField("watched", Fields).SetValue(shown, simulated);
                type.GetMethod("Read").Invoke(shown, null);
                // Every read is the match's body: one answered from the component's own fields would be what the
                // Inspector has (a mass of 1, gravity on), and one answered from another field of the body would
                // differ here
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "speed")), "(1, -2, 3)", "linearVelocity is the match's");
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "oldSpeed")), "(1, -2, 3)", "...and velocity, its old name");
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "spin")), "(0, 4, 0)", "angularVelocity is the match's");
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "at")), "(5, 6, 7)", "position is the match's");
                var turned = (UnityEngine.Quaternion)Field(shown, "turned");
                Program.Same($"{turned.x} {turned.y} {turned.z} {turned.w}", "0.5 0.5 0.5 0.5", "rotation is the match's");
                Program.Same((bool)Field(shown, "kinematic"), false, "isKinematic is the match's");
                Program.Same((bool)Field(shown, "falls"), false, "useGravity is the match's, where the Inspector's is on");
                Program.Same((bool)Field(shown, "asleep"), true, "IsSleeping is the match's");
                Program.Same((float)Field(shown, "damping"), 0.25f, "linearDamping is the match's");
                Program.Same((float)Field(shown, "oldDamping"), 0.25f, "...and drag, its old name");
                Program.Same((float)Field(shown, "turning"), 0.5f, "angularDamping is the match's");
                Program.Same((float)Field(shown, "mass"), 3.5f, "mass is the match's, as code set it there");
                Program.Same((float)Field(shown, "top"), 12f, "...and so is maxAngularVelocity");
                Program.Same((bool)Field(shown, "automatic"), false, "automaticCenterOfMass is the match's");
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "center")), "(0, -1, 0)", "...and centerOfMass, where it isn't automatic");
                Program.Same(host.Said.Count, 0, "a read says nothing");

                // A PurrRigidbody no entity shows answers what its own fields have, as the Inspector shows them
                var plain = Activator.CreateInstance(type);
                type.GetField("watched", Fields).SetValue(plain, own);
                type.GetMethod("Own").Invoke(plain, null);
                Program.Same(Of((UnityEngine.Vector3)Field(plain, "speed")), "(0, 0, 0)", "a body no match has moves nowhere");
                Program.Same((float)Field(plain, "mass"), 1f, "...and its mass is its own field's");
                Program.Same((bool)Field(plain, "falls"), true, "...as is its gravity");

                // A write of a body the match has is left undone and said once a member, about the PurrRigidbody: Push
                // calls AddForce three times, AddTorque, sets linearVelocity, isKinematic and mass, MovePosition and Sleep
                type.GetMethod("Push").Invoke(shown, null);
                Program.Same(host.Said.Count, 7, "each member written is said once" + string.Concat(host.Said.Select(s => "\n    " + s)));
                Program.Check(host.SaidAbout.All(a => ReferenceEquals(a, simulated)), "...about the PurrRigidbody, which the Console pings");
                Program.Check(host.Said.Any(s => s.StartsWith("Plain C# can't call AddForce on", StringComparison.Ordinal)) && host.Said.Any(s => s.StartsWith("Plain C# can't set linearVelocity on", StringComparison.Ordinal)),
                    "...saying what was called or set");
                Program.Check(host.Said.All(s => s.Contains("[Simulate] method") && s.Contains("`GetComponent<PurrRigidbody>()`")), "...and what to write instead");
                type.GetMethod("Own").Invoke(shown, null);
                Program.Same((float)Field(shown, "mass"), 3.5f, "the match's body is as it was");
                type.GetMethod("Push").Invoke(shown, null);
                Program.Same(host.Said.Count, 7, "a write said once isn't said again in the same game");
                host.Generation++;
                type.GetMethod("Push").Invoke(shown, null);
                Program.Same(host.Said.Count, 14, "another game says each again");
                // One no entity shows is the Inspector's to set, as any component's field
                type.GetMethod("Push").Invoke(plain, null);
                Program.Same(host.Said.Count, 14, "a write of a body no match has says nothing");
                type.GetMethod("Own").Invoke(plain, null);
                Program.Same((bool)Field(plain, "kinematic"), true, "...and sets its field"); // (The stand-in's Mathf keeps no mass)

                // No game: every PurrRigidbody is its own fields
                Sim.IdentityHost.Current = null;
                var asked = host.BodiesAsked;
                type.GetMethod("Own").Invoke(shown, null);
                Program.Same(Of((UnityEngine.Vector3)Field(shown, "speed")), "(0, 0, 0)", "with no game running, a read is the component's own");
                Program.Same((float)Field(shown, "mass"), 1f, "...each of its members");
                Program.Same(host.BodiesAsked, asked, "...and asks no host");
            }
            finally
            {
                Sim.IdentityHost.Current = null;
            }
        }
    }
}
