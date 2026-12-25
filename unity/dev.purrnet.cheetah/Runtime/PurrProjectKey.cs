using System;
using System.Collections.Generic;
using System.Reflection;

namespace PurrNet.Cheetah.Unity
{
    // Resolves the PurrNet project public key for rooms on PurrLay (purr/embed.h's project_key)
    // when standalone PurrRunner runs without an IPurrNetwork.
    //
    // Precedence:
    //   1. Explicit key (PurrRunner.projectKey)
    //   2. Player build key baked into the first scene (PurrBuilt.ProjectKey)
    //   3. Editor project setting (PurrRunner.FindProjectKey, hooked by Editor/PurrSettings.cs)
    //   4. PurrServices' linked project key, discovered via reflection with no compile dependency on PurrServices
    //   5. null -> native rooms.c falls back to $PURR_PROJECT_KEY or PurrLay's shared development relay
    internal static class PurrProjectKey
    {
        static bool probed;
        static string servicesKey;
        static bool probedBuild;
        static string servicesBuildKey;

        // Clears cached reflection results (for tests or domain reloads).
        internal static void ResetCache()
        {
            probed = false;
            servicesKey = null;
            probedBuild = false;
            servicesBuildKey = null;
        }

        internal static string Resolve(string explicitKey = null, string builtKey = null, Func<string> settingKey = null)
        {
            var key = Clean(explicitKey);
            if (key != null) return key;
            key = Clean(builtKey ?? PurrBuilt.ProjectKey);
            if (key != null) return key;
            var finder = settingKey ?? PurrRunner.FindProjectKey;
            if (finder != null)
            {
                key = Clean(finder());
                if (key != null) return key;
            }
            return FromPurrServices(false);
        }

        // Used by PurrPlayerBuild when baking PurrBuilt.projectKey into a player's first scene: prefers a build
        // profile key if PurrServices exposes one separately from its editor profile.
        internal static string ResolveForBuild(string settingKey)
        {
            var key = Clean(settingKey);
            if (key != null) return key;
            return FromPurrServices(true) ?? FromPurrServices(false);
        }

        internal static string FromPurrServices(bool forBuild)
        {
            if (forBuild)
            {
                if (probedBuild) return servicesBuildKey;
                probedBuild = true;
                return servicesBuildKey = ProbeLoadedAssemblies(true);
            }
            if (probed) return servicesKey;
            probed = true;
            return servicesKey = ProbeLoadedAssemblies(false);
        }

        static string ProbeLoadedAssemblies(bool forBuild)
        {
            var candidates = new List<Type>();
            try
            {
                // Players' code too, where Unity has no list of the loaded assemblies before 6000.5 (TypeCache is the
                // editor's), and PurrServices' assemblies' names aren't known to be found by: Unity 6000.6's UAC0005
#pragma warning disable UAC0005
                var assemblies = AppDomain.CurrentDomain.GetAssemblies();
#pragma warning restore UAC0005
                for (var i = 0; i < assemblies.Length; i++)
                {
                    var name = assemblies[i].GetName().Name;
                    if (string.IsNullOrEmpty(name)) continue;
                    // Only inspect PurrNet / PurrServices assemblies, never our own simulation assemblies
                    if (name.StartsWith("PurrNet.Cheetah", StringComparison.Ordinal)) continue;
                    if (!name.StartsWith("PurrNet", StringComparison.OrdinalIgnoreCase)
                        && !name.StartsWith("PurrServices", StringComparison.OrdinalIgnoreCase)) continue;
                    Type[] types;
                    try
                    {
                        types = assemblies[i].GetTypes();
                    }
                    catch (ReflectionTypeLoadException e)
                    {
                        types = e.Types;
                    }
                    if (types == null) continue;
                    for (var j = 0; j < types.Length; j++)
                    {
                        if (types[j] != null) candidates.Add(types[j]);
                    }
                }
            }
            catch (Exception)
            {
                return null;
            }
            return ResolveFromTypes(candidates, forBuild);
        }

        static readonly string[] BuildMemberNames =
        {
            "BuildProjectKey", "buildProjectKey", "ProductionProjectKey", "productionProjectKey",
            "BuildPublicKey", "buildPublicKey",
        };

        static readonly string[] MemberNames =
        {
            "ProjectKey", "projectKey", "PurrServicesProjectKey", "PublicKey", "publicKey",
            "ActiveProjectKey", "activeProjectKey", "LinkedProjectKey", "linkedProjectKey",
        };

        static readonly string[] BuildConstantKeys =
        {
            "PurrServices.build.apiKey", "PURRSERVICES_BUILD_PROJECT_KEY", "PurrServices.BuildProjectKey", "BuildProjectKey",
        };

        static readonly string[] ConstantKeys =
        {
            "PURRSERVICES_PROJECT_KEY", "PURR_PROJECT_KEY", "PurrServices.ProjectKey",
            "ProjectKey", "projectKey", "project_key", "PublicKey", "publicKey", "PurrServices.build.apiKey",
        };

        static readonly string[] HolderNames =
        {
            "Instance", "instance", "Current", "current", "Settings", "settings", "Config", "config", "Active", "active",
        };

        static readonly string[] ServiceTypeNames =
        {
            "PurrServices", "PurrServicesSettings", "PurrServicesConfig", "PurrServicesProject",
            "PurrProjectSettings", "PurrServicesConstants", "PurrServicesProjectLink",
        };

