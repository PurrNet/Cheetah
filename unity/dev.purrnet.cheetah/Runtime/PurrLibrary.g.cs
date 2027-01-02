// Written by tools/embed_api.mjs from platform/include/purr/embed.h: change the header, and run it.
#if (UNITY_IOS || UNITY_TVOS || PURR_LINKED_GAME) && !UNITY_EDITOR
#define PURR_LINKED
#endif
#pragma warning disable UAC0009
#if UNITY_EDITOR || DEVELOPMENT_BUILD || (UNITY_7000_0_OR_NEWER && DEBUG)
#define PURR_HAS_DEV_CONSOLE
#endif
#pragma warning restore UAC0009

using System;
using System.Runtime.InteropServices;

namespace PurrNet.Cheetah.Unity
{
    public sealed unsafe partial class PurrLibrary
    {
        // PURR_EMBED_ABI: a library that says otherwise was built by another purr
        public const uint Abi = 75;

        // The calls that take and give plain values, passed on as they are
#if UNITY_WEBGL && !UNITY_EDITOR
        public void PlayerCamera(IntPtr embed, double x, double y, double z, double pitch, double yaw, double roll, float fieldOfView, float aspect, float nearClip, float farClip, float halfHeight, byte orthographic) => PurrWebPlayerCamera(x, y, z, pitch, yaw, roll, fieldOfView, aspect, nearClip, farClip, halfHeight, orthographic);
        public byte ViewAgain(IntPtr embed) => (byte)PurrWebViewAgain();
        public void HearsVerified(IntPtr embed, byte hears) => PurrWebHearsVerified(hears);
        public byte ViewPass(IntPtr embed, uint pass) => (byte)PurrWebViewPass(pass);
        public uint PlayerAt(IntPtr embed, uint place) => PurrWebPlayerAt(place);
        public void TravelKeep(IntPtr embed, float seconds) => PurrWebTravelKeep(seconds);
        public byte Pause(IntPtr embed, byte paused) => (byte)PurrWebPause(paused);
        public byte Step(IntPtr embed) => (byte)PurrWebStep();
        public byte Show(IntPtr embed, uint tick) => (byte)PurrWebShow(tick);
        public byte Continue(IntPtr embed) => (byte)PurrWebContinue();
        public void ReplayEnd(IntPtr embed) => PurrWebReplayEnd();
        public void Background(IntPtr embed, byte on) => PurrWebBackground(on);
        public void DesyncCheck(IntPtr embed, byte on) => PurrWebDesyncCheck(on);
        public void CorrectionSmoothing(IntPtr embed, float scale) => PurrWebCorrectionSmoothing(scale);
        public void NetworkSupply(IntPtr embed, byte supplied, uint datagram) => PurrWebNetworkSupply(supplied, datagram);
        public void TickRate(IntPtr embed, uint rate) => PurrWebTickRate(rate);
        public void Timeout(IntPtr embed, uint seconds) => PurrWebTimeout(seconds);
        public void LateJoin(IntPtr embed, int how) => PurrWebLateJoin(how);
        public void NetworkSaysLost(IntPtr embed, byte says) => PurrWebNetworkSaysLost(says);
        public void NetworkReliable(IntPtr embed, uint serial, byte reliable) => PurrWebNetworkReliable(serial, reliable);
        public void NetworkTakesCodes(IntPtr embed, byte takes) => PurrWebNetworkTakesCodes(takes);
        public byte NetworkPeer(IntPtr embed, uint serial, uint peer, byte connected) => (byte)PurrWebNetworkPeer(serial, peer, connected);
        public void NetworkSelf(IntPtr embed, uint number) => PurrWebNetworkSelf(number);
        public byte ProofWanted(IntPtr embed) => (byte)PurrWebProofWanted();

