using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // A placed object that fires balls when told to: the command counts the shot and says where the ball starts
    public class Launcher : SimulatedIdentity
    {
        public float speed = 4;
        public int fired;

        [Command]
        public void Fire(Vector3 toward, [Sender] PlayerID sender = default)
        {
            fired += 1;
            Match.Send(new Launched { launcher = entity, from = transform.localPosition, velocity = toward.normalized * speed });
        }
    }
}
