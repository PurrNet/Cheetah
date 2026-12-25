using PurrNet.Cheetah;
using UnityEngine;

// Unity's SmoothDamp, each kind in each of its forms: a value eased toward a target, with the speed the call keeps
// in a field of the class. With no step given Unity reads `Match.deltaTime`, here the tick's length; with no limit
// given the speed has none.
public class Follower : SimulatedIdentity
{
    // What every form eases toward, and how
    public float target = 10f, smoothTime = 0.3f, maxSpeed = 5f, turnSpeed = 200f, step = 0.02f;
    public Vector2 target2 = new Vector2(3f, -4f);
    public Vector3 target3 = new Vector3(1f, 2f, -2f);

    // The value and the speed of each form
    public float all, allVelocity;
    public float limited, limitedVelocity;
    public float free, freeVelocity;
    public float unlimited, unlimitedVelocity;
    public float angle = 350f, angleVelocity, angleLimited = 350f, angleLimitedVelocity, angleFree = 350f, angleFreeVelocity;
    public Vector2 flat, flatVelocity, flatLimited, flatLimitedVelocity, flatFree, flatFreeVelocity;
    public Vector3 at, atVelocity, atLimited, atLimitedVelocity, atFree, atFreeVelocity;

    [Simulate]
    void Ease()
    {
        all = Mathf.SmoothDamp(all, target, ref allVelocity, smoothTime, maxSpeed, step);
        limited = Mathf.SmoothDamp(limited, target, ref limitedVelocity, smoothTime, maxSpeed);
        free = Mathf.SmoothDamp(free, target, ref freeVelocity, smoothTime);
        // The limit written as none, which is what leaving it out is
        unlimited = Mathf.SmoothDamp(unlimited, target, ref unlimitedVelocity, smoothTime, Mathf.Infinity, Match.deltaTime);
    }

    // Toward an angle in degrees, the short way around
    [Simulate]
    void Turn()
    {
        angle = Mathf.SmoothDampAngle(angle, target, ref angleVelocity, smoothTime, turnSpeed, step);
        angleLimited = Mathf.SmoothDampAngle(angleLimited, target, ref angleLimitedVelocity, smoothTime, turnSpeed);
        angleFree = Mathf.SmoothDampAngle(angleFree, target, ref angleFreeVelocity, smoothTime);
    }

    [Simulate]
    void Glide()
    {
        flat = Vector2.SmoothDamp(flat, target2, ref flatVelocity, smoothTime, maxSpeed, step);
        flatLimited = Vector2.SmoothDamp(flatLimited, target2, ref flatLimitedVelocity, smoothTime, maxSpeed);
        flatFree = Vector2.SmoothDamp(flatFree, target2, ref flatFreeVelocity, smoothTime);
        at = Vector3.SmoothDamp(at, target3, ref atVelocity, smoothTime, maxSpeed, step);
        atLimited = Vector3.SmoothDamp(atLimited, target3, ref atLimitedVelocity, smoothTime, maxSpeed);
        atFree = Vector3.SmoothDamp(atFree, target3, ref atFreeVelocity, smoothTime);
    }

    // The speed kept in a local, and the entity's own place eased
    [Simulate]
    void Settle()
    {
        Vector3 speed = Vector3.zero;
        transform.localPosition = Vector3.SmoothDamp(transform.localPosition, target3, ref speed, smoothTime);
    }
}
