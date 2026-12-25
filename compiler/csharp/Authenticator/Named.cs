using System;
using System.IO;
using System.Reflection.Metadata;
using System.Reflection.PortableExecutable;

namespace PurrNet.Cheetah.CSharp.Authenticator
{
    // The class a game names, [assembly: Settings(authenticator = typeof(SteamAuth))], read from its compiled assembly
    static class Named
    {
        /// <summary>The class and its assembly's name (null: the one read), or (null, null) where it names none.</summary>
        public static (string type, string assembly) In(string path)
        {
            using var pe = new PEReader(new MemoryStream(File.ReadAllBytes(path)));
            var metadata = pe.GetMetadataReader();
            foreach (var handle in metadata.GetAssemblyDefinition().GetCustomAttributes())
            {
                var attribute = metadata.GetCustomAttribute(handle);
                if (attribute.Constructor.Kind != HandleKind.MemberReference) continue;
                var parent = metadata.GetMemberReference((MemberReferenceHandle)attribute.Constructor).Parent;
                if (parent.Kind != HandleKind.TypeReference) continue;
                var type = metadata.GetTypeReference((TypeReferenceHandle)parent);
                if (metadata.GetString(type.Name) != "SettingsAttribute" || metadata.GetString(type.Namespace) != "PurrNet.Cheetah") continue;
                foreach (var argument in attribute.DecodeValue(new Types()).NamedArguments)
                {
                    if (argument.Name != "authenticator" || argument.Value is not string named) continue;
                    var comma = named.IndexOf(',');
                    return comma < 0 ? (named, null) : (named.Substring(0, comma).Trim(), named.Substring(comma + 1).Split(',')[0].Trim());
                }
            }
            return (null, null);
        }

        // A type is its name here: what the attribute's other settings are is nobody's question, but for an enum's size
        sealed class Types : ICustomAttributeTypeProvider<string>
        {
            public string GetPrimitiveType(PrimitiveTypeCode code) => code.ToString();
            public string GetSystemType() => "System.Type";
            public string GetSZArrayType(string element) => element + "[]";
            public string GetTypeFromDefinition(MetadataReader r, TypeDefinitionHandle handle, byte kind) => r.GetString(r.GetTypeDefinition(handle).Name);
            public string GetTypeFromReference(MetadataReader r, TypeReferenceHandle handle, byte kind) => r.GetString(r.GetTypeReference(handle).Name);
            public string GetTypeFromSerializedName(string name) => name;
            public PrimitiveTypeCode GetUnderlyingEnumType(string type) => PrimitiveTypeCode.Int32; // The package's, all of them
            public bool IsSystemType(string type) => type == "System.Type";
        }
    }
}
