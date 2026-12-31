// What plain C# finds at each public member of an engine's API: a method the engine runs as it was compiled (Unity's
// Update, Godot's _Process, a button's handler) that calls one of the simulation's. Such a member says so
// (PlainCSharp.Simulated), or does there what its name says. One that does neither is a line that does nothing and says
// nothing, which this finds by reading each member's body, so a member added without an answer is found the day it's
// added, in both engines alike. Unity's editor runs the same file over the package it compiled
// (unity/tests/transports/project/Assets/Transports/PlainCallsTests.cs).

using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Reflection.Emit;

public static class PlainMembers
{
    const string Declared = "a declaration: it runs as its class loads, and the compiler reads it";
    const string Compiled = "C#'s own compiler calls it, in what it makes of an async method";
    const string Stands = "Unity's member that the simulation's component has nothing for: it reads Unity's default";

    // The members whose body is nothing on purpose, and why that is right in plain C#. `Type.*` is each member of it
    static readonly Dictionary<string, string> Right = new Dictionary<string, string>(StringComparer.Ordinal)
    {
        ["Query<TRow>.Indexed"] = "the same rows: a hint to the compiler",
        ["Found<T>.Indexed"] = "the same rows: a hint to the compiler",
        ["List<T>.Indexed"] = "the same list: a hint to the compiler",
        ["Found<T>.Enumerator.Dispose"] = "nothing to let go of",
        ["BehaviorTree<T>.*"] = Declared,
        ["PurrTaskBuilder.*"] = Compiled,
        ["PurrTaskBuilder<T>.*"] = Compiled,
        ["ActionCallbacks.*"] = "only code the lowering writes names it",
        ["PurrJoint2D.OnEnable"] = "the Inspector shows a component's checkbox where it has one",
        ["PurrRigidbody.*"] = Stands,
        ["PurrRigidbody2D.*"] = Stands,
        ["PurrCharacterController.enableOverlapRecovery"] = Stands,
        ["PurrWheelCollider.*"] = Stands,
        ["PurrCar.*"] = Stands,
        ["PurrCharacterController2D.*"] = Stands,
        ["PurrNavMeshAgent.*"] = Stands,
        ["PurrJoint.autoConfigureConnectedOrientation"] = Stands,
        ["PurrJoint.connectedOrientation"] = Stands,
        ["PurrHingeJoint2D.limitState"] = Stands,
        ["PurrHingeJoint2D.GetMotorTorque"] = Stands,
        ["PurrSliderJoint2D.limitState"] = Stands,
        ["PurrSliderJoint2D.GetMotorForce"] = Stands,
        ["PurrWheelJoint2D.GetMotorTorque"] = Stands,
    };

    static bool IsRight(string member) => Right.ContainsKey(member) || Right.ContainsKey(member.Substring(0, member.LastIndexOf('.')) + ".*");

    /// <summary>Every public or protected member of the assembly's public types that has a body, by the name a developer knows it by.</summary>
    public static IEnumerable<(string name, MethodBase method)> Of(Assembly api)
    {
        const BindingFlags all = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.Static | BindingFlags.DeclaredOnly;
        foreach (var type in api.GetExportedTypes().OrderBy(t => t.FullName, StringComparer.Ordinal))
        {
            // What an attribute is made with is read out of the source
            if (typeof(Attribute).IsAssignableFrom(type) || type.IsInterface || typeof(Delegate).IsAssignableFrom(type)) continue;
            foreach (var method in type.GetMethods(all).Cast<MethodBase>().Concat(type.GetConstructors(all)))
            {
                if (!(method.IsPublic || method.IsFamily || method.IsFamilyOrAssembly) || method.IsAbstract || method.GetMethodBody() == null) continue;
                yield return (Named(OfAnother(method) ?? type) + "." + Member(type, method), method);
            }
        }
    }

    /// <summary>The members that do nothing and don't say so.</summary>
    public static List<string> Silent(Assembly api)
    {
        return Of(api).Where(m => Idle(m.method) && !IsRight(m.name)).Select(m => m.name).Distinct().ToList();
    }