        // Pure reflection probe over a supplied type list (kept internal so tests can exercise every path without
        // requiring PurrServices to be installed).
        internal static string ResolveFromTypes(IEnumerable<Type> types, bool forBuild = false)
        {
            if (types == null) return null;
            var memberNames = forBuild ? BuildMemberNames : MemberNames;
            var constantKeys = forBuild ? BuildConstantKeys : ConstantKeys;

            // Pass 1: PurrServices settings/config/facade types
            foreach (var type in types)
            {
                if (type == null || !IsServiceType(type.Name)) continue;
                var found = ReadKeyFromType(type, memberNames);
                if (found != null) return found;
            }

            // Pass 2: PurrNet ApplicationConstants (where PurrServices persists the linked project key for builds)
            foreach (var type in types)
            {
                if (type == null || !string.Equals(type.Name, "ApplicationConstants", StringComparison.Ordinal)) continue;
                var found = ReadKeyFromType(type, memberNames) ?? ReadKeyFromConstants(type, constantKeys);
                if (found != null) return found;
            }

            return null;
        }

        static bool IsServiceType(string name)
        {
            for (var i = 0; i < ServiceTypeNames.Length; i++)
            {
                if (string.Equals(name, ServiceTypeNames[i], StringComparison.Ordinal)) return true;
            }
            return false;
        }

        static string ReadKeyFromType(Type type, string[] memberNames)
        {
            const BindingFlags StaticAny = BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;
            const BindingFlags InstanceAny = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;

            var direct = ReadStringMember(type, null, memberNames, StaticAny);
            if (direct != null) return direct;

            for (var i = 0; i < HolderNames.Length; i++)
            {
                var holder = ReadObjectMember(type, null, HolderNames[i], StaticAny);
                if (holder == null) continue;
                var nested = ReadStringMember(holder.GetType(), holder, memberNames, InstanceAny);
                if (nested != null) return nested;
            }
            return null;
        }

        static string ReadKeyFromConstants(Type type, string[] keys)
        {
            const BindingFlags StaticAny = BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;
            MethodInfo[] methods;
            try
            {
                methods = type.GetMethods(StaticAny);
            }
            catch (Exception)
            {
                return null;
            }

            for (var i = 0; i < methods.Length; i++)
            {
                var m = methods[i];
                var p = m.GetParameters();
                if (m.ReturnType == typeof(string) && p.Length == 1 && p[0].ParameterType == typeof(string)
                    && (m.Name == "Get" || m.Name == "GetString" || m.Name == "GetValue"))
                {
                    for (var k = 0; k < keys.Length; k++)
                    {
                        try
                        {
                            var value = Clean(m.Invoke(null, new object[] { keys[k] }) as string);
                            if (value != null) return value;
                        }
                        catch (Exception)
                        {
                        }
                    }
                }
                else if (m.ReturnType == typeof(bool) && p.Length == 2 && p[0].ParameterType == typeof(string)
                         && p[1].IsOut && p[1].ParameterType == typeof(string).MakeByRefType()
                         && (m.Name == "TryGet" || m.Name == "TryGetString" || m.Name == "TryGetValue"))
                {
                    var args = new object[2];
                    for (var k = 0; k < keys.Length; k++)
                    {
                        args[0] = keys[k];
                        args[1] = null;
                        try
                        {
                            if (m.Invoke(null, args) is bool ok && ok)
                            {
                                var value = Clean(args[1] as string);
                                if (value != null) return value;
                            }
                        }
                        catch (Exception)
                        {
                        }
                    }
                }
            }
            return null;
        }

        static string ReadStringMember(Type type, object instance, string[] names, BindingFlags flags)
        {
            for (var i = 0; i < names.Length; i++)
            {
                try
                {
                    var prop = type.GetProperty(names[i], flags);
                    if (prop != null && prop.PropertyType == typeof(string) && prop.GetIndexParameters().Length == 0)
                    {
                        var value = Clean(prop.GetValue(instance, null) as string);
                        if (value != null) return value;
                    }
                    var field = type.GetField(names[i], flags);
                    if (field != null && field.FieldType == typeof(string))
                    {
                        var value = Clean(field.GetValue(instance) as string);
                        if (value != null) return value;
                    }
                }
                catch (Exception)
                {
                }
            }
            return null;
        }

        static object ReadObjectMember(Type type, object instance, string name, BindingFlags flags)
        {
            try
            {
                var prop = type.GetProperty(name, flags);
                if (prop != null && prop.GetIndexParameters().Length == 0 && prop.PropertyType != typeof(string))
                    return prop.GetValue(instance, null);
                var field = type.GetField(name, flags);
                if (field != null && field.FieldType != typeof(string))
                    return field.GetValue(instance);
            }
            catch (Exception)
            {
            }
            return null;
        }

        // Valid HTTP header value matching purrlay.c's header_safe (printable ASCII without spaces, < 128 bytes).
        internal static string Clean(string raw)
        {
            if (string.IsNullOrWhiteSpace(raw)) return null;
            var trimmed = raw.Trim();
            if (trimmed.Length == 0 || trimmed.Length >= 128) return null;
            for (var i = 0; i < trimmed.Length; i++)
            {
                var c = trimmed[i];
                if (c <= 0x20 || c >= 0x7f) return null;
            }
            return trimmed;
        }
    }
}
