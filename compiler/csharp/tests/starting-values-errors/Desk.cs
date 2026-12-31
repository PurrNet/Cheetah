using System.Collections.Generic;
using UnityEngine;
using PurrNet.Cheetah;

// What a field starts with is a constant: nothing the game would have to run
[System.Serializable]
public class Doc
{
    public const string Mark = "doc";
    public char[] cells = "ab.".ToCharArray(); // expect: PCS0007
    public string[] names = "a,b".Split(','); // expect: PCS0007
    public string title = "ab".ToUpper(); // expect: PCS0007
    public string line = new string('-', 3); // expect: PCS0007
    public string said = $"{1 + 2}x"; // expect: PCS0007
    public char first = "abc"[1]; // expect: PCS0007
    public int twice = Two(3); // expect: PCS0007
    public List<int> sizes = new List<int> { 1, Two(4) }; // expect: PCS0007
    public int length = "abc".Length;
    public int most = System.Math.Max(3, 4);
    public float root = Mathf.Sqrt(9f);
    public string mark = Mark + "s";
    static int Two(int n) => n * 2;
}

public class Desk : SimulatedIdentity
{
    static readonly string[] Kinds = "a,b".Split(','); // expect: PCS0007
    List<Doc> docs = new List<Doc>();
    string owner = "ann".ToUpper(); // expect: PCS0007
    int count = Half(8); // expect: PCS0007
    Vector3 at = new Vector3(1f, Mathf.Max(2f, 3f), 0f);
    static int Half(int n) => n / 2;

    [Simulate]
    void Tick() { docs.Add(new Doc()); count += docs.Count + Kinds.Length; owner = docs[0].title; at.x += 1f; }
}
