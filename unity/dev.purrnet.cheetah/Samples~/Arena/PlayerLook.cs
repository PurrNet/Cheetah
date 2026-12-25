using UnityEngine;

namespace Arena
{
    // Plain C# on the player's prefab: how a body looks on this machine.
    // It only reads the match's state in Player.
    public class PlayerLook : MonoBehaviour
    {
        public Color[] colors = { new Color(0.95f, 0.35f, 0.3f), new Color(0.3f, 0.6f, 0.95f), new Color(0.35f, 0.85f, 0.4f), new Color(0.95f, 0.8f, 0.3f) };
        public Renderer body;

        Player player;
        MaterialPropertyBlock block;

        void Awake()
        {
            player = GetComponent<Player>();
            block = new MaterialPropertyBlock();
        }

        void LateUpdate()
        {
            var color = colors[player.color % colors.Length];
            if (player.hurt < 0.15f) color = Color.white; // a flash as a shot lands
            block.SetColor("_BaseColor", color); // Arena.shader's
            body.SetPropertyBlock(block);
        }
    }
}
