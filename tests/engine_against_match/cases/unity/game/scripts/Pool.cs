using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Uses balls again that are off, and throws them
public class Pool : SimulatedIdentity
{
    public List<PurrRigidbody> balls;
    public int ticks, thrown, on;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks % 15 == 0)
        {
            foreach (PurrRigidbody ball in balls)
            {
                if (ball.gameObject.activeSelf) continue;
                ball.gameObject.SetActive(true);
                ball.transform.position = transform.position;
                ball.linearVelocity = new Vector3(3, 4, 0);
                thrown++;
                break;
            }
        }
        on = 0;
        foreach (PurrRigidbody ball in balls)
        {
            if (ball.transform.position.y < -2) ball.gameObject.SetActive(false);
            if (ball.gameObject.activeInHierarchy) on++;
        }
    }
}
