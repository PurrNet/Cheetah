using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the Joints3D scene was made, through Unity's own API: a ball on each of the package's five 3D joints to the
    // world, each beside its twin on Unity's own joint and Rigidbody (UnityOnlyPhysics keeps it Unity's), 10 meters on
    // along z, so plain C#'s reads of the match's joints (PurrHingeJoint.angle and velocity, PurrJoint.currentForce and
    // currentTorque) are held to Unity's own (Assets/Tests/Play/Joints3DTests.cs). Each ball
    // is a kilogram, half a meter across, with no floor under it:
    //   Swing: on a hinge about z, 1.5 meters right of its pivot and 1.5 down, so it swings from 45 degrees;
    //   Hinged, Welded, Sprung, Charactered, Configured: hanging a meter under its pivot on a hinge, a fixed joint, a
    //   spring (50 N/m, its damper 5, which settles it), a character joint and a configurable joint with every motion
    //   locked. No body is damped: Unity's PhysX damps a body's velocity after gravity each step, so a damped hanging
    //   ball's joint holds less than its weight in Unity (m g / (1 + damping dt): 11.4 N for 12 at a damping of 2 and
    //   steps of 0.025 s) and its weight in Box3D.
    // Setup.Make makes it after the Bodies scene: copy Assets/Scenes/Joints3D.unity and its .meta back. Not in Build
    // Settings: its tests open it by its path.
    public static class Joints3DSetup
    {
        const string ScenePath = "Assets/Scenes/Joints3D.unity";
        public const float Twin = 10; // How far along z each twin is

        public static void Make()
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            for (var unitys = 0; unitys < 2; unitys++)
            {
                var z = unitys * Twin;
                var swing = Ball("Swing", new Vector3(1.5f, 6.5f, z), unitys == 1, 0);
                Joint(swing, unitys == 1, typeof(PurrHingeJoint), typeof(HingeJoint), new Vector3(-1.5f, 1.5f, 0));

                var x = 4f;
                foreach (var (name, purr, its) in new[]
                         {
                             ("Hinged", typeof(PurrHingeJoint), typeof(HingeJoint)),
                             ("Welded", typeof(PurrFixedJoint), typeof(FixedJoint)),
                             ("Sprung", typeof(PurrSpringJoint), typeof(SpringJoint)),
                             ("Charactered", typeof(PurrCharacterJoint), typeof(CharacterJoint)),
                             ("Configured", typeof(PurrConfigurableJoint), typeof(ConfigurableJoint)),
                         })
                {
                    var ball = Ball(name, new Vector3(x, 7, z), unitys == 1, 0);
                    Joint(ball, unitys == 1, purr, its, new Vector3(0, 1, 0));
                    x += 2;
                }
            }
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        // A ball of a kilogram half a meter across at `at`, on the simulation's PurrRigidbody or, for `unitys`, Unity's
        // own Rigidbody kept Unity's, with a linear and angular damping of `damping`
        static GameObject Ball(string name, Vector3 at, bool unitys, float damping)
        {
            var ball = new GameObject(unitys ? "Unity" + name : name);
            ball.transform.localPosition = at;
            ball.AddComponent<SphereCollider>().radius = 0.25f;
            if (unitys)
            {
                var body = ball.AddComponent<Rigidbody>();
                body.linearDamping = damping;
                body.angularDamping = damping;
                ball.AddComponent<UnityOnlyPhysics>();
            }
            else
            {
                var body = ball.AddComponent<PurrRigidbody>();
                body.linearDamping = damping;
                body.angularDamping = damping;
            }
            return ball;
        }

        // The joint of the kind to the world, its anchor at `anchor` in the ball's space: the package's, or Unity's for
        // `unitys`, set alike
        static void Joint(GameObject ball, bool unitys, System.Type purr, System.Type its, Vector3 anchor)
        {
            if (unitys)
            {
                var joint = (Joint)ball.AddComponent(its);
                joint.anchor = anchor;
                joint.axis = new Vector3(0, 0, 1);
                if (joint is SpringJoint spring)
                {
                    spring.spring = 50;
                    spring.damper = 5;
                }
                if (joint is ConfigurableJoint configurable)
                {
                    configurable.xMotion = configurable.yMotion = configurable.zMotion = ConfigurableJointMotion.Locked;
                    configurable.angularXMotion = configurable.angularYMotion = configurable.angularZMotion = ConfigurableJointMotion.Locked;
                }
                return;
            }
            var held = (PurrJoint)ball.AddComponent(purr);
            held.anchor = anchor;
            held.axis = new Vector3(0, 0, 1);
            if (held is PurrSpringJoint sprung)
            {
                sprung.spring = 50;
                sprung.damper = 5;
            }
            if (held is PurrConfigurableJoint configured)
            {
                configured.xMotion = configured.yMotion = configured.zMotion = ConfigurableJointMotion.Locked;
                configured.angularXMotion = configured.angularYMotion = configured.angularZMotion = ConfigurableJointMotion.Locked;
            }
        }
    }
}
