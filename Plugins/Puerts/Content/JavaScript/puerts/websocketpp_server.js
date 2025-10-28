/*
* Tencent is pleased to support the open source community by making Puerts available.
* Copyright (C) 2020 Tencent.  All rights reserved.
* Puerts is licensed under the BSD 3-Clause License, except for the third-party components listed in the file 'LICENSE' which may be subject to their corresponding license terms.
* This file is subject to the terms and conditions defined in file 'LICENSE', which is part of this source code package.
*/

var global = global || (function () { return this; }());
(function (global) {
    const WebSocketPPServer = global.WebSocketPPServer;

    class EventEmitter {
        constructor() {
            this._listeners = {};
        }
        on(type, cb) {
            if (!this._listeners[type]) this._listeners[type] = [];
            this._listeners[type].push(cb);
            return this;
        }
        off(type, cb) {
            const arr = this._listeners[type];
            if (!arr) return this;
            const i = arr.indexOf(cb);
            if (i >= 0) arr.splice(i, 1);
            return this;
        }
        emit(type, ...args) {
            const arr = this._listeners[type];
            if (!arr) return true;
            const stack = arr.slice();
            for (let i = 0; i < stack.length; i++) {
                try { stack[i].apply(this, args); } catch {}
            }
            return true;
        }
    }

    const readyStates = ['CONNECTING', 'OPEN', 'CLOSING', 'CLOSED'];

    class WebSocket extends EventEmitter {
        constructor(server, connId, remote) {
            super();
            this._server = server;
            this._id = connId;
            this._remote = remote;
            this._readyState = WebSocket.OPEN;
            this.binaryType = 'arraybuffer';
        }
        get readyState() { return this._readyState; }
        get protocol() { return ''; }
        get remoteAddress() { return this._remote; }
        send(data, options, cb) {
            try {
                this._server._raw.send(this._id, data);
                if (cb) cb();
            } catch (e) {
                this.emit('error', e.message || String(e));
                if (cb) cb(e);
            }
        }
        ping(data, cb) { /* optional: noop for now */ if (cb) cb(); }
        pong(data, cb) { /* optional: noop for now */ if (cb) cb(); }
        terminate() { this.close(1006, 'terminated'); }
        close(code, reason) {
            try {
                this._server._raw.closeConn(this._id, code, reason);
            } catch (e) {
                this.emit('error', e.message || String(e));
            }
            this._readyState = WebSocket.CLOSING;
        }
    }
    for (let i = 0; i < readyStates.length; i++) {
        Object.defineProperty(WebSocket, readyStates[i], { enumerable: true, value: i });
        Object.defineProperty(WebSocket.prototype, readyStates[i], { enumerable: true, value: i });
    }

    class WebSocketServer extends EventEmitter {
        constructor(options) {
            super();
            const port = options && options.port;
            const host = options && options.host;
            if (typeof port !== 'number') throw new Error('WebSocketServer requires options.port');
            this._raw = new WebSocketPPServer(port, host);
            this._pendingEvents = [];
            this.clients = new Set();
            this.options = options || {};

            this._raw.setHandles(
                // listening
                () => { this._addPendingEvent({ type: 'listening' }); },
                // connection(connId, remote)
                (connId, remote) => {
                    const ws = new WebSocket(this, connId, remote);
                    this.clients.add(ws);
                    this._addPendingEvent({ type: 'connection', ws: ws, request: { url: '', remoteAddress: remote } });
                },
                // message(connId, data)
                (connId, data) => {
                    const ws = this._findClient(connId);
                    if (ws) this._addPendingEvent({ type: 'message', ws: ws, data: data });
                },
                // close(connId, code, reason)
                (connId, code, reason) => {
                    const ws = this._findClient(connId);
                    if (ws) {
                        ws._readyState = WebSocket.CLOSING;
                        this._addPendingEvent({ type: 'close', ws: ws, code: code, reason: reason });
                        this.clients.delete(ws);
                    }
                },
                // fail(err)
                (err) => {
                    this._addPendingEvent({ type: 'error', error: err });
                }
            );

            this._tid = setInterval(() => this._poll(), 1);
        }

        address() { return { address: this.options.host || '0.0.0.0', port: this.options.port }; }

        broadcast(data) {
            for (const ws of this.clients) {
                ws.send(data);
            }
        }

        close(cb) {
            try { this._raw.close(); } catch (e) { this._addPendingEvent({ type: 'error', error: e.message || String(e) }); }
            if (this._tid) { try { clearInterval(this._tid); } catch {} this._tid = 0; }
            if (cb) cb();
        }

        _findClient(connId) {
            for (const ws of this.clients) { if (ws._id === connId) return ws; }
            return undefined;
        }

        _addPendingEvent(ev) { this._pendingEvents.push(ev); }

        _poll() {
            if (this._pendingEvents.length === 0) {
                this._raw.poll();
            }
            const ev = this._pendingEvents.shift();
            if (!ev) return;
            switch (ev.type) {
                case 'listening': this.emit('listening'); break;
                case 'connection': this.emit('connection', ev.ws, ev.request); break;
                case 'message': ev.ws.emit('message', ev.data); break;
                case 'close': ev.ws._readyState = WebSocket.CLOSED; ev.ws.emit('close', ev.code, ev.reason); break;
                case 'error': this.emit('error', ev.error); break;
            }
        }
    }

    global.WebSocketServer = WebSocketServer;
}(global));

