namespace PurrNet.Cheetah.Unity
{
    // The game's MatchAuthenticator, which `[assembly: Settings(authenticator = typeof(SteamAuth))]` names in one of the
    // game's assemblies, or Project Settings where the game's C# has no such attribute (PurrAuthentication.Project): found
    // as it is first asked for, made once for a run of the program, and asked on Unity's main thread. A player's build
    // keeps the class and what it sends whole (Editor/PurrAuthenticatorBuild.cs, PurrAuthenticatorLink).
    //
    // One that is named and isn't there is asked all the same, and refuses everyone, saying why: with no check, anyone
    // could join.
    static class PurrAuthenticators
    {
        static bool looked, coded; // Whether the game's C# has the attribute, which is all of its settings
        static global::System.Type kind;
        static string project;     // What Project Settings names, as last looked for, and the class or why there is none
        static global::System.Type projects;
        static MatchAuthenticator made;

        [global::UnityEngine.RuntimeInitializeOnLoadMethod(global::UnityEngine.RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            looked = coded = false; // Play again with no domain reload: the fields are the last play's
            kind = projects = null;
            project = null;
            made = null;
            PurrAuthentication.Name = () => Kind(out var wrong)?.Name ?? (wrong != null ? PurrAuthentication.Project : null);
            PurrAuthentication.Prove = () => Made().Prove();
            PurrAuthentication.Check = async proof =>
            {
                var result = await Made().Check(proof);
                return (result.accepted ? result.account : null, result.message);
            };
        }

        static MatchAuthenticator Made()
        {
            var its = Kind(out var wrong);
            if (its == null) throw new global::System.InvalidOperationException(wrong);
            if (made != null && made.GetType() == its) return made;
            try
            {
                return made = (MatchAuthenticator)global::System.Activator.CreateInstance(its, true);
            }
            catch (global::System.Reflection.TargetInvocationException e)
            {
                throw e.InnerException ?? e;
            }
        }

        // The class, or null for a game that names none; `wrong` where one is named and isn't there
        internal static global::System.Type Kind(out string wrong)
        {
            wrong = null;
            if (!looked) Look();
            if (kind != null) return kind;
            var named = PurrAuthentication.Project;
            if (named.Length == 0) return null;
            if (coded)
            {
                wrong = $"Project Settings > PurrNet Cheetah > Match has the authenticator {named}, but the game's [assembly: Settings] leaves it out, so nobody can join. Add it to the attribute, or press Clear on that page.";
                return null;
            }
            if (project != named)
            {
                project = named;
                projects = Find(named);
            }
            if (projects == null) wrong = $"The authenticator {named} isn't in the game's scripts, so nobody can join. Pick another in Project Settings > PurrNet Cheetah > Match, or None to let anyone join.";
            return projects;
        }

        static void Look()
        {
            looked = true;
            // The game's C# is in assemblies of any name
#pragma warning disable UAC0005
            foreach (var assembly in global::System.AppDomain.CurrentDomain.GetAssemblies())
#pragma warning restore UAC0005
            {
                if (assembly.IsDynamic || !assembly.IsDefined(typeof(SettingsAttribute), false)) continue;
                coded = true;
                foreach (SettingsAttribute settings in assembly.GetCustomAttributes(typeof(SettingsAttribute), false))
                {
                    if (settings.authenticator != null && typeof(MatchAuthenticator).IsAssignableFrom(settings.authenticator)) kind = settings.authenticator;
                }
            }
        }

        static global::System.Type Find(string named)
        {
#pragma warning disable UAC0005
            foreach (var assembly in global::System.AppDomain.CurrentDomain.GetAssemblies())
#pragma warning restore UAC0005
            {
                if (assembly.IsDynamic) continue;
                var type = assembly.GetType(named, false);
                if (type != null && !type.IsAbstract && typeof(MatchAuthenticator).IsAssignableFrom(type)) return type;
            }
            return null;
        }
    }
}
