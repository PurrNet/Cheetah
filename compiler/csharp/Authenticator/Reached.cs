using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Reflection.Emit;
using System.Reflection.Metadata;
using System.Reflection.Metadata.Ecma335;
using System.Reflection.PortableExecutable;

namespace PurrNet.Cheetah.CSharp.Authenticator
{
    // What a check reaches as it runs, read from the compiled code: its constructors and ValidateClientPayload, and what
    // they call in the game's own assemblies. Nothing of the engine may be there, since the program beside a dedicated
    // server has none. GetClientPayload is the joining machine's, so the engine in it is fine.
    sealed class Reached
    {
        sealed class Module
        {
            public string path;
            public PEReader pe;
            public MetadataReader metadata, lines;
            public Dictionary<string, TypeDefinitionHandle> types = new();
        }

        static readonly Dictionary<int, OpCode> codes = typeof(OpCodes).GetFields(BindingFlags.Public | BindingFlags.Static)
            .Select(f => (OpCode)f.GetValue(null)).ToDictionary(c => (int)(ushort)c.Value);

        readonly List<string> folders;
        readonly Dictionary<string, Module> modules = new(StringComparer.OrdinalIgnoreCase);
        readonly HashSet<(Module, int)> seen = new();
        readonly Queue<(Module, MethodDefinitionHandle)> waiting = new();
        readonly List<string> problems = new();

        readonly string system, cpu; // As .NET's packages name them: win, linux, osx; x64, arm64

        public Reached(List<string> folders, string system, string cpu)
        {
            this.folders = folders;
            this.system = system;
            this.cpu = cpu;
        }

        // The game's assemblies to have beside the server: the authenticator's, and every one they name that is neither
        // the engine's nor .NET's own
        public IEnumerable<string> Assemblies
        {
            get
            {
                var all = new HashSet<Module>(modules.Values.Where(m => m != null));
                var next = new Queue<Module>(all);
                while (next.Count > 0)
                {
                    var module = next.Dequeue();
                    foreach (var handle in module.metadata.AssemblyReferences)
                    {
                        var found = Find(module.metadata.GetString(module.metadata.GetAssemblyReference(handle).Name));
                        if (found != null && all.Add(found)) next.Enqueue(found);
                    }
                }
                return all.Select(m => m.path).ToList();
            }
        }

        // ...and the native libraries those assemblies call (Steamworks' steam_api64), the server's system's, where one of
        // the folders has them, or a package's own folder for that system in one
        public IEnumerable<string> Natives
        {
            get
            {
                var found = new HashSet<string>();
                var end = system == "win" ? ".dll" : system == "osx" ? ".dylib" : ".so";
                var places = folders.Concat(folders.Select(f => Path.Combine(f, "runtimes", system + "-" + cpu, "native"))).ToList();
                foreach (var path in Assemblies)
                {
                    using var pe = new PEReader(new MemoryStream(File.ReadAllBytes(path)));
                    var metadata = pe.GetMetadataReader();
                    for (var row = 1; row <= metadata.GetTableRowCount(TableIndex.ModuleRef); row++)
                    {
                        var name = metadata.GetString(metadata.GetModuleReference(MetadataTokens.ModuleReferenceHandle(row)).Name);
                        if (name.Length == 0 || name.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0) continue;
                        var names = new List<string> { name + end, "lib" + name + end };
                        if (name.EndsWith(end, StringComparison.OrdinalIgnoreCase) || name.Contains(end + ".")) names.Insert(0, name);
                        var native = places.SelectMany(f => names.Select(n => Path.Combine(f, n))).FirstOrDefault(File.Exists);
                        if (native != null) found.Add(native);
                    }
                }
                return found;
            }
        }

