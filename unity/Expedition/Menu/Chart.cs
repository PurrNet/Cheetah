using PurrNet.Cheetah.Unity;
using UnityEngine;
using Session = PurrNet.Cheetah.Session;

public class Chart : MonoBehaviour
{
    static readonly Color Ink = new Color32(11, 22, 38, 255);
    static readonly Color Slate = new Color32(29, 52, 73, 255);
    static readonly Color Mist = new Color32(145, 180, 193, 255);
    static readonly Color Jade = new Color32(94, 238, 195, 255);
    static readonly Color Amber = new Color32(255, 195, 89, 255);
    static readonly Color Coral = new Color32(252, 107, 104, 255);
    Depths map;
    GUIStyle type, button;

    static void Fill(Rect area, Color tint)
    {
        GUI.color = tint;
        GUI.DrawTexture(area, Texture2D.whiteTexture);
        GUI.color = Color.white;
    }

    void Label(float x, float y, string value, Color tint, int size = 16, float width = 300)
    {
        type.fontSize = size;
        type.normal.textColor = tint;
        GUI.Label(new Rect(x, y, width, 32), value, type);
    }

    static Rect Room(int i) => new Rect(34 + i % 5 * 121, 104 + i / 5 * 102, 98, 79);

    string Loot(int i)
    {
        if (i == 0) return "Dock";
        if (i == 24) return map.bronze + map.silver + map.gold == 3 ? "Escape" : "Locked";
        if (i == 4 && map.locker == 0) return "+2 flares";
        if (i == 20 && map.cache == 0) return "+1 tank";
        if (i == Archive.Seal(map.seed, 1) && map.bronze == 0) return "Bronze";
        if (i == Archive.Seal(map.seed, 2) && map.silver == 0) return "Silver";
        if (i == Archive.Seal(map.seed, 3) && map.gold == 0) return "Gold";
        return "";
    }

    void DrawRoom(int i, int me)
    {
        var r = Room(i);
        bool can = me >= 0 && map.end == 0 && Archive.Passage(map.seed, me, i);
        bool hazard = map.hunter == i;
        Color rim = hazard ? Coral : can ? Jade : Slate;
        Fill(r, rim);
        Fill(new Rect(r.x + 2, r.y + 2, 94, 75), can ? Slate : Ink);
        Label(r.x + 7, r.y, (i + 1).ToString("00"), Mist, 12, 30);
        if (hazard) Label(r.x + 32, r.y, map.frozen > 0 ? "STILL" : "HUNT", Coral, 13, 60);
        Label(r.x + 7, r.y + 23, Loot(i), Color.white, 16, 90);
        if (map.amber != default && map.first == i) Fill(new Rect(r.x + 9, r.y + 57, 34, 12), Amber);
        if (map.jade != default && map.second == i) Fill(new Rect(r.x + 54, r.y + 57, 34, 12), Jade);
        if (can && GUI.Button(r, GUIContent.none, GUIStyle.none)) map.Act(i);
    }

