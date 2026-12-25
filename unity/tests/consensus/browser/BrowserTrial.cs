using System;
using System.Collections;
using PurrNet;
using Session = PurrNet.Cheetah.Session;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.Networking;

public sealed class BrowserTrial : MonoBehaviour
{
    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    static void Boot()
    {
        if (!Application.isEditor && new Uri(Application.absoluteURL).Host == "consensus.test")
            new GameObject("Browser trial").AddComponent<BrowserTrial>();
    }

    IEnumerator Start()
    {
        var test = Play();
        var end = Time.realtimeSinceStartupAsDouble + 45;
        var result = "pass";
        for (;;)
        {
            try
            {
                if (Time.realtimeSinceStartupAsDouble >= end) throw new TimeoutException("Admission or finish timed out");
                if (!test.MoveNext()) break;
            }
            catch (Exception e)
            {
                result = e.Message;
                break;
            }
            yield return null;
        }
        using var request = UnityWebRequest.Put("/result", result);
        yield return request.SendWebRequest();
    }

    IEnumerator Play()
    {
        Application.runInBackground = true;
        var origin = new Uri(Application.absoluteURL).GetLeftPart(UriPartial.Authority);
        var network = new GameObject("NetworkManager");
        network.SetActive(false);
        var relay = network.AddComponent<PurrTransport>();
        relay.masterServer = origin + "/";
        relay.roomName = "browser";
        relay.projectKey = "pk_pub_" + new string('b', 64);
        relay.SetServer(new RelayServer { region = "france", host = "consensus.test" });
        var manager = network.AddComponent<NetworkManager>();
        manager.tickRate = 60;
        manager.startServerFlags = StartFlags.None;
        manager.startClientFlags = StartFlags.None;
        manager.SetNetworkRules(ScriptableObject.CreateInstance<NetworkRules>());
        var prefabs = ScriptableObject.CreateInstance<NetworkPrefabs>();
        prefabs.autoGenerate = false;
        manager.SetPrefabProvider(prefabs);
        manager.transport = relay;
        network.SetActive(true);
        var runner = new GameObject("Purr").AddComponent<PurrRunner>();
        var shape = new GameObject("Round");
        shape.transform.SetParent(network.transform);
        shape.SetActive(false);
        shape.AddComponent<Round>();
        runner.views.Add(new PurrViewRule { match = "Round", prefab = shape });
        if (runner.network?.GetType().Name != "PurrConsensusNetwork" || !runner.waiting)
            throw new InvalidOperationException("Missing browser network binding. " + runner.message);
        manager.StartHost();
        while (!manager.isClient)
        {
            if (manager.clientState != ConnectionState.Connecting)
                throw new InvalidOperationException("Admission failed. " + manager.clientState + " " + runner.status.reason + " " + runner.message);
            yield return null;
        }
        bool rejoin = Application.absoluteURL.Contains("mode=rejoin");
        var round = FindAnyObjectByType<Round>();
        if (manager.isServer || runner.status.server != 0 || !round || runner.status.player != 1 ||
            relay.clientSessionLink != PurrTransport.SessionLink.Relay ||
            relay.clientConnectionProtocol != (rejoin || Application.absoluteURL.Contains("mode=rtc")
                ? PurrTransport.ConnectionProtocol.WebRTC : PurrTransport.ConnectionProtocol.WebSocket))
            throw new InvalidOperationException("Unexpected authority or roster");
        var target = round.GetComponent<PurrEntity>().entity.id;
        if (!runner.SendCommand("Round_Ready", target, new object[] { rejoin ? 1 : 4 }))
            throw new InvalidOperationException("Command refused");
        if (rejoin)
        {
            while (round.ready != 1 || runner.status.verifiedTick < 45) yield return null;
            var before = runner.status.verifiedTick;
            Session.Leave();
            while (manager.clientState != ConnectionState.Disconnected) yield return null;
            var until = Time.realtimeSinceStartupAsDouble + 0.6;
            while (Time.realtimeSinceStartupAsDouble < until)
            {
                if (manager.clientState != ConnectionState.Disconnected)
                    throw new InvalidOperationException("Unexpected automatic reconnect");
                yield return null;
            }
            manager.StartClient();
            while (!manager.isClient)
            {
                if (manager.clientState != ConnectionState.Connecting)
                    throw new InvalidOperationException("Rejoin failed. " + runner.message);
                yield return null;
            }
            round = FindAnyObjectByType<Round>();
            if (!round || round.players != 1 || round.ready != 1 || runner.status.player != 1 ||
                runner.status.verifiedTick <= before || relay.clientConnectionProtocol != PurrTransport.ConnectionProtocol.WebSocket)
                throw new InvalidOperationException("Seat or command lost on return");
            if (!runner.SendCommand("Round_Ready", round.GetComponent<PurrEntity>().entity.id, new object[] { 2 }))
                throw new InvalidOperationException("Rejoin command refused");
            var after = runner.status.verifiedTick;
            while (round.ready != 3 || runner.status.verifiedTick < after + 45) yield return null;
            Session.Leave();
            while (manager.clientState != ConnectionState.Disconnected) yield return null;
            if ((PurrDisconnect)runner.status.reason != PurrDisconnect.Left)
                throw new InvalidOperationException("Expected a voluntary exit");
            yield break;
        }
        while (runner.status.verifiedTick < 180 && manager.isClient) yield return null;
        if (runner.status.verifiedTick != 180 || round.ticks != 180 || round.ready != 4)
            throw new InvalidOperationException("Command missing at verified tick 180.");
        while (manager.clientState != ConnectionState.Disconnected) yield return null;
        if (RoundView.finishes != 1 ||
            (PurrDisconnect)runner.status.reason != PurrDisconnect.Ended)
            throw new InvalidOperationException("Unexpected browser finish. " + runner.message);
    }
}
