// Whether the game's code sets a Transform's scale (the facts' "scalesSet").
// A prefab's colliders are baked at the scale the prefab has: where code spawns one at another
// (`Instantiate(p).transform.localScale = s`, folded into its Spawn), purr unity bakes each shaped entity's scale as it
// was made (Box3D.MadeAt), and the package sizes its shapes by the scale it's spawned at. A game whose
// code never sets one bakes what it always did, byte for byte.

using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        bool? scalesSet;

        // A write of `localScale` of Unity's Transform anywhere in the game's code: a view's too, which costs a game
        // that only scales what it shows no more than a spawned body's few numbers
        bool ScalesSet()
        {
            if (scalesSet is bool known)
                return known;
            foreach (var tree in GameTrees("localScale"))
            {
                var m = ModelOf(tree);
                foreach (var name in tree.All<IdentifierNameSyntax>())
                {
                    if (name.Identifier.ValueText != "localScale")
                        continue;
                    ExpressionSyntax at = name.Parent is MemberAccessExpressionSyntax access && access.Name == name ? access : name;
                    if (IsWritten(at) && m.GetSymbolInfo(at).Symbol is IPropertySymbol p && p.ContainingType.Name == "Transform" && IsUnity(p.ContainingType))
                        return (scalesSet = true).Value;
                }
            }
            return (scalesSet = false).Value;
        }

        // The facts' line that says so, to the bake (Identity, the assembly's facts)
        string ScaleFacts() => ScalesSet() ? ",\n  \"scalesSet\": true" : "";
    }
}
