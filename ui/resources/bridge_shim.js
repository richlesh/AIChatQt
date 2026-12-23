// Defines window.javaBridge for the chat page: the Java ChatBridge method names, forwarded to the
// QWebChannel object "chatBridge". Page code calls these like synchronous void methods; calls made
// before the channel is connected are queued.
(function () {
    if (window.javaBridge) return;
    var names = __AICHAT_BRIDGE_METHODS__;
    var target = null;
    var queue = [];
    var bridge = {};
    names.forEach(function (name) {
        bridge[name] = function () {
            var args = Array.prototype.slice.call(arguments);
            if (target && typeof target[name] === 'function') {
                target[name].apply(target, args);
            } else {
                queue.push([name, args]);
            }
        };
    });
    window.javaBridge = bridge;

    function connect() {
        if (typeof QWebChannel === 'undefined' || typeof qt === 'undefined' || !qt.webChannelTransport) {
            setTimeout(connect, 20);
            return;
        }
        new QWebChannel(qt.webChannelTransport, function (channel) {
            target = channel.objects.chatBridge;
            var pending = queue;
            queue = [];
            pending.forEach(function (c) {
                if (target && typeof target[c[0]] === 'function') target[c[0]].apply(target, c[1]);
            });
        });
    }
    connect();
})();