    void OnGUI()
    {
        var runner = PurrRunner.current;
        if (!map) map = FindAnyObjectByType<Depths>();
        if (runner == null || !map || !runner.running)
        {
            GUI.Label(new Rect(30, 30, 800, 80), runner == null ? "Launching..." : runner.message);
            if (runner != null && runner.state == PurrSessionState.Offline &&
                GUI.Button(new Rect(30, 120, 200, 40), "Return to dock")) Session.Start();
            return;
        }
        if (type == null)
        {
            type = new GUIStyle(GUI.skin.label) { alignment = TextAnchor.MiddleLeft };
            button = new GUIStyle(GUI.skin.button) { fontSize = 16 };
        }
        float scale = Mathf.Min(Screen.width / 1000f, Screen.height / 640f);
        var before = GUI.matrix;
        GUI.matrix = Matrix4x4.TRS(new Vector3((Screen.width - 1000 * scale) / 2,
            (Screen.height - 640 * scale) / 2, 0), Quaternion.identity, Vector3.one * scale);
        var local = runner.PlayerOf(runner.status.player);
        bool a = local != default && map.amber == local;
        bool b = local != default && map.jade == local;
        int me = a ? map.first : b ? map.second : -1;
        Label(32, 19, "THE DROWNED ARCHIVE", Color.white, 25, 490);
        Label(32, 54, "Find all three seals, then send either diver to the lift in room 25.", Mist, 17, 620);
        Fill(new Rect(648, 18, 322, 600), Ink);
        for (int i = 0; i < 25; i++)
        {
            var c = Room(i).center;
            if (i % 5 != 4) Fill(new Rect(c.x, c.y - 3, 121, 6), Mist);
            if (Archive.Passage(map.seed, i, i + 5)) Fill(new Rect(c.x - 3, c.y, 6, 102), Mist);
        }
        for (int i = 0; i < 25; i++) DrawRoom(i, me);

        Label(670, 32, $"DIVE  {map.seed:00}      /      TURN  {map.turn:00}", Mist);
        Label(670, 73, $"AIR   {Mathf.Max(0, map.air)}", map.air < 12 ? Coral : Jade, 22);
        Fill(new Rect(670, 113, 274, 7), Slate);
        Fill(new Rect(670, 113, 274 * Mathf.Clamp01(map.air / 44f), 7), Jade);
        Label(670, 135, $"Seals    {map.bronze + map.silver + map.gold} / 3       Hits    {map.hits}", Amber, 19);
        Label(670, 174, $"Amber   {(map.amber == default ? "away" : $"room {map.first + 1}")}{(a ? "   / you" : "")}", Amber);
        Label(670, 203, $"Jade      {(map.jade == default ? "away" : $"room {map.second + 1}")}{(b ? "   / you" : "")}", Jade);
        if (map.end == 0)
        {
            Label(670, 246, map.frozen > 0 ? $"Hunter paused for {map.frozen} actions" :
                map.turn % 2 == 1 ? "Hunter moves next!" : "Hunter moves every other turn", Coral);
            Label(670, 275, "Click a linked, outlined room.", Mist);
            Label(670, 302, "Each action costs 1 air. Hits cost 6.", Mist);
            GUI.enabled = map.flares > 0 && map.frozen == 0;
            if (GUI.Button(new Rect(670, 346, 274, 38), $"Flare  /  pause 4 turns     x{map.flares}", button)) map.Act(25);
            GUI.enabled = map.tanks > 0 && map.air <= 36;
            if (GUI.Button(new Rect(670, 394, 274, 38), $"Tank  /  +8 air     x{map.tanks}", button)) map.Act(26);
            GUI.enabled = true;
        }
        else
        {
            Label(670, 275, map.end == 1 ? "Archive recovered" : "Out of air", map.end == 1 ? Jade : Coral, 23);
            if (GUI.Button(new Rect(670, 346, 274, 45), "Dive again", button)) map.Dive();
        }
        Label(670, 435, map.linked == 1 ? "Pump primed   /   +1 tank, +1 flare" :
            "Meet below row 1 for a tank + flare", Jade, 14);
        Fill(new Rect(670, 471, 274, 2), Slate);
        Label(670, 484, runner.status.open != 0 ? runner.room : runner.state.ToString(), Mist);
        if (GUI.Button(new Rect(670, 530, 84, 36), "Host", button)) Session.Open();
        if (GUI.Button(new Rect(764, 530, 84, 36), "Join", button)) Session.Join("127.0.0.1:5000");
        if (GUI.Button(new Rect(858, 530, 86, 36), "Leave", button))
        {
            Session.Leave();
            Session.Start();
        }
        Label(670, 574, "Local co-op   /   127.0.0.1:5000", Mist, 14);
        GUI.matrix = before;
    }
}
