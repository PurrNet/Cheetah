// Commands: one declaration, called like a function; the payload is what a call passes, the rest is what the match
// hands the command's code.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using static Lobby.PurrCommands;
using Debug = PurrNet.Cheetah.Builtins.Debug;

namespace Lobby
{
    public struct Name : IComponent
    {
        public string value;
        public PlayerID owner;
    }

    public struct Main : IScene { }

    public static class Names
    {
        [On<Events.EarlySpawned>, With<Main>]
        static void Setup(Events.EarlySpawned spawned) => Spawn(new Name { value = "nobody" }, new Owner());

        [Command]
        static void Rename(string name, ref Name mine, [Sender] PlayerID sender)
        {
            if (sender != mine.owner) return;
            if (name.Length == 0 || name.Length > 32) return;
            mine.value = name;
        }

        [Command]
        static void Shout([Sender] PlayerID sender, int loudness = 3) => Debug.Log($"shout {loudness}");

        [View, Native, WithOwnership]
        static void Menu(in Name name, Entity entity)
        {
            if (name.value.Length == 0) PurrCommands.Rename("Ada");
            if (name.value == "x") entity.Rename("Bo");
            PurrCommands.Shout();
        }
    }
}
