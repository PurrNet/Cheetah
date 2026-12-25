// The toolbar's Update button (PurrUpdate): which of a repository's tags is an update, and what the project installs
// for it by the URL it has the package from.

using NUnit.Framework;
using PurrNet.Cheetah.Editor;

namespace Identities.EditorTests
{
    public class UpdateTests
    {
        const string Url = "https://example.invalid/Cheetah-Unity.git";

        [Test]
        public void TheNewestReleaseIsTheUpdate()
        {
            var tags = new[] { "v0.9.0", "v0.36.0", "v0.100.0", "v0.37.1", "v0.101.0-beta.1", "vnext", "" };
            Assert.AreEqual("0.100.0", PurrUpdate.Newest(tags, "0.36.0"));
            Assert.IsNull(PurrUpdate.Newest(tags, "0.100.0"));
            Assert.IsNull(PurrUpdate.Newest(tags, "1.0.0"));
            Assert.IsNull(PurrUpdate.Newest(tags, "of my own"));
        }

        [TestCase(Url, Url)]
        [TestCase(Url + "#v0.36.0", Url + "#v0.37.0")]
        [TestCase(Url + "?path=/Cheetah#v0.36.0", Url + "?path=/Cheetah#v0.37.0")]
        [TestCase(Url + "#dev", null)]
        [TestCase(Url + "#4d410a3d2", null)]
        public void APinnedProjectStaysPinned(string from, string to)
        {
            Assert.AreEqual(to, PurrUpdate.To(from, "0.37.0"));
        }

        [TestCase(Url)]
        [TestCase("git+" + Url)]
        [TestCase(Url + "?path=/Cheetah#v0.36.0")]
        public void GitIsAskedForTheRepositoryAlone(string from)
        {
            Assert.AreEqual(Url, PurrUpdate.Remote(from));
        }
    }
}