        public List<string> From(string assembly, string name)
        {
            var module = Open(assembly);
            modules[Path.GetFileNameWithoutExtension(assembly)] = module;
            if (!module.types.TryGetValue(name, out var type))
            {
                problems.Add($"purr-auth: error: the authenticator {name} isn't in {assembly}. Compile the game's scripts and build the server again");
                return problems;
            }
            var made = false;
            for (var at = (module, type); ;)
            {
                var definition = at.module.metadata.GetTypeDefinition(at.type);
                foreach (var handle in definition.GetMethods())
                {
                    var method = at.module.metadata.GetMethodDefinition(handle);
                    var called = at.module.metadata.GetString(method.Name);
                    if (called == "ValidateClientPayload" || called == ".ctor" || called == ".cctor") Visit(at.module, handle);
                    if (at.type == type && called == ".ctor" && method.GetParameters().Count(p => at.module.metadata.GetParameter(p).SequenceNumber > 0) == 0) made = true;
                }
                // A class of the game's own between this one and the package's
                var (parentModule, parent) = definition.BaseType.IsNil ? default : TypeOf(at.module, definition.BaseType);
                if (parentModule == null || FullName(parentModule.metadata, parent).StartsWith("PurrNet.Cheetah.", StringComparison.Ordinal)) break;
                at = (parentModule, parent);
            }
            if (!made) problems.Add($"purr-auth: error: {name} needs a constructor without parameters, so the server can create it");
            while (waiting.Count > 0)
            {
                var (at, handle) = waiting.Dequeue();
                Read(at, handle);
            }
            return problems;
        }

        static bool Engine(string assembly)
        {
            return assembly.StartsWith("UnityEngine", StringComparison.Ordinal) || assembly.StartsWith("UnityEditor", StringComparison.Ordinal)
                || assembly.StartsWith("GodotSharp", StringComparison.Ordinal);
        }

        static Module Open(string path)
        {
            var module = new Module { path = path, pe = new PEReader(new MemoryStream(File.ReadAllBytes(path))) };
            module.metadata = module.pe.GetMetadataReader();
            foreach (var handle in module.metadata.TypeDefinitions) module.types[FullName(module.metadata, handle)] = handle;
            try
            {
                if (module.pe.TryOpenAssociatedPortablePdb(path, p => File.Exists(p) ? new MemoryStream(File.ReadAllBytes(p)) : null, out var pdb, out _))
                    module.lines = pdb.GetMetadataReader();
            }
            catch (BadImageFormatException)
            {
                // Lines of another kind: what's found is said with its method alone
            }
            return module;
        }

        Module Find(string assembly)
        {
            if (Engine(assembly)) return null;
            if (modules.TryGetValue(assembly, out var known)) return known;
            var framework = Path.GetDirectoryName(typeof(object).Assembly.Location);
            var path = File.Exists(Path.Combine(framework, assembly + ".dll")) ? null
                : folders.Select(f => Path.Combine(f, assembly + ".dll")).FirstOrDefault(File.Exists);
            return modules[assembly] = path != null ? Open(path) : null;
        }

        static string FullName(MetadataReader m, TypeDefinitionHandle handle)
        {
            var type = m.GetTypeDefinition(handle);
            var name = m.GetString(type.Name);
            var outer = type.GetDeclaringType();
            if (!outer.IsNil) return FullName(m, outer) + "+" + name;
            var space = m.GetString(type.Namespace);
            return space.Length > 0 ? space + "." + name : name;
        }

        static string FullName(MetadataReader m, TypeReferenceHandle handle)
        {
            var type = m.GetTypeReference(handle);
            var name = m.GetString(type.Name);
            if (type.ResolutionScope.Kind == HandleKind.TypeReference) return FullName(m, (TypeReferenceHandle)type.ResolutionScope) + "+" + name;
            var space = m.GetString(type.Namespace);
            return space.Length > 0 ? space + "." + name : name;
        }

        static string AssemblyOf(MetadataReader m, TypeReferenceHandle handle)
        {
            var scope = m.GetTypeReference(handle).ResolutionScope;
            return scope.Kind switch
            {
                HandleKind.TypeReference => AssemblyOf(m, (TypeReferenceHandle)scope),
                HandleKind.AssemblyReference => m.GetString(m.GetAssemblyReference((AssemblyReferenceHandle)scope).Name),
                _ => "",
            };
        }

