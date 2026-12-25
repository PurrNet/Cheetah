using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Opens with a key and lets in what has a tag, each set in the Inspector (the Gates scene, made by
    // Assets/Editor/GatesSetup.cs; KeysTests.cs plays it). `openKey` is a KeyCode field read as a key: the player's input
    // sends the keys it can be, the one it is declared with and those the project's objects are given (K, in the
    // scene), and no other. `passTag` is a string field read as a tag: the tags it can be are the one it is declared with
    // and those the objects are given ("Respawn", which the Stall's code names), each a tag the game's code names.
    // Nobody owns a gate, so the keys are the host's. "Ring" is a name of the project's own Input Manager
    // (ProjectSettings/InputManager.asset: R), and `pushButton` a string field read as one of its names: the names it
    // can be are the one it is declared with and those the objects are given ("Ring", in the scene). `steer` reads
    // "Horizontal", whose entries give a joystick's axis: the project reads input with the Input Manager alone, so the
    // simulation reads the pad's stick by the runner's own entries in its file (StickTests).
    public class Gate : SimulatedIdentity
    {
        public KeyCode openKey = KeyCode.O;
        public string passTag = "Player";
        public string pushButton = "Fire1";
        public GameObject visitor;
        public int opened;
        public int passing;
        public int rung;
        public int pushed;
        public float steer;
        public int ticks;

        [Simulate]
        void Watch()
        {
            if (Input.GetKeyDown(openKey)) opened++;
            if (Input.GetButtonDown("Ring")) rung++;
            if (Input.GetButtonDown(pushButton)) pushed++;
            steer = Input.GetAxisRaw("Horizontal");
            if (visitor != null && visitor.CompareTag(passTag)) passing++;
            ticks++;
        }
    }
}