    /// <summary>
    /// What is wrong with the members that say they are the simulation's: each is called, and has to throw naming itself and
    /// where it may be called.
    /// </summary>
    public static List<string> Missaid(Assembly api)
    {
        var problems = new List<string>();
        foreach (var (name, method) in Of(api))
        {
            if (!Says(method)) continue;
            var said = Called(method, out var skipped);
            if (skipped != null) problems.Add($"{name}: can't be called here ({skipped})");
            else if (said == null) problems.Add($"{name}: returned, and has to throw");
            else if (!(said is InvalidOperationException) || !Where.Any(where => said.Message.Contains(where)))
                problems.Add($"{name}: {said.GetType().Name}: {said.Message}");
            else if (!Itself(name, method, said.Message.Substring(0, said.Message.IndexOf(" only works in ", StringComparison.Ordinal))))
                problems.Add($"{name}: names another member: {said.Message}");
        }
        return problems;
    }

    // Where the simulation's members may be called, and where those of this machine's own entities
    static readonly string[] Where =
    {
        " only works in simulated code: a [Simulate], [On<T>] or [Command] method, or a method one of those calls.",
        " only works in simulated code that this machine runs for itself. Call it in a static [View, Native] method.",
    };

    // Whether what a member called itself is what its line is to a developer: its type and its name, whatever generic
    // arguments either is written with. An operator and a loop have no name of their own, and say their type's or
    // "operator"; an extension may say the class it is in, or where it is any type's its name alone; FindAll<T>() is
    // Found<T>, and a simulated class's Spawn is Match's.
    static bool Itself(string name, MethodBase method, string said)
    {
        string called = Plainly(said), member = Plainly(name);
        string type = member.Substring(0, member.LastIndexOf('.'));
        if (called == member) return true;
        if (OfAnother(method) is Type on)
            return called == method.DeclaringType.Name + "." + method.Name || on.Name == "ISimulatedNode" && called == "SimulatedIdentity." + method.Name;
        if (method.IsDefined(typeof(System.Runtime.CompilerServices.ExtensionAttribute), false)) return called == method.Name;
        if (method.Name.StartsWith("op_", StringComparison.Ordinal)) return called == type || called == type + ".operator";
        if (method.Name == "GetEnumerator" || type.EndsWith(".Enumerator", StringComparison.Ordinal)) return called == type.Split('.')[0];
        if (method.Name == "get_Item" || method.Name == "set_Item") return called == type + ".this[]";
        if (type == "Found") return called == "FindAll." + method.Name;
        return method.Name == "Spawn" && called == "Match.Spawn";
    }

    static string Plainly(string name)
    {
        var plain = new System.Text.StringBuilder();
        int depth = 0;
        foreach (char c in name)
        {
            if (c == '<') depth++;
            else if (c == '>') depth--;
            else if (depth == 0 && c != '(' && c != ')') plain.Append(c);
        }
        return plain.ToString();
    }

    // An extension method's type is the one it is called on: `entity.Snap(value)`, `aim.fire.Down()`
    static Type OfAnother(MethodBase method)
    {
        if (!method.IsDefined(typeof(System.Runtime.CompilerServices.ExtensionAttribute), false)) return null;
        var on = method.GetParameters()[0].ParameterType;
        if (on.IsByRef) on = on.GetElementType();
        return on.IsGenericParameter ? on.GetGenericParameterConstraints().FirstOrDefault(c => c != typeof(ValueType)) : on;
    }

    static string Named(Type type)
    {
        if (type == typeof(bool)) return "bool";
        string name = type.Name;
        int tick = name.IndexOf('`');
        if (tick >= 0) name = name.Substring(0, tick);
        var own = type.GetGenericArguments().Skip(type.DeclaringType?.GetGenericArguments().Length ?? 0).ToArray();
        if (own.Length > 0) name += "<" + string.Join(", ", own.Select(a => a.Name)) + ">";
        return type.DeclaringType != null && type.DeclaringType.Name != "Events" ? Named(type.DeclaringType) + "." + name : name;
    }

    static string Member(Type type, MethodBase method)
    {
        if (method.IsConstructor) return type.Name.Split('`')[0];
        foreach (var prefix in new[] { "get_", "set_", "add_", "remove_" })
            if (method.IsSpecialName && method.Name.StartsWith(prefix, StringComparison.Ordinal))
                return method.Name.Substring(prefix.Length);
        return method.Name;
    }

