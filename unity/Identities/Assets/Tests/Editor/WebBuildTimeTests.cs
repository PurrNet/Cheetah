// What a web build says before it starts, where Unity's Code Optimization makes it a very long one.

using NUnit.Framework;
using PurrNet.Cheetah.Editor;

namespace Identities.EditorTests
{
    public class WebBuildTimeTests
    {
        [Test]
        public void ALinkTimeOptimizedWebBuildSaysHowToMakeAFasterOne()
        {
            foreach (var slow in new[] { "RuntimeSpeedLTO", "DiskSizeLTO" })
            {
                var said = PurrPlayerBuild.SlowWebBuild(PurrPlayerBuild.Kind.Web, slow);
                StringAssert.Contains("Code Optimization", said);
                StringAssert.Contains("Shorter Build Time", said);
            }
        }

        [Test]
        public void AnyOtherBuildSaysNothing()
        {
            foreach (var quick in new[] { "BuildTimes", "RuntimeSpeed", "DiskSize", "", null })
                Assert.IsNull(PurrPlayerBuild.SlowWebBuild(PurrPlayerBuild.Kind.Web, quick), quick);
            Assert.IsNull(PurrPlayerBuild.SlowWebBuild(PurrPlayerBuild.Kind.Desktop, "DiskSizeLTO"), "the web's setting is no other player's");
        }
    }
}
