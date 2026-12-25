// What purr made of the 2D physics project as Unity built it: the project's
// Physics 2D gravity and bounce threshold as the match's, the Box2D package in the build with no
// line of purr.packages and Box3D not, and what the simulation can't carry yet said of the object that has it, in the
// Console, at its scene.

using System;
using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;

namespace Yard2D.EditorTests
{
    public class ProjectTests
    {
        static string Project => PurrSettings.ProjectFolder;

        // A build that changed nothing says nothing of the assets (purr: "nothing changed since the last build"), and
        // the run that built the game before these tests started was such a build's last: the scene is touched so this
        // one bakes it again, and says what it says of it
        [OneTimeSetUp]
        public void TheGameIsBuiltFromTheScene()
        {
            File.SetLastWriteTimeUtc(Path.Combine(Project, "Assets/Scenes/Physics2D.unity"), DateTime.UtcNow);
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        // The project's own settings, as purr wrote them for the match: gravity 12 down and
        // a bounce threshold of 2
        [Test]
        public void TheProjectsGravityIsTheMatchs()
        {
            var said = File.ReadAllText(Path.Combine(Project, "Library/Purr/UnityProject.purr"));
            StringAssert.DoesNotContain("tickRate", said, "the match's rate is the runner's, and not Fixed Timestep");
            StringAssert.Contains("physics.gravity = float2(0, -12);", said, "ProjectSettings/Physics2DSettings.asset's Gravity");
            StringAssert.Contains("physics.bounceSpeed = 2;", said, "ProjectSettings/Physics2DSettings.asset's Bounce Threshold");
            StringAssert.DoesNotContain("Box3D", said, "a project of 2D physics alone has no 3D settings");
        }

        // Box2D is the simulation's 2D physics, which purr adds to a Unity project's build by itself: the project lists
        // no package, and the schedule has Box2D's step and the systems of its Unity glue, and nothing of Box3D's, which
        // a project with no Rigidbody doesn't need
        [Test]
        public void Box2DIsInTheBuildWithNoLineOfPurrPackages()
        {
            Assert.IsFalse(File.Exists(Path.Combine(Project, "Assets/purr.packages")), "the build wrote no purr.packages");
            Assert.IsTrue(PurrSchedule.Now(), "purr gives the schedule:\n" + PurrSchedule.Text);
            StringAssert.Contains("Box2D.Simulate", PurrSchedule.Text);
            StringAssert.Contains("Box2D.FollowTransform", PurrSchedule.Text);
            StringAssert.DoesNotContain("Box3D.", PurrSchedule.Text);
        }

        // The one-way platform and wall (Use One Way Grouping and Rotational Offset too), the polygons, the edges and the
        // bouncy material are baked as Unity has them: the build says nothing of any
        [Test]
        public void NothingIsLeftOutOfTheSimulation()
        {
            Assert.AreEqual(0, PurrBuild.Messages.Count, "the build has nothing to say:\n" + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }
    }
}
