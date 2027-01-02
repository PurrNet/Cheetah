// Unity's side of Purr on the web (PurrLibrary): Purr's own program runs beside
// Unity's in the page (purr-game.js, which Purr's build processor puts in it:
// purr.js with the game's WebAssembly and pack), with its own memory and
// threads, and is `Purr.host` to the page (platform/web/purr.js). What's here
// copies between that and Unity's heap, and nothing else. While the page is
// hidden Unity stops, and purr.js's worker keeps the match's frames going.
var PurrWebLibrary = {
    $PurrWeb: {
        started: false,
        out: {},
        // Where purr_embed_desc has each of its fields, in words
        // <embed_api desc>
        desc: {
            game: 0, pack: 1, packSize: 2, tickRate: 3, argc: 4, argv: 5, gameName: 6, relay: 7, libraryDir: 8,
            projectKey: 9, startHeld: 10, buildHint: 11, editor: 12,
        },
        // </embed_api>
        host: function () {
            return window.Purr.host;
        },
        // `embed` as PurrLibrary has it: 1 the match's program, 2 the workers of an editor's or a menu's with none
        work: function (embed) {
            return embed === 2 ? window.Purr.host.workers : window.Purr.host.work;
        },
        // `size` bytes of Unity's heap at `from`
        bytes: function (from, size) {
            return HEAPU8.subarray(from, from + size);
        },
        text: function (from) {
            return from ? UTF8ToString(from) : 0;
        },
        // Bytes of Purr's into a buffer of Unity's heap kept for `which`, with a 0 after them: where it is, 0 for none.
        // `size`, where Unity reads how many they are.
        copyOut: function (which, bytes, size) {
            if (size) HEAPU32[size >> 2] = bytes ? bytes.length : 0;
            if (!bytes) return 0;
            var held = PurrWeb.out[which] || (PurrWeb.out[which] = { ptr: 0, capacity: 0 });
            if (held.capacity <= bytes.length) {
                if (held.ptr) _free(held.ptr);
                held.capacity = Math.max(bytes.length + 1, held.capacity * 2, 256);
                held.ptr = _malloc(held.capacity);
            }
            HEAPU8.set(bytes, held.ptr);
            HEAPU8[held.ptr + bytes.length] = 0;
            return held.ptr;
        },
        // ...and into a struct Unity gave the place of, all 0 where the program isn't there
        copyTo: function (to, size, bytes) {
            if (bytes) HEAPU8.set(bytes.length > size ? bytes.subarray(0, size) : bytes, to);
            else HEAPU8.fill(0, to, to + size);
        },
        // A work's number is 64 bits: its low half is returned or passed, its high half written to or passed beside it
        number: function (number, high) {
            HEAPU32[high >> 2] = number / 4294967296;
            return number >>> 0;
        },
    },

    // A compiled method's arguments are purr/native.h's purr_native_arg each: where, 0, its length, its stride, its shape
    PurrWebNative__deps: ['$PurrWeb'],
    PurrWebNative: function (id, args, count) {
        var host = window.Purr && window.Purr.host;
        if (!host) return 0;
        var slots = [];
        for (var i = 0; i < count; ++i) {
            var a = (args + i * 24) >>> 2;
            var length = HEAP32[a + 2], stride = HEAPU32[a + 3], size = stride * (length < 0 ? 1 : length);
            var from = HEAPU32[a];
            if (length < -1 || from + size > HEAPU8.length) return -1;
            slots.push({ data: size ? PurrWeb.bytes(from, size) : null, count: length, stride: stride, shape: HEAPU32[a + 4] });
        }
        return host.native(id, slots);
    },

    PurrWebCreate__deps: ['$PurrWeb'],
    PurrWebCreate: function (desc) {
        var purr = window.Purr;
        if (!purr || !purr.start || !purr.host) {
            console.error('Purr: purr-game.js isn\'t in this page, or is another version\'s. Build the player again in Unity with the PurrNet Cheetah package, and keep all of its files.');
            return 0;
        }
        var at = desc >> 2, is = PurrWeb.desc;
        var argc = HEAP32[at + is.argc], argv = HEAPU32[at + is.argv], relay = HEAPU32[at + is.relay], projectKey = HEAPU32[at + is.projectKey];
        var args = [];
        for (var i = 1; i < argc; i++) args.push(UTF8ToString(HEAPU32[(argv >> 2) + i]));
        if (HEAPU8[desc + is.startHeld * 4]) args.push('--start-held'); // The page's program takes it (purr_embed_desc.start_held)
        purr.arguments = args;
        if (relay) purr.relay = UTF8ToString(relay);
        if (projectKey) purr.projectKey = UTF8ToString(projectKey);
        if (!PurrWeb.started) {
            PurrWeb.started = true;
            purr.start();
            return 1;
        }
        // The page keeps the embed across Unity runner restarts: what the new runner's arguments say that can be
        // another is said to it again
        var rate = args.lastIndexOf('--tick-rate');
        if (rate >= 0) purr.host.ask('tick_rate', Number(args[rate + 1]) >>> 0);
        var timeout = args.lastIndexOf('--timeout'); // None: the game's own again
        purr.host.ask('timeout', timeout >= 0 ? Number(args[timeout + 1]) >>> 0 : 0);
        purr.host.ask('network_says_lost', args.indexOf('--says-lost') >= 0 ? 1 : 0);
        if (args.indexOf('--consensus') >= 0) {
            // A new StartClient must explicitly ask it to join again, and a StartHost says its
            // room is one it opens.
            var join = args.lastIndexOf('--join');
            if (join < 0 || !args[join + 1]) return 0;
            if (!purr.host.ask('request', 2, args[join + 1], args.indexOf('--opens') >= 0 ? 1 : 0)) return 0;
        }
        return 1;
    },

    PurrWebLoaded__deps: ['$PurrWeb'],
    PurrWebLoaded: function () { return PurrWeb.host().ready() ? 1 : 0; },

    PurrWebDestroy: function () {
        // Purr's program lives as long as the page, as Unity's does
    },

    // 0, or -1 once the program has stopped for a fault: PurrWebFailure says which
    PurrWebFrame__deps: ['$PurrWeb'],
    PurrWebFrame: function (seconds, input, size, width, height) {
        return PurrWeb.host().frame(seconds, width, height, PurrWeb.bytes(input, size)) ? 0 : -1;
    },

    PurrWebFailure__deps: ['$PurrWeb'],
    PurrWebFailure: function () {
        var failure = PurrWeb.host().failure();
        return failure ? PurrWeb.copyOut('failure', new TextEncoder().encode(failure.message)) : 0;
    },

    PurrWebStatus__deps: ['$PurrWeb'],
    PurrWebStatus: function (status, size) { PurrWeb.copyTo(status, size, PurrWeb.host().status()); },

    PurrWebView__deps: ['$PurrWeb'],
    PurrWebView: function (size) { return PurrWeb.copyOut('view', PurrWeb.host().view(), size); },

    // The last frame's packet of the confirmed world, for a [Verified] value of a plain view
    PurrWebViewVerified__deps: ['$PurrWeb'],
    PurrWebViewVerified: function (size) { return PurrWeb.copyOut('verified', PurrWeb.host().viewVerified(), size); },

    // What Unity reads of the match (purr_embed_view_want): a bit for each of the schema's first `types` types, then as
    // many again for the local entities it shows, then one for each of the first `prefabs` prefabs, the local entities
    // shown by the prefab they're the root of
    PurrWebViewWant__deps: ['$PurrWeb'],
    PurrWebViewWant: function (bits, types, prefabs) {
        var words = ((types + 63) >>> 6) * 8;
        PurrWeb.host().viewWant(types, types ? PurrWeb.bytes(bits, words) : null, PurrWeb.bytes(bits + words, words),
            prefabs, PurrWeb.bytes(bits + words * 2, ((prefabs + 63) >>> 6) * 8));
    },

    // The game's [Embed] views run after the scripts' own (on `entities` when non-zero, rebuilding the packet when `rebuild` is non-zero)
    PurrWebLateViews__deps: ['$PurrWeb'],
    PurrWebLateViews: function (entities, count, rebuild) {
        return PurrWeb.host().lateViews(entities ? PurrWeb.bytes(entities, count * 16) : null, rebuild);
    },
    PurrWebHearAgain__deps: ['$PurrWeb'],
    PurrWebHearAgain: function (events, count) { PurrWeb.host().ask('hear_again', PurrWeb.bytes(events, count * 4)); },

    PurrWebSchema__deps: ['$PurrWeb'],
    PurrWebSchema: function (embed, size) { return PurrWeb.copyOut('schema', PurrWeb.work(embed).schema(), size); },

    PurrWebRequest__deps: ['$PurrWeb'],
    PurrWebRequest: function (kind, text, port) { return PurrWeb.host().ask('request', kind, PurrWeb.text(text), port) || 0; },

    PurrWebConsole__deps: ['$PurrWeb'],
    PurrWebConsole: function (line, mode) { return PurrWeb.copyOut('console', PurrWeb.host().console(UTF8ToString(line), mode)); },

    PurrWebCommand__deps: ['$PurrWeb'],
    PurrWebCommand: function (type, birthLow, birthHigh, lineageLow, lineageHigh, value, size) {
        return PurrWeb.host().command(type, birthLow, birthHigh, lineageLow, lineageHigh, PurrWeb.bytes(value, size));
    },

    // A command the start held opens with (purr_embed_opening): the scenes Unity has open
    PurrWebOpening__deps: ['$PurrWeb'],
    PurrWebOpening: function (type, value, size) {
        return size ? PurrWeb.host().ask('opening', type, PurrWeb.bytes(value, size)) || 0 : 0;
    },

    // A command the machine that runs the match says itself (purr_embed_host_command): the scenes its network loaded
    PurrWebHostCommand__deps: ['$PurrWeb'],
    PurrWebHostCommand: function (type, value, size) {
        return size ? PurrWeb.host().ask('host_command', type, PurrWeb.bytes(value, size)) || 0 : 0;
    },

    // One of Unity's own objects into a field of the game's local state (purr_embed_local_object): its number alone
    // crosses, as the object stays Unity's
    PurrWebLocalObject__deps: ['$PurrWeb'],
    PurrWebLocalObject: function (type, offset, birthLow, birthHigh, lineageLow, lineageHigh, item) {
        return PurrWeb.host().ask('local_object', type, offset, birthLow, birthHigh, lineageLow, lineageHigh, item) || 0;
    },

    // A value of a script's into the game's local state (purr_embed_local_value): its bytes copied in, as a command's
    PurrWebLocalValue__deps: ['$PurrWeb'],
    PurrWebLocalValue: function (type, birthLow, birthHigh, lineageLow, lineageHigh, value, size) {
        return PurrWeb.host().localValue(type, birthLow, birthHigh, lineageLow, lineageHigh, PurrWeb.bytes(value, size));
    },

    // A single field into the game's local state (purr_embed_local_field)
    PurrWebLocalField__deps: ['$PurrWeb'],
    PurrWebLocalField: function (type, offset, birthLow, birthHigh, lineageLow, lineageHigh, value, size) {
        return PurrWeb.host().localField(type, offset, birthLow, birthHigh, lineageLow, lineageHigh, PurrWeb.bytes(value, size));
    },

    // A single field read back from the game's local state (purr_embed_read_local_field)
    PurrWebReadLocalField__deps: ['$PurrWeb'],
    PurrWebReadLocalField: function (type, offset, birthLow, birthHigh, lineageLow, lineageHigh, size) {
        return PurrWeb.copyOut('localField', PurrWeb.host().readLocalField(type, offset, birthLow, birthHigh, lineageLow, lineageHigh), size);
    },

    // Long work on the game's worker threads (purr_embed_work and the rest), of a page with no match (purr_embed_workers_create)...
    PurrWebWorkersCreate: function () { return window.Purr && window.Purr.host ? window.Purr.host.workers.create() : 0; },
    PurrWebWorkersFrame: function () { window.Purr.host.workers.frame(); },
    PurrWebWorkersDestroy: function () { window.Purr.host.workers.destroy(); },

    // ...or of the match's
    PurrWebWork__deps: ['$PurrWeb'],
    PurrWebWork: function (embed, worker, priority, value, size, high) {
        return PurrWeb.number(PurrWeb.work(embed).start(worker, priority, PurrWeb.bytes(value, size)), high);
    },

    PurrWebWorkNext__deps: ['$PurrWeb'],
    PurrWebWorkNext: function (embed, high) { return PurrWeb.number(PurrWeb.work(embed).next(), high); },

    // Its state, and its result copied where Unity reads it until the next one is asked for
    PurrWebWorkResult__deps: ['$PurrWeb'],
    PurrWebWorkResult: function (embed, low, high, result, size) {
        var made = PurrWeb.work(embed).result((low >>> 0) + (high >>> 0) * 4294967296);
        HEAPU32[result >> 2] = PurrWeb.copyOut('work', made.bytes, size);
        return made.state;
    },

    PurrWebWorkEnd__deps: ['$PurrWeb'],
    PurrWebWorkEnd: function (embed, low, high) { PurrWeb.work(embed).end((low >>> 0) + (high >>> 0) * 4294967296); },

    PurrWebWorkPriority__deps: ['$PurrWeb'],
    PurrWebWorkPriority: function (embed, low, high, priority) {
        PurrWeb.work(embed).priority((low >>> 0) + (high >>> 0) * 4294967296, priority);
    },

    // Time travel (purr/embed.h): the program's own match, recorded, paused and replayed
    PurrWebTravel__deps: ['$PurrWeb'],
    PurrWebTravel: function (travel, size) { PurrWeb.copyTo(travel, size, PurrWeb.host().travel()); },

    PurrWebRecording__deps: ['$PurrWeb'],
    PurrWebRecording: function (size) { return PurrWeb.copyOut('recording', PurrWeb.host().recording(), size); },

    PurrWebReplay__deps: ['$PurrWeb'],
    PurrWebReplay: function (data, size) { return PurrWeb.host().ask('replay', PurrWeb.bytes(data, size)) || 0; },

    PurrWebCheckpointSave__deps: ['$PurrWeb'],
    PurrWebCheckpointSave: function (size, made, madeSize) {
        var at = PurrWeb.copyOut('checkpoint', PurrWeb.host().checkpointSave(), size);
        PurrWeb.copyTo(made, madeSize, PurrWeb.host().checkpoint());
        return at;
    },

    PurrWebCheckpointLoad__deps: ['$PurrWeb'],
    PurrWebCheckpointLoad: function (data, size, made, madeSize) {
        var loaded = PurrWeb.host().ask('checkpoint_load', PurrWeb.bytes(data, size)) || 0;
        PurrWeb.copyTo(made, madeSize, PurrWeb.host().checkpoint());
        return loaded;
    },

    // Why the last call did nothing (purr_embed_refused)
    PurrWebRefused__deps: ['$PurrWeb'],
    PurrWebRefused: function () { return PurrWeb.copyOut('refused', PurrWeb.host().refused()); },

    // What the match does now, in words (purr_embed_words)
    PurrWebWords__deps: ['$PurrWeb'],
    PurrWebWords: function (kind) { return PurrWeb.copyOut('words', PurrWeb.host().words(kind)); },

    // The next thing that became of the session (purr_embed_session_next), 0 for no more
    PurrWebSessionNext__deps: ['$PurrWeb'],
    PurrWebSessionNext: function (event, size) {
        var next = PurrWeb.host().sessionNext();
        if (!next) return 0;
        PurrWeb.copyTo(event, size, next);
        return 1;
    },

    // Packets between players' machines (purr_embed_send_packet)
    PurrWebPacketType__deps: ['$PurrWeb'],
    PurrWebPacketType: function (name, shape) { return PurrWeb.host().packetType(UTF8ToString(name), UTF8ToString(shape)); },
    PurrWebHearPackets__deps: ['$PurrWeb'],
    PurrWebHearPackets: function (types, count) { return PurrWeb.host().hearPackets(PurrWeb.bytes(types, count * 4)) || 0; },
    PurrWebSendPacket__deps: ['$PurrWeb'],
    PurrWebSendPacket: function (type, everyone, players, count, data, size) {
        return PurrWeb.host().sendPacket(type, everyone ? null : PurrWeb.bytes(players, count * 4), PurrWeb.bytes(data, size)) || 0;
    },
    // The next that came into `packet`, whose sender and type come before its bytes: how many bytes in all, 0 for no more
    PurrWebPacketNext__deps: ['$PurrWeb'],
    PurrWebPacketNext: function (packet, size) {
        var next = PurrWeb.host().packetNext();
        if (!next) return 0;
        PurrWeb.copyTo(packet, size, next);
        return next.length;
    },

    // purr/embed.h's calls that take and give plain values, passed on as they are. What gives nothing back is a
    // setting: one said before the page's program is there is given with its first frame
    // <embed_api calls>
    PurrWebPlayerCamera__deps: ['$PurrWeb'],
    PurrWebPlayerCamera: function (x, y, z, pitch, yaw, roll, field_of_view, aspect, near_clip, far_clip, half_height, orthographic) {
        PurrWeb.host().keep('player_camera', x, y, z, pitch, yaw, roll, field_of_view, aspect, near_clip, far_clip, half_height, orthographic);
    },
    PurrWebViewAgain__deps: ['$PurrWeb'],
    PurrWebViewAgain: function () {
        return PurrWeb.host().ask('view_again') || 0;
    },
    PurrWebHearsVerified__deps: ['$PurrWeb'],
    PurrWebHearsVerified: function (hears) {
        PurrWeb.host().keep('hears_verified', hears);
    },
    PurrWebViewPass__deps: ['$PurrWeb'],
    PurrWebViewPass: function (pass) {
        return PurrWeb.host().ask('view_pass', pass) || 0;
    },
    PurrWebPlayerAt__deps: ['$PurrWeb'],
    PurrWebPlayerAt: function (place) {
        return PurrWeb.host().ask('player_at', place) || 0;
    },
    PurrWebTravelKeep__deps: ['$PurrWeb'],
    PurrWebTravelKeep: function (seconds) {
        PurrWeb.host().keep('travel_keep', seconds);
    },
    PurrWebPause__deps: ['$PurrWeb'],
    PurrWebPause: function (paused) {
        return PurrWeb.host().ask('pause', paused) || 0;
    },
    PurrWebStep__deps: ['$PurrWeb'],
    PurrWebStep: function () {
        return PurrWeb.host().ask('step') || 0;
    },
    PurrWebShow__deps: ['$PurrWeb'],
    PurrWebShow: function (tick) {
        return PurrWeb.host().ask('show', tick) || 0;
    },
    PurrWebContinue__deps: ['$PurrWeb'],
    PurrWebContinue: function () {
        return PurrWeb.host().ask('continue') || 0;
    },
    PurrWebReplayEnd__deps: ['$PurrWeb'],
    PurrWebReplayEnd: function () {
        PurrWeb.host().ask('replay_end');
    },
    PurrWebBackground__deps: ['$PurrWeb'],
    PurrWebBackground: function (on) {
        PurrWeb.host().keep('background', on);
    },
    PurrWebDesyncCheck__deps: ['$PurrWeb'],
    PurrWebDesyncCheck: function (on) {
        PurrWeb.host().keep('desync_check', on);
    },
    PurrWebCorrectionSmoothing__deps: ['$PurrWeb'],
    PurrWebCorrectionSmoothing: function (scale) {
        PurrWeb.host().keep('correction_smoothing', scale);
    },
    PurrWebNetworkSupply__deps: ['$PurrWeb'],
    PurrWebNetworkSupply: function (supplied, datagram) {
        PurrWeb.host().keep('network_supply', supplied, datagram);
    },
    PurrWebTickRate__deps: ['$PurrWeb'],
    PurrWebTickRate: function (rate) {
        PurrWeb.host().keep('tick_rate', rate);
    },
    PurrWebTimeout__deps: ['$PurrWeb'],
    PurrWebTimeout: function (seconds) {
        PurrWeb.host().keep('timeout', seconds);
    },
    PurrWebLateJoin__deps: ['$PurrWeb'],
    PurrWebLateJoin: function (how) {
        PurrWeb.host().keep('late_join', how);
    },
    PurrWebNetworkSaysLost__deps: ['$PurrWeb'],
    PurrWebNetworkSaysLost: function (says) {
        PurrWeb.host().keep('network_says_lost', says);
    },
    PurrWebNetworkReliable__deps: ['$PurrWeb'],
    PurrWebNetworkReliable: function (serial, reliable) {
        PurrWeb.host().keep('network_reliable', serial, reliable);
    },
    PurrWebNetworkTakesCodes__deps: ['$PurrWeb'],
    PurrWebNetworkTakesCodes: function (takes) {
        PurrWeb.host().keep('network_takes_codes', takes);
    },
    PurrWebNetworkPeer__deps: ['$PurrWeb'],
    PurrWebNetworkPeer: function (serial, peer, connected) {
        return PurrWeb.host().ask('network_peer', serial, peer, connected) || 0;
    },
    PurrWebNetworkSelf__deps: ['$PurrWeb'],
    PurrWebNetworkSelf: function (number) {
        PurrWeb.host().keep('network_self', number);
    },
    PurrWebProofWanted__deps: ['$PurrWeb'],
    PurrWebProofWanted: function () {
        return PurrWeb.host().ask('proof_wanted') || 0;
    },
    // </embed_api>

    PurrWebNetwork__deps: ['$PurrWeb'],
    PurrWebNetwork: function (state, size) { PurrWeb.copyTo(state, size, PurrWeb.host().network()); },

    PurrWebNetworkAddress__deps: ['$PurrWeb'],
    PurrWebNetworkAddress: function (serial, text) { PurrWeb.host().ask('network_address', serial, UTF8ToString(text)); },

    PurrWebConsensusRoom__deps: ['$PurrWeb'],
    PurrWebConsensusRoom: function (serial, route, port, create) {
        return PurrWeb.host().ask('consensus_room', serial, UTF8ToString(route), port, create) || 0;
    },

    PurrWebConsensusRoster__deps: ['$PurrWeb'],
    PurrWebConsensusRoster: function (players) {
        var roster = PurrWeb.host().roster();
        PurrWeb.copyTo(players, 16, roster);
        return roster ? roster[16] : 0;
    },

    PurrWebNetworkFailed__deps: ['$PurrWeb'],
    PurrWebNetworkFailed: function (serial, reason, message) {
        return PurrWeb.host().ask('network_failed', serial, reason, PurrWeb.text(message)) || 0;
    },

    PurrWebNetworkPlace__deps: ['$PurrWeb'],
    PurrWebNetworkPlace: function (serial, peer, where) {
        return PurrWeb.host().ask('network_place', serial, peer, PurrWeb.text(where)) || 0;
    },

    PurrWebNetworkIn__deps: ['$PurrWeb'],
    PurrWebNetworkIn: function (serial, records, size) { return PurrWeb.host().networkIn(serial, PurrWeb.bytes(records, size)); },

    PurrWebNetworkOut__deps: ['$PurrWeb'],
    PurrWebNetworkOut: function (size) { return PurrWeb.copyOut('network', PurrWeb.host().networkOut(), size); },

    // Who the players are (purr/embed.h): whether the game checks them, the proof a join wants, and those to check
    PurrWebAuthenticates__deps: ['$PurrWeb'],
    PurrWebAuthenticates: function (on) { return PurrWeb.host().ask('authenticates', on) === null ? 0 : 1; },

    PurrWebProve__deps: ['$PurrWeb'],
    PurrWebProve: function (proof, size) { PurrWeb.host().ask('prove', PurrWeb.bytes(proof, size)); },

    PurrWebProveFailed__deps: ['$PurrWeb'],
    PurrWebProveFailed: function (message) { PurrWeb.host().ask('prove_failed', PurrWeb.text(message)); },

    // The player's number, and the proof it sent, copied where Unity reads it until the next one is asked for
    PurrWebCheckNext__deps: ['$PurrWeb'],
    PurrWebCheckNext: function (proof, size) {
        var id = PurrWeb.host().checkNext();
        HEAPU32[proof >> 2] = PurrWeb.copyOut('proof', id ? PurrWeb.host().checkProof() : null, size);
        return id;
    },

    // An account, or a message and no account. Neither is a check that broke
    PurrWebCheckAnswer__deps: ['$PurrWeb'],
    PurrWebCheckAnswer: function (id, account, size, message) {
        return (account ? PurrWeb.host().ask('check_answer', id, PurrWeb.bytes(account, size), 0)
            : PurrWeb.host().ask('check_answer', id, 0, 0, PurrWeb.text(message))) || 0;
    },
};

autoAddDeps(PurrWebLibrary, '$PurrWeb');
mergeInto(LibraryManager.library, PurrWebLibrary);
