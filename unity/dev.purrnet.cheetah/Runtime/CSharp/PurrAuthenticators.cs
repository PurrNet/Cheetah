namespace PurrNet.Cheetah.Unity
{
    // The game's MatchAuthenticator, which `[assembly: Settings(authenticator = typeof(SteamAuth))]` names in one of the
    // game's assemblies: found as it is first asked for, made once for a run of the program, and asked on Unity's main
    // thread. A player's build keeps the class and what it sends whole (Editor/PurrAuthenticatorBuild.cs, PurrAuthenticatorLink).
    static class PurrAuthenticators
    {
        static bool looked;
        static global::System.Type kind;
        static MatchAuthenticator made;

        [global::UnityEngine.RuntimeInitializeOnLoadMethod(global::UnityEngine.RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            looked = false; // Play again with no domain reload: the fields are the last play's
            kind = null;
            made = null;
            PurrAuthentication.Name = () => Kind()?.Name;
            PurrAuthentication.Prove = () => Made().Prove();
            PurrAuthentication.Check = async proof =>
            {
                var result = await Made().Check(proof);
                return (result.accepted ? result.account : null, result.message);
            };
        }

        static MatchAuthenticator Made()
        {
            if (made != null) return made;
            try
            {
                return made = (MatchAuthenticator)global::System.Activator.CreateInstance(Kind(), true);
            }
            catch (global::System.Reflection.TargetInvocationException e)
            {
                throw e.InnerException ?? e;
            }
        }

        internal static global::System.Type Kind()
        {
            if (looked) return kind;
            looked = true;
            // The game's C# is in assemblies of any name
#pragma warning disable UAC0005
            foreach (var assembly in global::System.AppDomain.CurrentDomain.GetAssemblies())
#pragma warning restore UAC0005
            {
                if (assembly.IsDynamic || !assembly.IsDefined(typeof(SettingsAttribute), false)) continue;
                foreach (SettingsAttribute settings in assembly.GetCustomAttributes(typeof(SettingsAttribute), false))
                {
                    if (settings.authenticator != null && typeof(MatchAuthenticator).IsAssignableFrom(settings.authenticator)) kind = settings.authenticator;
                }
            }
            return kind;
        }
    }
}
