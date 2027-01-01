// Stand-in for the JetBrains annotation UnityEngine.CoreModule carries: PurrNet.Cheetah.Api marks the attributes that hand
// a method to the simulation ([Simulate], [View], [On<T>], [OnChanged], [Command], [ShouldPredict]) with it, so Rider doesn't show such a
// method unused.

using System;

namespace JetBrains.Annotations
{
    [AttributeUsage(AttributeTargets.All, AllowMultiple = true, Inherited = true)]
    public sealed class MeansImplicitUseAttribute : Attribute { }
}