        [DllImport("__Internal")] static extern void PurrWebPlayerCamera(double x, double y, double z, double pitch, double yaw, double roll, float fieldOfView, float aspect, float nearClip, float farClip, float halfHeight, byte orthographic);
        [DllImport("__Internal")] static extern int PurrWebViewAgain();
        [DllImport("__Internal")] static extern void PurrWebHearsVerified(byte hears);
        [DllImport("__Internal")] static extern int PurrWebViewPass(uint pass);
        [DllImport("__Internal")] static extern uint PurrWebPlayerAt(uint place);
        [DllImport("__Internal")] static extern void PurrWebTravelKeep(float seconds);
        [DllImport("__Internal")] static extern int PurrWebPause(byte paused);
        [DllImport("__Internal")] static extern int PurrWebStep();
        [DllImport("__Internal")] static extern int PurrWebShow(uint tick);
        [DllImport("__Internal")] static extern int PurrWebContinue();
        [DllImport("__Internal")] static extern void PurrWebReplayEnd();
        [DllImport("__Internal")] static extern void PurrWebBackground(byte on);
        [DllImport("__Internal")] static extern void PurrWebDesyncCheck(byte on);
        [DllImport("__Internal")] static extern void PurrWebCorrectionSmoothing(float scale);
        [DllImport("__Internal")] static extern void PurrWebNetworkSupply(byte supplied, uint datagram);
        [DllImport("__Internal")] static extern void PurrWebTickRate(uint rate);
        [DllImport("__Internal")] static extern void PurrWebTimeout(uint seconds);
        [DllImport("__Internal")] static extern void PurrWebLateJoin(int how);
        [DllImport("__Internal")] static extern void PurrWebNetworkSaysLost(byte says);
        [DllImport("__Internal")] static extern void PurrWebNetworkReliable(uint serial, byte reliable);
        [DllImport("__Internal")] static extern void PurrWebNetworkTakesCodes(byte takes);
        [DllImport("__Internal")] static extern int PurrWebNetworkPeer(uint serial, uint peer, byte connected);
        [DllImport("__Internal")] static extern void PurrWebNetworkSelf(uint number);
        [DllImport("__Internal")] static extern int PurrWebProofWanted();
#else
        public byte FrameReady(IntPtr embed, byte wait) => purr_embed_frame_ready(embed, wait);
        public void PlayerCamera(IntPtr embed, double x, double y, double z, double pitch, double yaw, double roll, float fieldOfView, float aspect, float nearClip, float farClip, float halfHeight, byte orthographic) => purr_embed_player_camera(embed, x, y, z, pitch, yaw, roll, fieldOfView, aspect, nearClip, farClip, halfHeight, orthographic);
        public byte ViewAgain(IntPtr embed) => purr_embed_view_again(embed);
        public void HearsVerified(IntPtr embed, byte hears) => purr_embed_hears_verified(embed, hears);
        public byte ViewPass(IntPtr embed, uint pass) => purr_embed_view_pass(embed, pass);
        public void ReloadCheck(IntPtr embed) => purr_embed_reload_check(embed);
        public uint PlayerAt(IntPtr embed, uint place) => purr_embed_player_at(embed, place);
        public void TravelKeep(IntPtr embed, float seconds) => purr_embed_travel_keep(embed, seconds);
        public byte Pause(IntPtr embed, byte paused) => purr_embed_pause(embed, paused);
        public byte Step(IntPtr embed) => purr_embed_step(embed);
        public byte Show(IntPtr embed, uint tick) => purr_embed_show(embed, tick);
        public byte Continue(IntPtr embed) => purr_embed_continue(embed);
        public void ReplayEnd(IntPtr embed) => purr_embed_replay_end(embed);
        public void Background(IntPtr embed, byte on) => purr_embed_background(embed, on);
        public void Profile(IntPtr embed, byte on) => purr_embed_profile(embed, on);
        public void ProfileClear(IntPtr embed) => purr_embed_profile_clear(embed);
        public void DesyncCheck(IntPtr embed, byte on) => purr_embed_desync_check(embed, on);
        public void CorrectionSmoothing(IntPtr embed, float scale) => purr_embed_correction_smoothing(embed, scale);
        public void NetworkSupply(IntPtr embed, byte supplied, uint datagram) => purr_embed_network_supply(embed, supplied, datagram);
        public void TickRate(IntPtr embed, uint rate) => purr_embed_tick_rate(embed, rate);
        public void Timeout(IntPtr embed, uint seconds) => purr_embed_timeout(embed, seconds);
        public void LateJoin(IntPtr embed, int how) => purr_embed_late_join(embed, how);
        public void NetworkSaysLost(IntPtr embed, byte says) => purr_embed_network_says_lost(embed, says);
        public void NetworkReliable(IntPtr embed, uint serial, byte reliable) => purr_embed_network_reliable(embed, serial, reliable);
        public void NetworkTakesCodes(IntPtr embed, byte takes) => purr_embed_network_takes_codes(embed, takes);
        public byte NetworkPeer(IntPtr embed, uint serial, uint peer, byte connected) => purr_embed_network_peer(embed, serial, peer, connected);
        public void NetworkSelf(IntPtr embed, uint number) => purr_embed_network_self(embed, number);
        public byte ProofWanted(IntPtr embed) => purr_embed_proof_wanted(embed);
#if UNITY_EDITOR
        internal void ConsensusRegisters(IntPtr embed, byte registers) => purr_embed_consensus_registers(embed, registers);
#endif

#if PURR_LINKED
        // Each by its own name: the player's link finds it in the sources Purr's build processor added
        [DllImport("__Internal")] static extern uint purr_embed_abi();
        [DllImport("__Internal")] static extern IntPtr purr_embed_create(PurrEmbedDesc* desc);
        [DllImport("__Internal")] static extern void purr_embed_destroy(IntPtr embed);
        [DllImport("__Internal")] static extern double purr_embed_frame(IntPtr embed, float seconds, PurrEmbedInput* input, float width, float height);
        [DllImport("__Internal")] static extern byte purr_embed_frame_first(IntPtr embed, float seconds, PurrEmbedInput* input, float width, float height);
        [DllImport("__Internal")] static extern byte purr_embed_frame_begin(IntPtr embed, float seconds, PurrEmbedInput* input, float width, float height);
        [DllImport("__Internal")] static extern byte purr_embed_frame_ready(IntPtr embed, byte wait);
        [DllImport("__Internal")] static extern void purr_embed_player_camera(IntPtr embed, double x, double y, double z, double pitch, double yaw, double roll, float fieldOfView, float aspect, float nearClip, float farClip, float halfHeight, byte orthographic);
        [DllImport("__Internal")] static extern void purr_embed_status_of(IntPtr embed, PurrEmbedStatus* @out);
        [DllImport("__Internal")] static extern byte* purr_embed_view(IntPtr embed, uint* size);
        [DllImport("__Internal")] static extern void purr_embed_view_want(IntPtr embed, ulong* bits, uint types, ulong* local, ulong* prefabs, uint prefabCount);
        [DllImport("__Internal")] static extern byte purr_embed_view_again(IntPtr embed);
        [DllImport("__Internal")] static extern void purr_embed_hear_again(IntPtr embed, uint* events, uint count);
        [DllImport("__Internal")] static extern void purr_embed_hears_verified(IntPtr embed, byte hears);
        [DllImport("__Internal")] static extern byte* purr_embed_inspect(IntPtr embed, uint* size);
        [DllImport("__Internal")] static extern byte purr_embed_late_views(IntPtr embed, PurrEntityId* entities, uint entityCount, byte rebuild);
        [DllImport("__Internal")] static extern byte purr_embed_view_pass(IntPtr embed, uint pass);
        [DllImport("__Internal")] static extern byte* purr_embed_view_verified(IntPtr embed, uint* size);
        [DllImport("__Internal")] static extern byte* purr_embed_schema(IntPtr embed, uint* size);
        [DllImport("__Internal")] static extern byte purr_embed_log_next(IntPtr embed, PurrEmbedSaid* @out);
        [DllImport("__Internal")] static extern byte* purr_embed_problems(IntPtr embed);
        [DllImport("__Internal")] static extern byte* purr_embed_built_by();
        [DllImport("__Internal")] static extern void purr_embed_reload_check(IntPtr embed);
        [DllImport("__Internal")] static extern byte purr_embed_command(IntPtr embed, uint type, ulong targetBirth, ulong targetLineage, void* value, uint size);
        [DllImport("__Internal")] static extern byte purr_embed_host_command(IntPtr embed, uint type, void* value, uint size);
        [DllImport("__Internal")] static extern byte* purr_embed_refused(IntPtr embed);
        [DllImport("__Internal")] static extern byte purr_embed_opening(IntPtr embed, uint type, void* value, uint size);
        [DllImport("__Internal")] static extern uint purr_embed_opening_take(IntPtr embed, byte* @out, uint room);
        [DllImport("__Internal")] static extern byte purr_embed_local_object(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, uint @object);
        [DllImport("__Internal")] static extern byte purr_embed_local_value(IntPtr embed, uint type, ulong birth, ulong lineage, void* value, uint size);
        [DllImport("__Internal")] static extern byte purr_embed_local_field(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, void* value, uint size);
        [DllImport("__Internal")] static extern byte* purr_embed_read_local_field(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, uint* size);
        [DllImport("__Internal")] static extern IntPtr purr_embed_workers_create(IntPtr game, ulong shape);
        [DllImport("__Internal")] static extern void purr_embed_workers_frame(IntPtr embed);
        [DllImport("__Internal")] static extern ulong purr_embed_work(IntPtr embed, uint worker, uint priority, void* value, uint size);
        [DllImport("__Internal")] static extern int purr_embed_work_result(IntPtr embed, ulong work, byte** result, uint* size);
        [DllImport("__Internal")] static extern ulong purr_embed_work_next(IntPtr embed);
        [DllImport("__Internal")] static extern void purr_embed_work_end(IntPtr embed, ulong work);
        [DllImport("__Internal")] static extern void purr_embed_work_priority(IntPtr embed, ulong work, uint priority);
        [DllImport("__Internal")] static extern uint purr_embed_request(IntPtr embed, uint kind, byte* text, uint number);
        [DllImport("__Internal")] static extern byte purr_embed_session_next(IntPtr embed, PurrEmbedSessionEvent* @out);
        [DllImport("__Internal")] static extern uint purr_embed_player_at(IntPtr embed, uint place);
        [DllImport("__Internal")] static extern uint purr_embed_packet_type(IntPtr embed, byte* name, byte* shape);
        [DllImport("__Internal")] static extern byte purr_embed_hear_packets(IntPtr embed, uint* types, uint count);
        [DllImport("__Internal")] static extern byte purr_embed_send_packet(IntPtr embed, uint type, uint* players, uint count, void* data, uint size);
        [DllImport("__Internal")] static extern byte* purr_embed_packet_next(IntPtr embed, uint* sender, uint* type, uint* size);
        [DllImport("__Internal")] static extern byte* purr_embed_words(IntPtr embed, uint kind);
        [DllImport("__Internal")] static extern void purr_embed_travel_of(IntPtr embed, PurrTravel* @out);
        [DllImport("__Internal")] static extern void purr_embed_travel_keep(IntPtr embed, float seconds);
        [DllImport("__Internal")] static extern byte purr_embed_pause(IntPtr embed, byte paused);
        [DllImport("__Internal")] static extern byte purr_embed_step(IntPtr embed);
        [DllImport("__Internal")] static extern byte purr_embed_show(IntPtr embed, uint tick);
        [DllImport("__Internal")] static extern byte purr_embed_continue(IntPtr embed);
        [DllImport("__Internal")] static extern byte purr_embed_match_field(IntPtr embed, uint type, uint offset, ulong birth, ulong lineage, void* value, uint size);
        [DllImport("__Internal")] static extern byte* purr_embed_match_fixed(IntPtr embed);
        [DllImport("__Internal")] static extern byte* purr_embed_recording(IntPtr embed, uint* size);
        [DllImport("__Internal")] static extern byte purr_embed_replay(IntPtr embed, byte* data, uint size);
        [DllImport("__Internal")] static extern void purr_embed_replay_end(IntPtr embed);
        [DllImport("__Internal")] static extern byte purr_embed_checkpoint_save(IntPtr embed, byte* folder, byte* name, PurrEmbedCheckpoint* @out);
        [DllImport("__Internal")] static extern byte purr_embed_checkpoint_go(IntPtr embed, byte* folder, byte* name, PurrEmbedCheckpoint* @out);
        [DllImport("__Internal")] static extern byte* purr_embed_checkpoint_save_bytes(IntPtr embed, uint* size, PurrEmbedCheckpoint* @out);
        [DllImport("__Internal")] static extern byte purr_embed_checkpoint_load_bytes(IntPtr embed, byte* bytes, uint size, PurrEmbedCheckpoint* @out);
        [DllImport("__Internal")] static extern void purr_embed_background(IntPtr embed, byte on);
        [DllImport("__Internal")] static extern void purr_embed_profile(IntPtr embed, byte on);
        [DllImport("__Internal")] static extern byte* purr_embed_profile_window(IntPtr embed, float seconds, uint* size);
        [DllImport("__Internal")] static extern void purr_embed_profile_clear(IntPtr embed);
        [DllImport("__Internal")] static extern void purr_embed_profile_of(IntPtr embed, PurrEmbedProfileTotals* @out);
        [DllImport("__Internal")] static extern void purr_embed_desync_check(IntPtr embed, byte on);
        [DllImport("__Internal")] static extern void purr_embed_correction_smoothing(IntPtr embed, float scale);
        [DllImport("__Internal")] static extern void purr_embed_network_supply(IntPtr embed, byte supplied, uint datagram);
        [DllImport("__Internal")] static extern void purr_embed_tick_rate(IntPtr embed, uint rate);
        [DllImport("__Internal")] static extern void purr_embed_timeout(IntPtr embed, uint seconds);
        [DllImport("__Internal")] static extern void purr_embed_late_join(IntPtr embed, int how);
        [DllImport("__Internal")] static extern void purr_embed_network_says_lost(IntPtr embed, byte says);
        [DllImport("__Internal")] static extern void purr_embed_network_reliable(IntPtr embed, uint serial, byte reliable);
        [DllImport("__Internal")] static extern void purr_embed_network_takes_codes(IntPtr embed, byte takes);
        [DllImport("__Internal")] static extern byte purr_embed_consensus_room(IntPtr embed, uint serial, byte* route, uint port, byte create);
        [DllImport("__Internal")] static extern uint purr_embed_consensus_roster(IntPtr embed, ulong* players);
        [DllImport("__Internal")] static extern void purr_embed_network_of(IntPtr embed, PurrEmbedNetwork* @out);
        [DllImport("__Internal")] static extern void purr_embed_network_address(IntPtr embed, uint serial, byte* text);
        [DllImport("__Internal")] static extern byte purr_embed_network_peer(IntPtr embed, uint serial, uint peer, byte connected);
        [DllImport("__Internal")] static extern byte purr_embed_network_failed(IntPtr embed, uint serial, uint reason, byte* message);
        [DllImport("__Internal")] static extern byte purr_embed_network_place(IntPtr embed, uint serial, uint peer, byte* where);
        [DllImport("__Internal")] static extern void purr_embed_network_self(IntPtr embed, uint number);
        [DllImport("__Internal")] static extern uint purr_embed_network_in(IntPtr embed, uint serial, byte* records, uint size);
        [DllImport("__Internal")] static extern byte* purr_embed_network_out(IntPtr embed, uint* size);
        [DllImport("__Internal")] static extern void purr_embed_authenticates(IntPtr embed, byte who);
        [DllImport("__Internal")] static extern byte purr_embed_proof_wanted(IntPtr embed);
        [DllImport("__Internal")] static extern void purr_embed_prove(IntPtr embed, byte* proof, uint size);
        [DllImport("__Internal")] static extern void purr_embed_prove_failed(IntPtr embed, byte* message);
        [DllImport("__Internal")] static extern byte purr_embed_check_next(IntPtr embed, PurrEmbedCheck* @out);
        [DllImport("__Internal")] static extern byte purr_embed_check_answer(IntPtr embed, ulong id, byte* account, uint size, byte* message);
#if PURR_HAS_DEV_CONSOLE
        [DllImport("__Internal")] static extern byte* purr_embed_console(IntPtr embed, byte* line, uint mode);
#endif
#if UNITY_EDITOR
        [DllImport("__Internal")] static extern byte* purr_embed_edits_next(IntPtr embed);
        [DllImport("__Internal")] static extern byte purr_embed_edits_take(IntPtr embed, byte* line);
        [DllImport("__Internal")] static extern void purr_embed_consensus_registers(IntPtr embed, byte registers);
        [DllImport("__Internal")] static extern byte purr_embed_consensus_unregistered(IntPtr embed, byte* simulation, uint* players);
        [DllImport("__Internal")] static extern void purr_embed_consensus_registered(IntPtr embed, byte* why);
        [DllImport("__Internal")] static extern byte* purr_embed_consensus_refusal(IntPtr embed);
#endif
#else
        delegate* unmanaged[Cdecl]<uint> purr_embed_abi;
        delegate* unmanaged[Cdecl]<PurrEmbedDesc*, IntPtr> purr_embed_create;
        delegate* unmanaged[Cdecl]<IntPtr, void> purr_embed_destroy;
        delegate* unmanaged[Cdecl]<IntPtr, float, PurrEmbedInput*, float, float, double> purr_embed_frame;
        delegate* unmanaged[Cdecl]<IntPtr, float, PurrEmbedInput*, float, float, byte> purr_embed_frame_first;
        delegate* unmanaged[Cdecl]<IntPtr, float, PurrEmbedInput*, float, float, byte> purr_embed_frame_begin;
        delegate* unmanaged[Cdecl]<IntPtr, byte, byte> purr_embed_frame_ready;
        delegate* unmanaged[Cdecl]<IntPtr, double, double, double, double, double, double, float, float, float, float, float, byte, void> purr_embed_player_camera;
        delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedStatus*, void> purr_embed_status_of;
        delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*> purr_embed_view;
        delegate* unmanaged[Cdecl]<IntPtr, ulong*, uint, ulong*, ulong*, uint, void> purr_embed_view_want;
        delegate* unmanaged[Cdecl]<IntPtr, byte> purr_embed_view_again;
        delegate* unmanaged[Cdecl]<IntPtr, uint*, uint, void> purr_embed_hear_again;
        delegate* unmanaged[Cdecl]<IntPtr, byte, void> purr_embed_hears_verified;
        delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*> purr_embed_inspect;
        delegate* unmanaged[Cdecl]<IntPtr, PurrEntityId*, uint, byte, byte> purr_embed_late_views;
        delegate* unmanaged[Cdecl]<IntPtr, uint, byte> purr_embed_view_pass;
        delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*> purr_embed_view_verified;
        delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*> purr_embed_schema;
        delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedSaid*, byte> purr_embed_log_next;
        delegate* unmanaged[Cdecl]<IntPtr, byte*> purr_embed_problems;
        delegate* unmanaged[Cdecl]<byte*> purr_embed_built_by;
        delegate* unmanaged[Cdecl]<IntPtr, void> purr_embed_reload_check;
        delegate* unmanaged[Cdecl]<IntPtr, uint, ulong, ulong, void*, uint, byte> purr_embed_command;
        delegate* unmanaged[Cdecl]<IntPtr, uint, void*, uint, byte> purr_embed_host_command;
        delegate* unmanaged[Cdecl]<IntPtr, byte*> purr_embed_refused;
        delegate* unmanaged[Cdecl]<IntPtr, uint, void*, uint, byte> purr_embed_opening;
        delegate* unmanaged[Cdecl]<IntPtr, byte*, uint, uint> purr_embed_opening_take;
        delegate* unmanaged[Cdecl]<IntPtr, uint, uint, ulong, ulong, uint, byte> purr_embed_local_object;
        delegate* unmanaged[Cdecl]<IntPtr, uint, ulong, ulong, void*, uint, byte> purr_embed_local_value;
        delegate* unmanaged[Cdecl]<IntPtr, uint, uint, ulong, ulong, void*, uint, byte> purr_embed_local_field;
        delegate* unmanaged[Cdecl]<IntPtr, uint, uint, ulong, ulong, uint*, byte*> purr_embed_read_local_field;
        delegate* unmanaged[Cdecl]<IntPtr, ulong, IntPtr> purr_embed_workers_create;
        delegate* unmanaged[Cdecl]<IntPtr, void> purr_embed_workers_frame;
        delegate* unmanaged[Cdecl]<IntPtr, uint, uint, void*, uint, ulong> purr_embed_work;
        delegate* unmanaged[Cdecl]<IntPtr, ulong, byte**, uint*, int> purr_embed_work_result;
        delegate* unmanaged[Cdecl]<IntPtr, ulong> purr_embed_work_next;
        delegate* unmanaged[Cdecl]<IntPtr, ulong, void> purr_embed_work_end;
        delegate* unmanaged[Cdecl]<IntPtr, ulong, uint, void> purr_embed_work_priority;
        delegate* unmanaged[Cdecl]<IntPtr, uint, byte*, uint, uint> purr_embed_request;
        delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedSessionEvent*, byte> purr_embed_session_next;
        delegate* unmanaged[Cdecl]<IntPtr, uint, uint> purr_embed_player_at;
        delegate* unmanaged[Cdecl]<IntPtr, byte*, byte*, uint> purr_embed_packet_type;
        delegate* unmanaged[Cdecl]<IntPtr, uint*, uint, byte> purr_embed_hear_packets;
        delegate* unmanaged[Cdecl]<IntPtr, uint, uint*, uint, void*, uint, byte> purr_embed_send_packet;
        delegate* unmanaged[Cdecl]<IntPtr, uint*, uint*, uint*, byte*> purr_embed_packet_next;
        delegate* unmanaged[Cdecl]<IntPtr, uint, byte*> purr_embed_words;
        delegate* unmanaged[Cdecl]<IntPtr, PurrTravel*, void> purr_embed_travel_of;
        delegate* unmanaged[Cdecl]<IntPtr, float, void> purr_embed_travel_keep;
        delegate* unmanaged[Cdecl]<IntPtr, byte, byte> purr_embed_pause;
        delegate* unmanaged[Cdecl]<IntPtr, byte> purr_embed_step;
        delegate* unmanaged[Cdecl]<IntPtr, uint, byte> purr_embed_show;
        delegate* unmanaged[Cdecl]<IntPtr, byte> purr_embed_continue;
        delegate* unmanaged[Cdecl]<IntPtr, uint, uint, ulong, ulong, void*, uint, byte> purr_embed_match_field;
        delegate* unmanaged[Cdecl]<IntPtr, byte*> purr_embed_match_fixed;
        delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*> purr_embed_recording;
        delegate* unmanaged[Cdecl]<IntPtr, byte*, uint, byte> purr_embed_replay;
        delegate* unmanaged[Cdecl]<IntPtr, void> purr_embed_replay_end;
        delegate* unmanaged[Cdecl]<IntPtr, byte*, byte*, PurrEmbedCheckpoint*, byte> purr_embed_checkpoint_save;
        delegate* unmanaged[Cdecl]<IntPtr, byte*, byte*, PurrEmbedCheckpoint*, byte> purr_embed_checkpoint_go;
        delegate* unmanaged[Cdecl]<IntPtr, uint*, PurrEmbedCheckpoint*, byte*> purr_embed_checkpoint_save_bytes;
        delegate* unmanaged[Cdecl]<IntPtr, byte*, uint, PurrEmbedCheckpoint*, byte> purr_embed_checkpoint_load_bytes;
        delegate* unmanaged[Cdecl]<IntPtr, byte, void> purr_embed_background;
        delegate* unmanaged[Cdecl]<IntPtr, byte, void> purr_embed_profile;
        delegate* unmanaged[Cdecl]<IntPtr, float, uint*, byte*> purr_embed_profile_window;
        delegate* unmanaged[Cdecl]<IntPtr, void> purr_embed_profile_clear;
        delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedProfileTotals*, void> purr_embed_profile_of;
        delegate* unmanaged[Cdecl]<IntPtr, byte, void> purr_embed_desync_check;
        delegate* unmanaged[Cdecl]<IntPtr, float, void> purr_embed_correction_smoothing;
        delegate* unmanaged[Cdecl]<IntPtr, byte, uint, void> purr_embed_network_supply;
        delegate* unmanaged[Cdecl]<IntPtr, uint, void> purr_embed_tick_rate;
        delegate* unmanaged[Cdecl]<IntPtr, uint, void> purr_embed_timeout;
        delegate* unmanaged[Cdecl]<IntPtr, int, void> purr_embed_late_join;
        delegate* unmanaged[Cdecl]<IntPtr, byte, void> purr_embed_network_says_lost;
        delegate* unmanaged[Cdecl]<IntPtr, uint, byte, void> purr_embed_network_reliable;
        delegate* unmanaged[Cdecl]<IntPtr, byte, void> purr_embed_network_takes_codes;
        delegate* unmanaged[Cdecl]<IntPtr, uint, byte*, uint, byte, byte> purr_embed_consensus_room;
        delegate* unmanaged[Cdecl]<IntPtr, ulong*, uint> purr_embed_consensus_roster;
        delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedNetwork*, void> purr_embed_network_of;
        delegate* unmanaged[Cdecl]<IntPtr, uint, byte*, void> purr_embed_network_address;
        delegate* unmanaged[Cdecl]<IntPtr, uint, uint, byte, byte> purr_embed_network_peer;
        delegate* unmanaged[Cdecl]<IntPtr, uint, uint, byte*, byte> purr_embed_network_failed;
        delegate* unmanaged[Cdecl]<IntPtr, uint, uint, byte*, byte> purr_embed_network_place;
        delegate* unmanaged[Cdecl]<IntPtr, uint, void> purr_embed_network_self;
        delegate* unmanaged[Cdecl]<IntPtr, uint, byte*, uint, uint> purr_embed_network_in;
        delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*> purr_embed_network_out;
        delegate* unmanaged[Cdecl]<IntPtr, byte, void> purr_embed_authenticates;
        delegate* unmanaged[Cdecl]<IntPtr, byte> purr_embed_proof_wanted;
        delegate* unmanaged[Cdecl]<IntPtr, byte*, uint, void> purr_embed_prove;
        delegate* unmanaged[Cdecl]<IntPtr, byte*, void> purr_embed_prove_failed;
        delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedCheck*, byte> purr_embed_check_next;
        delegate* unmanaged[Cdecl]<IntPtr, ulong, byte*, uint, byte*, byte> purr_embed_check_answer;
#if PURR_HAS_DEV_CONSOLE
        delegate* unmanaged[Cdecl]<IntPtr, byte*, uint, byte*> purr_embed_console;
#endif
#if UNITY_EDITOR
        delegate* unmanaged[Cdecl]<IntPtr, byte*> purr_embed_edits_next;
        delegate* unmanaged[Cdecl]<IntPtr, byte*, byte> purr_embed_edits_take;
        delegate* unmanaged[Cdecl]<IntPtr, byte, void> purr_embed_consensus_registers;
        delegate* unmanaged[Cdecl]<IntPtr, byte*, uint*, byte> purr_embed_consensus_unregistered;
        delegate* unmanaged[Cdecl]<IntPtr, byte*, void> purr_embed_consensus_registered;
        delegate* unmanaged[Cdecl]<IntPtr, byte*> purr_embed_consensus_refusal;
#endif

