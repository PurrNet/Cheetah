using System.Runtime.CompilerServices;

// The editor puts back what this machine keeps of each assembly's lowering (KeptLowerings, AssemblyKey), as the
// post-processor reads it
[assembly: InternalsVisibleTo("PurrNet.Cheetah.Editor")]
// The identities project's editor tests ask which lowering an assembly names
[assembly: InternalsVisibleTo("Identities.EditorTests")]