    static readonly Dictionary<short, OpCode> Codes = typeof(OpCodes).GetFields(BindingFlags.Public | BindingFlags.Static)
        .Select(f => (OpCode)f.GetValue(null)).ToDictionary(c => c.Value);

    static IEnumerable<(OpCode code, int token)> Body(MethodBase method)
    {
        var il = method.GetMethodBody().GetILAsByteArray();
        for (int at = 0; at < il.Length;)
        {
            short value = il[at++];
            if (value == 0xFE) value = unchecked((short)(0xFE00 | il[at++]));
            var code = Codes[value];
            int token = 0;
            switch (code.OperandType)
            {
                case OperandType.InlineNone: break;
                case OperandType.ShortInlineBrTarget: case OperandType.ShortInlineI: case OperandType.ShortInlineVar: at += 1; break;
                case OperandType.InlineVar: at += 2; break;
                case OperandType.InlineI8: case OperandType.InlineR: at += 8; break;
                case OperandType.InlineSwitch: at += 4 + 4 * BitConverter.ToInt32(il, at); break;
                default: token = BitConverter.ToInt32(il, at); at += 4; break;
            }
            yield return (code, token);
        }
    }

    static MethodBase Target(MethodBase method, int token)
    {
        var ofType = method.DeclaringType.IsGenericType ? method.DeclaringType.GetGenericArguments() : null;
        return method.Module.ResolveMethod(token, ofType, method.IsGenericMethod ? method.GetGenericArguments() : null);
    }

    // Whether a body gives back what it was given, a default or nothing at all, having asked and changed nothing
    static bool Idle(MethodBase method)
    {
        foreach (var (code, token) in Body(method))
        {
            string name = code.Name;
            if (name == "nop" || name == "ret" || name == "dup" || name == "pop" || name == "initobj" || name == "ldobj" || name == "stobj" || name == "ldnull" || name == "ldstr"
                || name.StartsWith("ldarg", StringComparison.Ordinal) || name.StartsWith("starg", StringComparison.Ordinal) || name.StartsWith("ldloc", StringComparison.Ordinal)
                || name.StartsWith("stloc", StringComparison.Ordinal) || name.StartsWith("ldc", StringComparison.Ordinal) || name.StartsWith("stind", StringComparison.Ordinal)
                || name == "br" || name == "br.s") continue;
            if (code == OpCodes.Call && Target(method, token) is var target)
            {
                // An empty array, and the constructor of what a class derives from
                if (target.DeclaringType == typeof(Array) && target.Name == "Empty") continue;
                if (method.IsConstructor && target.IsConstructor) return false;
                // Another member of the API's, which is looked at itself
                if (target.DeclaringType.Assembly == method.DeclaringType.Assembly && target.GetMethodBody() != null && target != method && Idle(target)) continue;
            }
            return false;
        }
        return true;
    }

    static bool Says(MethodBase method) => Body(method).Any(op => op.code == OpCodes.Call && Target(method, op.token) is var target
        && target.Name == "Simulated" && target.DeclaringType.Name == "PlainCSharp");

    static Exception Called(MethodBase method, out string skipped)
    {
        skipped = null;
        try
        {
            var type = method.DeclaringType;
            if (type.ContainsGenericParameters)
            {
                type = Closed(type);
                method = MethodBase.GetMethodFromHandle(method.MethodHandle, type.TypeHandle);
            }
            if (method is MethodInfo open && open.ContainsGenericParameters)
                method = open.MakeGenericMethod(open.GetGenericArguments().Select(Fitting).ToArray());
            var given = method.GetParameters().Select(p => Default(p.ParameterType.IsByRef ? p.ParameterType.GetElementType() : p.ParameterType)).ToArray();
            object self = method.IsStatic || method.IsConstructor ? null : Made(type);
            if (method is ConstructorInfo made) made.Invoke(given);
            else if (((MethodInfo)method).ReturnType.IsByRef) CallOfRef((MethodInfo)method, self, given);
            else method.Invoke(self, given);
            return null;
        }
        catch (TargetInvocationException e) { return e.InnerException; }
        catch (Exception e) when (e is ArgumentException || e is NotSupportedException || e is MissingMethodException || e is InvalidOperationException)
        {
            skipped = e.Message;
            return null;
        }
    }

