// A WebGL player's match record (MatchRecord.cs) goes to the server its page came from, which is the test's
// (unity/tests/web_player.mjs): the record's text to /record, then how it ended to /result, which ends the test.
mergeInto(LibraryManager.library, {
    MatchRecordPost: function (record, result) {
        var text = UTF8ToString(record);
        var code = UTF8ToString(result);
        fetch("record", { method: "POST", body: text })
            .catch(function () {})
            .then(function () { return fetch("result", { method: "POST", body: code }); });
    },
    MatchRecordSay: function (line) {
        fetch("log", { method: "POST", body: UTF8ToString(line) }).catch(function () {});
    },
});
