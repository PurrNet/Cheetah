// Stands in for the script purr unity generates for the game's Purr component Cargo (Assets/Game.purr), which
// the project's Library/Purr/package/components.json names by its GUID: the fields Unity serializes of it, so Unity could save
// Assets/Unit.prefab with one (../../../../MakeFixture.cs.txt). The bake reads components.json, not this file.

using UnityEngine;

namespace PurrNet.Cheetah.Authoring
{
    public class Cargo : MonoBehaviour
    {
        public float mass;
        public Color tint;
    }
}