        // The type a token names where it's the game's own; of List<Player>, List's
        (Module module, TypeDefinitionHandle type) TypeOf(Module module, EntityHandle token)
        {
            switch (token.Kind)
            {
                case HandleKind.TypeDefinition:
                    return (module, (TypeDefinitionHandle)token);
                case HandleKind.TypeReference:
                    var reference = (TypeReferenceHandle)token;
                    var there = Find(AssemblyOf(module.metadata, reference));
                    return there != null && there.types.TryGetValue(FullName(module.metadata, reference), out var found) ? (there, found) : default;
                case HandleKind.TypeSpecification:
                    foreach (var named in Named(module, module.metadata.GetTypeSpecification((TypeSpecificationHandle)token).Signature))
                        return TypeOf(module, named);
                    return default;
                default:
                    return default;
            }
        }

        // Every type a signature names, the first the outermost
        static IEnumerable<EntityHandle> Named(Module module, BlobHandle signature)
        {
            var names = new List<EntityHandle>();
            var blob = module.metadata.GetBlobReader(signature);
            while (blob.RemainingBytes > 0)
            {
                var code = blob.ReadByte();
                if (code != (byte)SignatureTypeKind.Class && code != (byte)SignatureTypeKind.ValueType) continue;
                try
                {
                    var name = blob.ReadTypeHandle();
                    if (!name.IsNil) names.Add(name);
                }
                catch (BadImageFormatException)
                {
                    break; // A count that looked like a type
                }
            }
            return names;
        }

        void Visit(Module module, MethodDefinitionHandle method)
        {
            if (seen.Add((module, MetadataTokens.GetToken(method)))) waiting.Enqueue((module, method));
        }

        // Code the compiler moved out of a method (an async method's, a lambda's) is in a type nested beside it
        void VisitMade(Module module, TypeDefinitionHandle type)
        {
            var definition = module.metadata.GetTypeDefinition(type);
            if (definition.GetDeclaringType().IsNil || !module.metadata.GetString(definition.Name).StartsWith("<", StringComparison.Ordinal)) return;
            if (module.metadata.GetString(definition.Name) == "<>c") return; // Every lambda of the class: each is named where it's used
            foreach (var method in definition.GetMethods()) Visit(module, method);
        }

        void Read(Module module, MethodDefinitionHandle handle)
        {
            var m = module.metadata;
            var method = m.GetMethodDefinition(handle);
            if (method.RelativeVirtualAddress == 0) return;
            var il = module.pe.GetMethodBody(method.RelativeVirtualAddress).GetILReader();
            while (il.RemainingBytes > 0)
            {
                var offset = il.Offset;
                int value = il.ReadByte();
                if (value == 0xFE) value = 0xFE00 | il.ReadByte();
                var code = codes[value];
                switch (code.OperandType)
                {
                    case OperandType.InlineNone: break;
                    case OperandType.ShortInlineBrTarget:
                    case OperandType.ShortInlineI:
                    case OperandType.ShortInlineVar: il.ReadByte(); break;
                    case OperandType.InlineVar: il.ReadInt16(); break;
                    case OperandType.InlineI8:
                    case OperandType.InlineR: il.ReadInt64(); break;
                    case OperandType.InlineSwitch:
                        for (var n = il.ReadInt32(); n > 0; n--) il.ReadInt32();
                        break;
                    case OperandType.InlineField:
                    case OperandType.InlineMethod:
                    case OperandType.InlineTok:
                    case OperandType.InlineType:
                        Token(module, handle, offset, MetadataTokens.EntityHandle(il.ReadInt32()));
                        break;
                    default: il.ReadInt32(); break;
                }
            }
        }

