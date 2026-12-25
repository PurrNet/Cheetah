mergeInto(LibraryManager.library, {
    // A page may only copy text shortly after a click, and some never may: those show the link to copy by hand
    HostAndJoinCopy: function (text) {
        var link = UTF8ToString(text);
        var show = function () { window.prompt("Copy this link:", link); };
        if (navigator.clipboard) navigator.clipboard.writeText(link).catch(show);
        else show();
    }
});
