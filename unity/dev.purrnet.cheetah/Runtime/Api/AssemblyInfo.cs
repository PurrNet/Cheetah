using System.Runtime.CompilerServices;

// The package's runtime for game C# fills a data struct's grid from the match (PurrNet.Cheetah.Grids.cs's cells)
[assembly: InternalsVisibleTo("PurrNet.Cheetah.Runtime.CSharp")]
// The physics project's editor tests (unity/Physics) lay Unity's AnimatorStateInfo over the package's copy of it
// (PurrAnimator's IdentityAnimated)
[assembly: InternalsVisibleTo("Physics.EditorTests")]
// The identities project's tests put a call of their own around a [View]'s (IdentityWeave.Views)
[assembly: InternalsVisibleTo("Identities.Tests")]
// The physics project's tests write the bones of a PurrAnimator's own
[assembly: InternalsVisibleTo("Physics.Tests")]