    /// <summary>Makes a class a member is called on. Unity's test makes a component on an object, as Unity has them made.</summary>
    public static Func<Type, object> Make = type => Activator.CreateInstance(type, true);

    // Mono's reflection calls nothing that gives a ref
    static void CallOfRef(MethodInfo method, object self, object[] given)
    {
        var caller = new DynamicMethod("Call", null, new[] { typeof(object), typeof(object[]) }, typeof(PlainMembers).Module, true);
        var il = caller.GetILGenerator();
        if (!method.IsStatic)
        {
            il.Emit(OpCodes.Ldarg_0);
            il.Emit(method.DeclaringType.IsValueType ? OpCodes.Unbox : OpCodes.Castclass, method.DeclaringType);
        }
        var parameters = method.GetParameters();
        for (int i = 0; i < parameters.Length; i++)
        {
            il.Emit(OpCodes.Ldarg_1);
            il.Emit(OpCodes.Ldc_I4, i);
            il.Emit(OpCodes.Ldelem_Ref);
            il.Emit(OpCodes.Unbox_Any, parameters[i].ParameterType);
        }
        il.Emit(OpCodes.Call, method);
        il.Emit(OpCodes.Pop);
        il.Emit(OpCodes.Ret);
        var call = (Action<object, object[]>)caller.CreateDelegate(typeof(Action<object, object[]>));
        try { call(self, given); }
        catch (Exception e) { throw new TargetInvocationException(e); }
    }

    static object Default(Type type) => type.IsValueType && Nullable.GetUnderlyingType(type) == null && !type.IsByRefLike ? Activator.CreateInstance(type) : null;

    static object Made(Type type)
    {
        if (type.IsValueType) return Activator.CreateInstance(type);
        if (type.IsAbstract)
            foreach (var t in Known)
                if (type.IsAssignableFrom(t)) return Make(t);
        return Make(type);
    }

    static Type Closed(Type type) => type.GetGenericTypeDefinition().MakeGenericType(type.GetGenericArguments().Select(Fitting).ToArray());

    /// <summary>The caller's classes that fit the API's constraints: one derived from each base. A struct is made here (Struct).</summary>
    public static Type[] Known = Type.EmptyTypes;

    enum Either { One, Other }

    static readonly ModuleBuilder Module = AssemblyBuilder.DefineDynamicAssembly(new AssemblyName("PlainMembers.Structs"), AssemblyBuilderAccess.Run).DefineDynamicModule("Structs");
    static readonly Dictionary<string, Type> Structs = new Dictionary<string, Type>(StringComparer.Ordinal);

    // A struct that is an event, a component, a row, a scene: made as this runs, since one declared in an assembly of a game's is
    // part of the game
    static Type Struct(Type[] interfaces)
    {
        var name = "Of" + string.Concat(interfaces.Select(i => i.Name));
        if (Structs.TryGetValue(name, out var made)) return made;
        var type = Module.DefineType(name, TypeAttributes.Public | TypeAttributes.Sealed | TypeAttributes.SequentialLayout, typeof(ValueType), interfaces);
        type.DefineField("value", typeof(int), FieldAttributes.Public);
        return Structs[name] = type.CreateTypeInfo().AsType();
    }

    static Type Fitting(Type parameter)
    {
        var wanted = parameter.GetGenericParameterConstraints();
        bool value = (parameter.GenericParameterAttributes & GenericParameterAttributes.NotNullableValueTypeConstraint) != 0;
        bool reference = (parameter.GenericParameterAttributes & GenericParameterAttributes.ReferenceTypeConstraint) != 0;
        if (wanted.Contains(typeof(Enum))) return typeof(Either);
        foreach (var type in Known.Concat(new[] { typeof(int), typeof(string) }))
        {
            if (value && !type.IsValueType || reference && type.IsValueType) continue;
            if (wanted.All(w => w == typeof(ValueType) || w.ContainsGenericParameters || w.IsAssignableFrom(type))) return type;
        }
        return reference ? typeof(string) : Struct(wanted.Where(w => w.IsInterface && !w.ContainsGenericParameters).ToArray());
    }
}
