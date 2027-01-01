using System;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Reader : SimulatedIdentity
{
    public AudioSource sound;
    public int asked;
    [Local] public float shown;
    public int Counted { get { asked++; return asked; } } // expect: PCS0506

    [ShouldPredict] bool OfLocal(PlayerID player) => shown > 3; // expect: PCS0622
    [ShouldPredict] bool OfLocalPart(PlayerID player) => GetComponent<Glow>().light > 3; // expect: PCS0622
    [ShouldPredict] bool OfKeys(PlayerID player) => Input.GetKey(KeyCode.W); // expect: PCS0622
    [ShouldPredict] bool OfMouse(PlayerID player) => Input.GetMouseButton(0); // expect: PCS0622
    [ShouldPredict] bool OfCamera(PlayerID player) => Vector3.Distance(Camera.main.transform.position, transform.position) < 3; // expect: PCS0622
    [ShouldPredict] bool OfScreen(PlayerID player) => Screen.width > 3; // expect: PCS0622
    [ShouldPredict] bool OfFrames(PlayerID player) => Time.frameCount > 3; // expect: PCS0588
    [ShouldPredict] bool OfFrameTime(PlayerID player) => Time.deltaTime > 3; // expect: PCS0588
    [ShouldPredict] bool OfName(PlayerID player) => name == "Boss"; // expect: PCS0510
    [ShouldPredict] bool OfSound(PlayerID player) => sound.isPlaying; // expect: PCS0510
    [ShouldPredict] bool IsMine(PlayerID player) => isOwner; // expect: PCS0622
    [ShouldPredict] bool OfClock(PlayerID player) => DateTime.Now.Second > 3; // expect: PCS0200
    [ShouldPredict] bool OfCount(PlayerID player) => Counted > 3; // expect: PCS0517
}
