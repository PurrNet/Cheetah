using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Arena
{
    // A player's body. It runs on every machine with the keys of the player who owns it.
    // After three hits it gives the shooter a point and goes back to its spawn point.
    public class Player : SimulatedIdentity
    {
        public float speed = 6;
        public float reload = 0.3f; // seconds between two shots
        public int maxHealth = 3;
        public Projectile projectilePrefab;

        // The match's state: the same on every machine, and corrected when a prediction was wrong
        public int health = 3;
        public int score;
        public int color; // which of PlayerLook's colors, given by the Spawner in the order players joined
        public float cooldown;
        public float hurt; // seconds since the last hit, read by PlayerLook to flash
        public Vector3 facing = Vector3.forward;
        public Vector3 spawnPoint;
        public PlayerID player;

        CharacterController controller;

        [On<Events.EarlySpawned>]
        void Begin()
        {
            controller = GetComponent<CharacterController>();
            spawnPoint = transform.position; // where the Spawner made it, or where it stands in the scene
        }

        // Runs every tick for bodies that have an owner, with that player's keys
        [Simulate, With<Owner>]
        void Control()
        {
            var move = new Vector3(Input.GetAxisRaw("Horizontal"), 0, Input.GetAxisRaw("Vertical"));
            if (move != Vector3.zero)
            {
                facing = move.normalized;
                transform.rotation = Quaternion.LookRotation(facing);
                controller.Move(facing * speed * Match.deltaTime); // walls and pillars stop it
            }

            cooldown -= Match.deltaTime;
            if (Input.GetKey(KeyCode.Space) && cooldown <= 0)
            {
                cooldown = reload;
                var shot = Instantiate(projectilePrefab, transform.position + facing * 0.8f, Quaternion.identity);
                shot.direction = facing;
                shot.shooter = this;
            }
        }

        // Called by the projectile that hit this body, in the same tick
        public void TakeHit(Player shooter)
        {
            health -= 1;
            hurt = 0;
            if (health == 0 && shooter != null) shooter.score += 1;
        }

        // Runs every tick for every body, with or without an owner
        [Simulate]
        void Recover()
        {
            hurt += Match.deltaTime;
            if (health > 0) return;
            health = maxHealth;
            transform.position = spawnPoint;
            entity.Snap(); // shown at the spawn point at once, not gliding there across the arena
        }
    }
}
