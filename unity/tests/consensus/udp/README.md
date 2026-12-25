# The room client against PurrLay's own UDP

`Program.cs` is PurrLay's `UdpServerV2` and its Consensus TLS, from the website's checkout, saying every message back.
`platform/tests/relay_link.mjs` plays against it through a path that is far and loses some, and prints how long messages
take. [What goes over the wire].

PurrLay's relays run on Linux. On Windows the TLS is Windows' own, with its other cipher.

```sh
export PURR_HIDDEN=1 PURR_EXTERNAL_DIRS=
cmake --build --preset release --target purr_platform_relay_link
dotnet build unity/tests/consensus/udp -c Release -p:RelaySite=<website checkout> -o build/relay-udp
node platform/tests/relay_link.mjs build/release/bin/purr_platform_relay_link --relay dotnet build/relay-udp/Udp.dll
```