        void Token(Module module, MethodDefinitionHandle from, int offset, EntityHandle token)
        {
            var m = module.metadata;
            switch (token.Kind)
            {
                case HandleKind.MethodDefinition:
                    Visit(module, (MethodDefinitionHandle)token);
                    VisitStatics(module, m.GetMethodDefinition((MethodDefinitionHandle)token).GetDeclaringType());
                    break;
                case HandleKind.FieldDefinition:
                    VisitStatics(module, m.GetFieldDefinition((FieldDefinitionHandle)token).GetDeclaringType());
                    break;
                case HandleKind.TypeDefinition:
                    VisitMade(module, (TypeDefinitionHandle)token);
                    break;
                case HandleKind.TypeReference:
                    Used(module, from, offset, (TypeReferenceHandle)token, null);
                    break;
                case HandleKind.TypeSpecification:
                    foreach (var named in Named(module, m.GetTypeSpecification((TypeSpecificationHandle)token).Signature)) Token(module, from, offset, named);
                    break;
                case HandleKind.MethodSpecification:
                    var spec = m.GetMethodSpecification((MethodSpecificationHandle)token);
                    foreach (var named in Named(module, spec.Signature)) Token(module, from, offset, named);
                    Token(module, from, offset, spec.Method);
                    break;
                case HandleKind.MemberReference:
                    var member = m.GetMemberReference((MemberReferenceHandle)token);
                    var name = m.GetString(member.Name);
                    if (member.Parent.Kind == HandleKind.TypeReference && Used(module, from, offset, (TypeReferenceHandle)member.Parent, name)) break;
                    if (member.Parent.Kind == HandleKind.TypeSpecification) Token(module, from, offset, member.Parent);
                    var (there, type) = TypeOf(module, member.Parent);
                    if (there == null) break;
                    VisitStatics(there, type);
                    if (member.GetKind() != MemberReferenceKind.Method) break;
                    // By its name alone, whatever it takes: an overload more than is called
                    foreach (var method in there.metadata.GetTypeDefinition(type).GetMethods())
                        if (there.metadata.GetString(there.metadata.GetMethodDefinition(method).Name) == name) Visit(there, method);
                    break;
            }
        }

        // A type touched runs its static constructor
        void VisitStatics(Module module, TypeDefinitionHandle type)
        {
            foreach (var method in module.metadata.GetTypeDefinition(type).GetMethods())
                if (module.metadata.GetString(module.metadata.GetMethodDefinition(method).Name) == ".cctor") Visit(module, method);
        }

        bool Used(Module module, MethodDefinitionHandle from, int offset, TypeReferenceHandle type, string member)
        {
            if (!Engine(AssemblyOf(module.metadata, type))) return false;
            var engine = AssemblyOf(module.metadata, type).StartsWith("Godot", StringComparison.Ordinal) ? "Godot" : "Unity";
            var name = module.metadata.GetString(module.metadata.GetTypeReference(type).Name);
            var what = member == null || member == ".ctor" ? name
                : name + "." + (member.StartsWith("get_", StringComparison.Ordinal) || member.StartsWith("set_", StringComparison.Ordinal) ? member.Substring(4) : member);
            var instead = name == "Debug" || name == "GD" ? "Use Console.WriteLine"
                : name == "JsonUtility" || name == "Json" ? "Use System.Text.Json, or a JSON library that doesn't need the engine"
                : name.StartsWith("UnityWebRequest", StringComparison.Ordinal) || name.StartsWith("Http", StringComparison.Ordinal) ? "Use System.Net.Http.HttpClient"
                : "Do it without the engine, or in GetClientPayload, which runs on the joining machine";
            var problem = $"{Where(module, from, offset)}error PCS1100: `{what}` needs {engine}, but a dedicated server checks players without it. {instead}";
            if (!problems.Contains(problem)) problems.Add(problem);
            return true;
        }

        static string Where(Module module, MethodDefinitionHandle method, int offset)
        {
            if (module.lines != null)
            {
                var at = module.lines.GetMethodDebugInformation(method.ToDebugInformationHandle()).GetSequencePoints()
                    .Where(p => !p.IsHidden && p.Offset <= offset).OrderBy(p => p.Offset).Cast<SequencePoint?>().LastOrDefault();
                if (at != null)
                    return $"{module.lines.GetString(module.lines.GetDocument(at.Value.Document).Name)}({at.Value.StartLine},{at.Value.StartColumn}): ";
            }
            var definition = module.metadata.GetMethodDefinition(method);
            return FullName(module.metadata, definition.GetDeclaringType()) + "." + module.metadata.GetString(definition.Name) + ": ";
        }
    }
}
