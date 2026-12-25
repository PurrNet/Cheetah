using System;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Events;
using UnityEngine.UI;

namespace Arena
{
    public enum Stance { Idle, Run, Jump }

    public struct Jumped : IEvent { public float height; }
    public struct Landed : IEvent { }
    public struct Scored : IEvent { public int points; public Entity by; }

    public partial class Player : SimulatedIdentity
    {
        public int score;
        public int lives = 3;
        public float speed = 2;
        public float volume = 0.5f;
        public bool grounded;
        public Stance stance;
        public Vector3 aim;
        public Animator animator;
        public AudioSource source;
        public AudioClip[] steps;
        public Text scoreText;
        public GameObject gameOver;
        public Slider speedBar;
        public SpriteRenderer body;
        public Hud hud;
        public UnityEvent onScored;
        public event Action<Stance> StanceChanged;

        // The simulation's own sets, and a C# event raised from the class's fields with no `if` around it, which is
        // kept true from the fields it reads
        [Simulate]
        void Move()
        {
            speed += Match.deltaTime;
            grounded = speed > 3;
            // The simulation's own read of where the entity is: so the View of OnJumped that is handed the position
            // adds nothing to what the simulation keeps
            if (transform.position.y < -50)
                lives = 0;
            StanceChanged?.Invoke(stance); // expect: PCS0921
        }

        // What each frame shows of the fields is this machine's: plain C#, which is no part of the lowering
        [View]
        void Show()
        {
            animator.SetBool("Grounded", grounded);
            animator.SetFloat("Speed", speed);
            speedBar.value = Half(speed);
            body.flipX = aim.x < 0;
            scoreText.text = "Score: " + score + (lives > 0 ? "" : " (out)");
            source.volume = volume;
        }

        // Plain C#'s own arithmetic, which a View calls as it is written
        static float Half(float value) => value * 0.5f;

        // Lines that do something, in a View: one made event, handed what its lines read of the simulation
        [On<Jumped>]
        void OnJumped(Jumped jumped)
        {
            stance = Stance.Jump;
            aim = new Vector3(jumped.height, 0, 0);
            View(() =>
            {
                animator.SetTrigger("Jump");
                source.pitch = 1 + jumped.height;
                AudioSource.PlayClipAtPoint(source.clip, transform.position, volume);
            });
        }

        [On<Landed>] void OnLanded(Landed landed) => View(() => animator.SetTrigger("Land"));

        [On<Scored>]
        void OnScored(Scored scored)
        {
            int before = score;
            score += scored.points;
            onScored.Invoke(); // expect: PCS0920
            View(() =>
            {
                hud.Show(score, before);
                hud.Credit(scored.by, lives == 1);
            });
            if (lives <= 0)
                View(() => gameOver.SetActive(true));
            // A View's `if` that asks Unity is Unity's whole, handed what it reads
            View(() =>
            {
                if (animator != null && scored.points > 5)
                {
                    animator.SetTrigger("Cheer");
                    Effects.Flash(Color.white, scored.points * 0.1f);
                }
            });
            stance = Stance.Idle;
            // Each View is an event of its own
            View(() => animator.ResetTrigger("Cheer"));
        }

        // A View in the simulation's loop, with a local of its own that its next line reads
        [On<Steps>]
        void OnSteps(Steps taken)
        {
            for (int i = 0; i < taken.count; i++)
            {
                lives -= 1;
                View(() =>
                {
                    var clip = steps[i % steps.Length];
                    source.PlayOneShot(clip, volume);
                });
            }
        }
    }

    public struct Steps : IEvent { public int count; }
}
