// What a node of a C# game is given as its script to be a PurrNavigationAgent3D. Godot attaches the classes of the game's
// own assembly alone, which this file is compiled into, each by its file's name. The agent itself is the API's
// (Api/PurrNavigationAgent3D.cs), and it's that one the game's code names. GDScript's is runtime/purr_navigation_agent_3d.gd.
using Godot;

namespace PurrNet.Cheetah.Attached
{
    [Icon("res://addons/purr/icons/PurrNavigationAgent3D.svg")]
    public partial class PurrNavigationAgent3D : global::PurrNet.Cheetah.PurrNavigationAgent3D { }
}