        // Finds each in the library, and says which it lacks: "" for none
        string FindAll()
        {
            var lacks = "";
            purr_embed_abi = (delegate* unmanaged[Cdecl]<uint>)Find("purr_embed_abi", ref lacks);
            purr_embed_create = (delegate* unmanaged[Cdecl]<PurrEmbedDesc*, IntPtr>)Find("purr_embed_create", ref lacks);
            purr_embed_destroy = (delegate* unmanaged[Cdecl]<IntPtr, void>)Find("purr_embed_destroy", ref lacks);
            purr_embed_frame = (delegate* unmanaged[Cdecl]<IntPtr, float, PurrEmbedInput*, float, float, double>)Find("purr_embed_frame", ref lacks);
            purr_embed_frame_first = (delegate* unmanaged[Cdecl]<IntPtr, float, PurrEmbedInput*, float, float, byte>)Find("purr_embed_frame_first", ref lacks);
            purr_embed_frame_begin = (delegate* unmanaged[Cdecl]<IntPtr, float, PurrEmbedInput*, float, float, byte>)Find("purr_embed_frame_begin", ref lacks);
            purr_embed_frame_ready = (delegate* unmanaged[Cdecl]<IntPtr, byte, byte>)Find("purr_embed_frame_ready", ref lacks);
            purr_embed_player_camera = (delegate* unmanaged[Cdecl]<IntPtr, double, double, double, double, double, double, float, float, float, float, float, byte, void>)Find("purr_embed_player_camera", ref lacks);
            purr_embed_status_of = (delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedStatus*, void>)Find("purr_embed_status_of", ref lacks);
            purr_embed_view = (delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*>)Find("purr_embed_view", ref lacks);
            purr_embed_view_want = (delegate* unmanaged[Cdecl]<IntPtr, ulong*, uint, ulong*, ulong*, uint, void>)Find("purr_embed_view_want", ref lacks);
            purr_embed_view_again = (delegate* unmanaged[Cdecl]<IntPtr, byte>)Find("purr_embed_view_again", ref lacks);
            purr_embed_hear_again = (delegate* unmanaged[Cdecl]<IntPtr, uint*, uint, void>)Find("purr_embed_hear_again", ref lacks);
            purr_embed_hears_verified = (delegate* unmanaged[Cdecl]<IntPtr, byte, void>)Find("purr_embed_hears_verified", ref lacks);
            purr_embed_inspect = (delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*>)Find("purr_embed_inspect", ref lacks);
            purr_embed_late_views = (delegate* unmanaged[Cdecl]<IntPtr, PurrEntityId*, uint, byte, byte>)Find("purr_embed_late_views", ref lacks);
            purr_embed_view_pass = (delegate* unmanaged[Cdecl]<IntPtr, uint, byte>)Find("purr_embed_view_pass", ref lacks);
            purr_embed_view_verified = (delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*>)Find("purr_embed_view_verified", ref lacks);
            purr_embed_schema = (delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*>)Find("purr_embed_schema", ref lacks);
            purr_embed_log_next = (delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedSaid*, byte>)Find("purr_embed_log_next", ref lacks);
            purr_embed_problems = (delegate* unmanaged[Cdecl]<IntPtr, byte*>)Find("purr_embed_problems", ref lacks);
            purr_embed_built_by = (delegate* unmanaged[Cdecl]<byte*>)Find("purr_embed_built_by", ref lacks);
            purr_embed_reload_check = (delegate* unmanaged[Cdecl]<IntPtr, void>)Find("purr_embed_reload_check", ref lacks);
            purr_embed_command = (delegate* unmanaged[Cdecl]<IntPtr, uint, ulong, ulong, void*, uint, byte>)Find("purr_embed_command", ref lacks);
            purr_embed_host_command = (delegate* unmanaged[Cdecl]<IntPtr, uint, void*, uint, byte>)Find("purr_embed_host_command", ref lacks);
            purr_embed_refused = (delegate* unmanaged[Cdecl]<IntPtr, byte*>)Find("purr_embed_refused", ref lacks);
            purr_embed_opening = (delegate* unmanaged[Cdecl]<IntPtr, uint, void*, uint, byte>)Find("purr_embed_opening", ref lacks);
            purr_embed_opening_take = (delegate* unmanaged[Cdecl]<IntPtr, byte*, uint, uint>)Find("purr_embed_opening_take", ref lacks);
            purr_embed_local_object = (delegate* unmanaged[Cdecl]<IntPtr, uint, uint, ulong, ulong, uint, byte>)Find("purr_embed_local_object", ref lacks);
            purr_embed_local_value = (delegate* unmanaged[Cdecl]<IntPtr, uint, ulong, ulong, void*, uint, byte>)Find("purr_embed_local_value", ref lacks);
            purr_embed_local_field = (delegate* unmanaged[Cdecl]<IntPtr, uint, uint, ulong, ulong, void*, uint, byte>)Find("purr_embed_local_field", ref lacks);
            purr_embed_read_local_field = (delegate* unmanaged[Cdecl]<IntPtr, uint, uint, ulong, ulong, uint*, byte*>)Find("purr_embed_read_local_field", ref lacks);
            purr_embed_workers_create = (delegate* unmanaged[Cdecl]<IntPtr, ulong, IntPtr>)Find("purr_embed_workers_create", ref lacks);
            purr_embed_workers_frame = (delegate* unmanaged[Cdecl]<IntPtr, void>)Find("purr_embed_workers_frame", ref lacks);
            purr_embed_work = (delegate* unmanaged[Cdecl]<IntPtr, uint, uint, void*, uint, ulong>)Find("purr_embed_work", ref lacks);
            purr_embed_work_result = (delegate* unmanaged[Cdecl]<IntPtr, ulong, byte**, uint*, int>)Find("purr_embed_work_result", ref lacks);
            purr_embed_work_next = (delegate* unmanaged[Cdecl]<IntPtr, ulong>)Find("purr_embed_work_next", ref lacks);
            purr_embed_work_end = (delegate* unmanaged[Cdecl]<IntPtr, ulong, void>)Find("purr_embed_work_end", ref lacks);
            purr_embed_work_priority = (delegate* unmanaged[Cdecl]<IntPtr, ulong, uint, void>)Find("purr_embed_work_priority", ref lacks);
            purr_embed_request = (delegate* unmanaged[Cdecl]<IntPtr, uint, byte*, uint, uint>)Find("purr_embed_request", ref lacks);
            purr_embed_session_next = (delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedSessionEvent*, byte>)Find("purr_embed_session_next", ref lacks);
            purr_embed_player_at = (delegate* unmanaged[Cdecl]<IntPtr, uint, uint>)Find("purr_embed_player_at", ref lacks);
            purr_embed_packet_type = (delegate* unmanaged[Cdecl]<IntPtr, byte*, byte*, uint>)Find("purr_embed_packet_type", ref lacks);
            purr_embed_hear_packets = (delegate* unmanaged[Cdecl]<IntPtr, uint*, uint, byte>)Find("purr_embed_hear_packets", ref lacks);
            purr_embed_send_packet = (delegate* unmanaged[Cdecl]<IntPtr, uint, uint*, uint, void*, uint, byte>)Find("purr_embed_send_packet", ref lacks);
            purr_embed_packet_next = (delegate* unmanaged[Cdecl]<IntPtr, uint*, uint*, uint*, byte*>)Find("purr_embed_packet_next", ref lacks);
            purr_embed_words = (delegate* unmanaged[Cdecl]<IntPtr, uint, byte*>)Find("purr_embed_words", ref lacks);
            purr_embed_travel_of = (delegate* unmanaged[Cdecl]<IntPtr, PurrTravel*, void>)Find("purr_embed_travel_of", ref lacks);
            purr_embed_travel_keep = (delegate* unmanaged[Cdecl]<IntPtr, float, void>)Find("purr_embed_travel_keep", ref lacks);
            purr_embed_pause = (delegate* unmanaged[Cdecl]<IntPtr, byte, byte>)Find("purr_embed_pause", ref lacks);
            purr_embed_step = (delegate* unmanaged[Cdecl]<IntPtr, byte>)Find("purr_embed_step", ref lacks);
            purr_embed_show = (delegate* unmanaged[Cdecl]<IntPtr, uint, byte>)Find("purr_embed_show", ref lacks);
            purr_embed_continue = (delegate* unmanaged[Cdecl]<IntPtr, byte>)Find("purr_embed_continue", ref lacks);
            purr_embed_match_field = (delegate* unmanaged[Cdecl]<IntPtr, uint, uint, ulong, ulong, void*, uint, byte>)Find("purr_embed_match_field", ref lacks);
            purr_embed_match_fixed = (delegate* unmanaged[Cdecl]<IntPtr, byte*>)Find("purr_embed_match_fixed", ref lacks);
            purr_embed_recording = (delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*>)Find("purr_embed_recording", ref lacks);
            purr_embed_replay = (delegate* unmanaged[Cdecl]<IntPtr, byte*, uint, byte>)Find("purr_embed_replay", ref lacks);
            purr_embed_replay_end = (delegate* unmanaged[Cdecl]<IntPtr, void>)Find("purr_embed_replay_end", ref lacks);
            purr_embed_checkpoint_save = (delegate* unmanaged[Cdecl]<IntPtr, byte*, byte*, PurrEmbedCheckpoint*, byte>)Find("purr_embed_checkpoint_save", ref lacks);
            purr_embed_checkpoint_go = (delegate* unmanaged[Cdecl]<IntPtr, byte*, byte*, PurrEmbedCheckpoint*, byte>)Find("purr_embed_checkpoint_go", ref lacks);
            purr_embed_checkpoint_save_bytes = (delegate* unmanaged[Cdecl]<IntPtr, uint*, PurrEmbedCheckpoint*, byte*>)Find("purr_embed_checkpoint_save_bytes", ref lacks);
            purr_embed_checkpoint_load_bytes = (delegate* unmanaged[Cdecl]<IntPtr, byte*, uint, PurrEmbedCheckpoint*, byte>)Find("purr_embed_checkpoint_load_bytes", ref lacks);
            purr_embed_background = (delegate* unmanaged[Cdecl]<IntPtr, byte, void>)Find("purr_embed_background", ref lacks);
            purr_embed_profile = (delegate* unmanaged[Cdecl]<IntPtr, byte, void>)Find("purr_embed_profile", ref lacks);
            purr_embed_profile_window = (delegate* unmanaged[Cdecl]<IntPtr, float, uint*, byte*>)Find("purr_embed_profile_window", ref lacks);
            purr_embed_profile_clear = (delegate* unmanaged[Cdecl]<IntPtr, void>)Find("purr_embed_profile_clear", ref lacks);
            purr_embed_profile_of = (delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedProfileTotals*, void>)Find("purr_embed_profile_of", ref lacks);
            purr_embed_desync_check = (delegate* unmanaged[Cdecl]<IntPtr, byte, void>)Find("purr_embed_desync_check", ref lacks);
            purr_embed_correction_smoothing = (delegate* unmanaged[Cdecl]<IntPtr, float, void>)Find("purr_embed_correction_smoothing", ref lacks);
            purr_embed_network_supply = (delegate* unmanaged[Cdecl]<IntPtr, byte, uint, void>)Find("purr_embed_network_supply", ref lacks);
            purr_embed_tick_rate = (delegate* unmanaged[Cdecl]<IntPtr, uint, void>)Find("purr_embed_tick_rate", ref lacks);
            purr_embed_timeout = (delegate* unmanaged[Cdecl]<IntPtr, uint, void>)Find("purr_embed_timeout", ref lacks);
            purr_embed_late_join = (delegate* unmanaged[Cdecl]<IntPtr, int, void>)Find("purr_embed_late_join", ref lacks);
            purr_embed_network_says_lost = (delegate* unmanaged[Cdecl]<IntPtr, byte, void>)Find("purr_embed_network_says_lost", ref lacks);
            purr_embed_network_reliable = (delegate* unmanaged[Cdecl]<IntPtr, uint, byte, void>)Find("purr_embed_network_reliable", ref lacks);
            purr_embed_network_takes_codes = (delegate* unmanaged[Cdecl]<IntPtr, byte, void>)Find("purr_embed_network_takes_codes", ref lacks);
            purr_embed_consensus_room = (delegate* unmanaged[Cdecl]<IntPtr, uint, byte*, uint, byte, byte>)Find("purr_embed_consensus_room", ref lacks);
            purr_embed_consensus_roster = (delegate* unmanaged[Cdecl]<IntPtr, ulong*, uint>)Find("purr_embed_consensus_roster", ref lacks);
            purr_embed_network_of = (delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedNetwork*, void>)Find("purr_embed_network_of", ref lacks);
            purr_embed_network_address = (delegate* unmanaged[Cdecl]<IntPtr, uint, byte*, void>)Find("purr_embed_network_address", ref lacks);
            purr_embed_network_peer = (delegate* unmanaged[Cdecl]<IntPtr, uint, uint, byte, byte>)Find("purr_embed_network_peer", ref lacks);
            purr_embed_network_failed = (delegate* unmanaged[Cdecl]<IntPtr, uint, uint, byte*, byte>)Find("purr_embed_network_failed", ref lacks);
            purr_embed_network_place = (delegate* unmanaged[Cdecl]<IntPtr, uint, uint, byte*, byte>)Find("purr_embed_network_place", ref lacks);
            purr_embed_network_self = (delegate* unmanaged[Cdecl]<IntPtr, uint, void>)Find("purr_embed_network_self", ref lacks);
            purr_embed_network_in = (delegate* unmanaged[Cdecl]<IntPtr, uint, byte*, uint, uint>)Find("purr_embed_network_in", ref lacks);
            purr_embed_network_out = (delegate* unmanaged[Cdecl]<IntPtr, uint*, byte*>)Find("purr_embed_network_out", ref lacks);
            purr_embed_authenticates = (delegate* unmanaged[Cdecl]<IntPtr, byte, void>)Find("purr_embed_authenticates", ref lacks);
            purr_embed_proof_wanted = (delegate* unmanaged[Cdecl]<IntPtr, byte>)Find("purr_embed_proof_wanted", ref lacks);
            purr_embed_prove = (delegate* unmanaged[Cdecl]<IntPtr, byte*, uint, void>)Find("purr_embed_prove", ref lacks);
            purr_embed_prove_failed = (delegate* unmanaged[Cdecl]<IntPtr, byte*, void>)Find("purr_embed_prove_failed", ref lacks);
            purr_embed_check_next = (delegate* unmanaged[Cdecl]<IntPtr, PurrEmbedCheck*, byte>)Find("purr_embed_check_next", ref lacks);
            purr_embed_check_answer = (delegate* unmanaged[Cdecl]<IntPtr, ulong, byte*, uint, byte*, byte>)Find("purr_embed_check_answer", ref lacks);
#if PURR_HAS_DEV_CONSOLE
            purr_embed_console = (delegate* unmanaged[Cdecl]<IntPtr, byte*, uint, byte*>)Find("purr_embed_console");
#endif
#if UNITY_EDITOR
            purr_embed_edits_next = (delegate* unmanaged[Cdecl]<IntPtr, byte*>)Find("purr_embed_edits_next", ref lacks);
            purr_embed_edits_take = (delegate* unmanaged[Cdecl]<IntPtr, byte*, byte>)Find("purr_embed_edits_take", ref lacks);
            purr_embed_consensus_registers = (delegate* unmanaged[Cdecl]<IntPtr, byte, void>)Find("purr_embed_consensus_registers", ref lacks);
            purr_embed_consensus_unregistered = (delegate* unmanaged[Cdecl]<IntPtr, byte*, uint*, byte>)Find("purr_embed_consensus_unregistered", ref lacks);
            purr_embed_consensus_registered = (delegate* unmanaged[Cdecl]<IntPtr, byte*, void>)Find("purr_embed_consensus_registered", ref lacks);
            purr_embed_consensus_refusal = (delegate* unmanaged[Cdecl]<IntPtr, byte*>)Find("purr_embed_consensus_refusal", ref lacks);
#endif
            return lacks;
        }

        IntPtr Find(string name, ref string lacks)
        {
            var found = Find(name);
            if (found == IntPtr.Zero) lacks += (lacks == "" ? "" : ", ") + name;
            return found;
        }
#endif
#endif
    }
}
