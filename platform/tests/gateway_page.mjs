// The WebRTC gateway of PurrLay's relay, as a page: for tests whose players are in the same browser (web_rooms.mjs), what
// gateway.c is for desktop's. It answers the offers the relay hands it at /gateway, and is each player at the relay's
// /webrtc, every message with its channel's kind of delivery before it (purrlay_local.mjs). A channel that closes ends the
// player's connection, and the relay's closing it ends the player's.
export const gatewayPage = relay => `<!doctype html>
<meta charset="utf-8">
<title>Gateway</title>
<script>
  const relay = ${JSON.stringify(relay)};
  const control = new WebSocket(relay + '/gateway');
  control.onmessage = async ({ data }) => {
    const { id, sdp } = JSON.parse(data);
    const pc = new RTCPeerConnection();
    const channels = new Map(), early = [];
    const ws = new WebSocket(relay + '/webrtc');
    ws.binaryType = 'arraybuffer';
    ws.onopen = () => early.splice(0).forEach(m => ws.send(m));
    ws.onmessage = m => {
      const channel = channels.get(new Uint8Array(m.data)[0]);
      if (channel && channel.readyState === 'open') channel.send(m.data.slice(1));
    };
    ws.onclose = () => {
      for (const channel of channels.values()) channel.close();
      setTimeout(() => pc.close(), 500);
    };
    pc.ondatachannel = ({ channel }) => {
      const kind = Number(channel.label.slice(5));
      channels.set(kind, channel);
      channel.binaryType = 'arraybuffer';
      channel.onmessage = m => {
        const said = new Uint8Array(m.data.byteLength + 1);
        said[0] = kind;
        said.set(new Uint8Array(m.data), 1);
        if (ws.readyState === 1) ws.send(said);
        else early.push(said);
      };
      channel.onclose = () => ws.close();
    };
    pc.onconnectionstatechange = () => { if (pc.connectionState === 'failed') ws.close(); };
    await pc.setRemoteDescription({ type: 'offer', sdp });
    await pc.setLocalDescription(await pc.createAnswer());
    if (pc.iceGatheringState !== 'complete') await new Promise(done => {
      pc.onicegatheringstatechange = () => { if (pc.iceGatheringState === 'complete') done(); };
    });
    control.send(JSON.stringify({ id, signal: { description: pc.localDescription } }));
    control.send(JSON.stringify({ id, done: true }));
  };
</script>`;
