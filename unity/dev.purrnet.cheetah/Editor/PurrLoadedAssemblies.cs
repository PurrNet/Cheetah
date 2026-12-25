using System.Collections.Generic;
using System.Reflection;

namespace PurrNet.Cheetah.Editor
{
    static class PurrLoadedAssemblies
    {
        /// <summary>
        /// The editor's loaded assemblies. From 6000.6 on Unity warns of AppDomain's own list (UAC0005), which can still
        /// have those a reload of the scripts unloaded.
        /// </summary>
        internal static IEnumerable<Assembly> All =>
#if UNITY_6000_6_OR_NEWER
            UnityEngine.Assemblies.CurrentAssemblies.GetLoadedAssemblies();
#else
            System.AppDomain.CurrentDomain.GetAssemblies();
#endif
    }
}
