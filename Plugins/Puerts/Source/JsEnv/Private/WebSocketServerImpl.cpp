/*
 * Tencent is pleased to support the open source community by making Puerts available.
 * Copyright (C) 2020 Tencent.  All rights reserved.
 * Puerts is licensed under the BSD 3-Clause License, except for the third-party components listed in the file 'LICENSE' which may
 * be subject to their corresponding license terms. This file is subject to the terms and conditions defined in file 'LICENSE',
 * which is part of this source code package.
 */

#if defined(WITH_WEBSOCKET)

#include "V8InspectorImpl.h"    // for PRAGMA_DISABLE_UNDEFINED_IDENTIFIER_WARNINGS
#include "V8Utils.h"

#ifndef THIRD_PARTY_INCLUDES_START
#define THIRD_PARTY_INCLUDES_START
#endif

#ifndef THIRD_PARTY_INCLUDES_END
#define THIRD_PARTY_INCLUDES_END
#endif

PRAGMA_DISABLE_UNDEFINED_IDENTIFIER_WARNINGS
#pragma warning(push)
#if defined(_MSC_VER)
#pragma warning(disable : 4251)
#endif
#include "v8.h"
#pragma warning(pop)

#define ASIO_NO_TYPEID    // UE需避免使用RTTI功能

#define ASIO_STANDALONE
#define _WEBSOCKETPP_CPP11_TYPE_TRAITS_
#define UI UI_ST
THIRD_PARTY_INCLUDES_START
#include "websocketpp/config/asio_no_tls.hpp"
#include "websocketpp/server.hpp"
#include "websocketpp/common/connection_hdl.hpp"
THIRD_PARTY_INCLUDES_END
#undef UI
PRAGMA_ENABLE_UNDEFINED_IDENTIFIER_WARNINGS

#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace PUERTS_NAMESPACE
{
#if !defined(USING_IN_UNREAL_ENGINE)
class DataTransfer
{
public:
    static void* GetArrayBufferData(v8::Local<v8::ArrayBuffer> InArrayBuffer)
    {
        size_t DataLength;
        return GetArrayBufferData(InArrayBuffer, DataLength);
    }

    static void* GetArrayBufferData(v8::Local<v8::ArrayBuffer> InArrayBuffer, size_t& DataLength)
    {
#if defined(HAS_ARRAYBUFFER_NEW_WITHOUT_STL)
        return v8::ArrayBuffer_Get_Data(InArrayBuffer, DataLength);
#else
#if USING_IN_UNREAL_ENGINE
        DataLength = InArrayBuffer->GetContents().ByteLength();
        return InArrayBuffer->GetContents().Data();
#else
        auto BS = InArrayBuffer->GetBackingStore();
        DataLength = BS->ByteLength();
        return BS->Data();
#endif
#endif
    }
};
#endif

class V8WebSocketServerImpl
{
public:
    V8WebSocketServerImpl(v8::Isolate* InIsolate, v8::Local<v8::Context> InContext, v8::Local<v8::Object> InSelf);

    using wspp_server = websocketpp::server<websocketpp::config::asio>;

    using wspp_connection_hdl = websocketpp::connection_hdl;

    using wspp_message_ptr = wspp_server::message_ptr;

    enum HandlerType
    {
        ON_LISTEN,
        ON_CONNECTION,
        ON_MESSAGE,
        ON_CLOSE,
        ON_FAIL,
        HANDLE_TYPE_END
    };

    void Listen(const v8::FunctionCallbackInfo<v8::Value>& Info);

    void SetHandles(const v8::FunctionCallbackInfo<v8::Value>& Info);

    void Send(const v8::FunctionCallbackInfo<v8::Value>& Info);

    void CloseConn(const v8::FunctionCallbackInfo<v8::Value>& Info);

    void CloseServer(const v8::FunctionCallbackInfo<v8::Value>& Info);

    void PollOne();

    void StopImmediately();

private:
    void OnOpen(wspp_connection_hdl Handle);

    void OnMessage(wspp_connection_hdl Handle, wspp_message_ptr Message);

    void OnClose(wspp_connection_hdl Handle);

    void OnFail(wspp_connection_hdl Handle);

    void Cleanup();

    int GetOrCreateConnId(wspp_connection_hdl Handle);

private:
    v8::Isolate* Isolate;

    v8::Global<v8::Context> GContext;

    v8::Global<v8::Object> GSelf;

    wspp_server Server;

    std::unordered_map<void*, int> HdlToId; // key by weak_ptr raw
    std::unordered_map<int, wspp_connection_hdl> IdToHdl;
    int NextId = 1;

    bool Listening = false;

    v8::Global<v8::Function> Handles[HANDLE_TYPE_END];
};

// Track all active servers so we can force-close them when JsEnv is destroyed
static std::unordered_set<V8WebSocketServerImpl*> GAllWsServers;

static V8WebSocketServerImpl* GetWebSocketServerFromHolder(const v8::FunctionCallbackInfo<v8::Value>& Info, bool bSilent = false)
{
    auto* Srv = static_cast<V8WebSocketServerImpl*>(Info.Holder()->GetAlignedPointerFromInternalField(0));
    if (!Srv && !bSilent)
    {
        FV8Utils::ThrowException(Info.GetIsolate(), "websocket server already disposed");
    }
    return Srv;
}

static void OnGarbageCollectedWithFreeSrv(const v8::WeakCallbackInfo<V8WebSocketServerImpl>& Data)
{
    V8WebSocketServerImpl* Srv = Data.GetParameter();
    if (Srv)
    {
        Srv->StopImmediately();
        GAllWsServers.erase(Srv);
        delete Srv;
    }
}

V8WebSocketServerImpl::V8WebSocketServerImpl(v8::Isolate* InIsolate, v8::Local<v8::Context> InContext, v8::Local<v8::Object> InSelf)
    : Isolate(InIsolate), GContext(InIsolate, InContext), GSelf(InIsolate, InSelf)
{
    GSelf.SetWeak<V8WebSocketServerImpl>(this, &OnGarbageCollectedWithFreeSrv, v8::WeakCallbackType::kInternalFields);
    GAllWsServers.insert(this);
}



void V8WebSocketServerImpl::Listen(const v8::FunctionCallbackInfo<v8::Value>& Info)
{
    int port = Info[0]->Int32Value(Info.GetIsolate()->GetCurrentContext()).FromMaybe(0);

    Server.clear_access_channels(websocketpp::log::alevel::all);
    Server.clear_error_channels(websocketpp::log::elevel::all);

    Server.set_open_handler(std::bind(&V8WebSocketServerImpl::OnOpen, this, std::placeholders::_1));
    Server.set_message_handler(std::bind(&V8WebSocketServerImpl::OnMessage, this, std::placeholders::_1, std::placeholders::_2));
    Server.set_close_handler(std::bind(&V8WebSocketServerImpl::OnClose, this, std::placeholders::_1));
    Server.set_fail_handler(std::bind(&V8WebSocketServerImpl::OnFail, this, std::placeholders::_1));

    Server.init_asio();
    Server.set_reuse_addr(true);

    websocketpp::lib::error_code ec;
    Server.listen(port, ec);
    if (ec)
    {
        std::stringstream ss;
        ss << "listen failed: " << ec.message() << "[" << ec.value() << "]";
        FV8Utils::ThrowException(Isolate, ss.str().c_str());
        return;
    }
    Server.start_accept();
    Listening = true;

    v8::Isolate::Scope IsolateScope(Isolate);
    v8::HandleScope HandleScope(Isolate);
    if (!Handles[ON_LISTEN].IsEmpty())
    {
        v8::Local<v8::Value> args[1];
        Handles[ON_LISTEN].Get(Isolate)->Call(GContext.Get(Isolate), v8::Undefined(Isolate), 0, args);
    }
}

void V8WebSocketServerImpl::SetHandles(const v8::FunctionCallbackInfo<v8::Value>& Info)
{
    for (int i = 0; i < HANDLE_TYPE_END; ++i)
    {
        if (Info[i]->IsFunction())
        {
            Handles[i].Reset(Isolate, Info[i].As<v8::Function>());
        }
    }
}

int V8WebSocketServerImpl::GetOrCreateConnId(wspp_connection_hdl Handle)
{
    void* key = Handle.lock().get();
    auto it = HdlToId.find(key);
    if (it != HdlToId.end()) return it->second;
    int id = NextId++;
    HdlToId[key] = id;
    IdToHdl[id] = Handle;
    return id;
}

void V8WebSocketServerImpl::Send(const v8::FunctionCallbackInfo<v8::Value>& Info)
{
    int connId = Info[0]->Int32Value(Info.GetIsolate()->GetCurrentContext()).FromMaybe(0);
    auto it = IdToHdl.find(connId);
    if (it == IdToHdl.end())
    {
        FV8Utils::ThrowException(Isolate, "invalid connection id");
        return;
    }
    websocketpp::lib::error_code ec;
    auto Value = Info[1];
    const void* bin = nullptr;
    size_t bin_len = 0;
    if (Value->IsString())
    {
        v8::String::Utf8Value str(Isolate, Value);
        std::string payload(*str, str.length());
        Server.send(it->second, payload, websocketpp::frame::opcode::TEXT, ec);
    }
    else if (Value->IsArrayBufferView())
    {
        v8::Local<v8::ArrayBufferView> BuffView = Value.As<v8::ArrayBufferView>();
        auto Ab = BuffView->Buffer();
        bin = static_cast<char*>(DataTransfer::GetArrayBufferData(Ab)) + BuffView->ByteOffset();
        bin_len = BuffView->ByteLength();
    }
    else if (Value->IsArrayBuffer())
    {
        auto Ab = v8::Local<v8::ArrayBuffer>::Cast(Value);
        size_t ByteLength;
        bin = DataTransfer::GetArrayBufferData(Ab, ByteLength);
        bin_len = ByteLength;
    }
    else
    {
        FV8Utils::ThrowException(Isolate, "data must be String/ArrayBuffer/ArrayBufferView");
        return;
    }

    if (bin)
    {
        Server.send(it->second, bin, bin_len, websocketpp::frame::opcode::BINARY, ec);
    }

    if (ec)
    {
        std::stringstream ss;
        ss << "could send because: " << ec.message() << "[" << ec.value() << "]";
        FV8Utils::ThrowException(Isolate, ss.str().c_str());
    }
}

void V8WebSocketServerImpl::CloseConn(const v8::FunctionCallbackInfo<v8::Value>& Info)
{
    int connId = Info[0]->Int32Value(Info.GetIsolate()->GetCurrentContext()).FromMaybe(0);
    websocketpp::close::status::value code = websocketpp::close::status::normal;
    std::string reason = "";
    if (Info[1]->IsInt32())
    {
        code = Info[1]->Int32Value(Info.GetIsolate()->GetCurrentContext()).FromJust();
    }
    if (Info[2]->IsString())
    {
        reason = *v8::String::Utf8Value(Isolate, Info[2]);
    }
    auto it = IdToHdl.find(connId);
    if (it != IdToHdl.end())
    {
        websocketpp::lib::error_code ec;
        Server.close(it->second, code, reason, ec);
        if (ec)
        {
            std::stringstream ss;
            ss << "close fail: " << ec.message() << "[" << ec.value() << "]";
            FV8Utils::ThrowException(Isolate, ss.str().c_str());
        }
    }
}

void V8WebSocketServerImpl::CloseServer(const v8::FunctionCallbackInfo<v8::Value>& Info)
{
    if (Listening)
    {
        Server.stop_listening();
        Server.stop();
        try
        {
            Server.get_io_service().stop();
        }
        catch (...)
        {
        }
        Server.reset();
        Listening = false;
    }
    Cleanup();
}

void V8WebSocketServerImpl::PollOne()
{
    if (Listening)
    {
        Server.poll_one();
    }
}

void V8WebSocketServerImpl::StopImmediately()
{
    if (Listening)
    {
        Server.stop_listening();
        Server.stop();
        try
        {
            Server.get_io_service().stop();
        }
        catch (...)
        {
        }
        Server.reset();
        Listening = false;
    }
    Cleanup();
}

void V8WebSocketServerImpl::OnOpen(wspp_connection_hdl InHandle)
{
    int id = GetOrCreateConnId(InHandle);
    v8::Isolate::Scope IsolateScope(Isolate);
    v8::HandleScope HandleScope(Isolate);
    if (!Handles[ON_CONNECTION].IsEmpty())
    {
        wspp_server::connection_ptr con = Server.get_con_from_hdl(InHandle);
        std::string remote = con->get_remote_endpoint();
        v8::Local<v8::Value> args[2] = {v8::Integer::New(Isolate, id),
            v8::String::NewFromUtf8(Isolate, remote.c_str(), v8::NewStringType::kNormal, remote.size()).ToLocalChecked()};
        Handles[ON_CONNECTION].Get(Isolate)->Call(GContext.Get(Isolate), v8::Undefined(Isolate), 2, args);
    }
}

void V8WebSocketServerImpl::OnMessage(wspp_connection_hdl InHandle, wspp_message_ptr InMessage)
{
    int id = GetOrCreateConnId(InHandle);
    v8::Isolate::Scope IsolateScope(Isolate);
    v8::HandleScope HandleScope(Isolate);
    if (!Handles[ON_MESSAGE].IsEmpty())
    {
        v8::Local<v8::Value> args[2];
        args[0] = v8::Integer::New(Isolate, id);
        if (InMessage->get_opcode() == websocketpp::frame::opcode::TEXT)
        {
            args[1] = v8::String::NewFromUtf8(Isolate, InMessage->get_payload().c_str(), v8::NewStringType::kNormal,
                                  InMessage->get_payload().size())
                          .ToLocalChecked();
        }
        else if (InMessage->get_opcode() == websocketpp::frame::opcode::BINARY)
        {
            v8::Local<v8::ArrayBuffer> Ab = v8::ArrayBuffer::New(Isolate, InMessage->get_payload().size());
            void* Buff = DataTransfer::GetArrayBufferData(Ab);
            ::memcpy(Buff, InMessage->get_payload().data(), InMessage->get_payload().size());
            args[1] = Ab;
        }
        else
        {
            args[1] = v8::Undefined(Isolate);
        }
        Handles[ON_MESSAGE].Get(Isolate)->Call(GContext.Get(Isolate), v8::Undefined(Isolate), 2, args);
    }
}

void V8WebSocketServerImpl::OnClose(wspp_connection_hdl InHandle)
{
    int id = GetOrCreateConnId(InHandle);
    v8::Isolate::Scope IsolateScope(Isolate);
    v8::HandleScope HandleScope(Isolate);
    if (!Handles[ON_CLOSE].IsEmpty())
    {
        wspp_server::connection_ptr con = Server.get_con_from_hdl(InHandle);
        v8::Local<v8::Value> args[3] = {v8::Integer::New(Isolate, id),
            v8::Integer::New(Isolate, con->get_remote_close_code()),
            v8::String::NewFromUtf8(Isolate, con->get_remote_close_reason().c_str(), v8::NewStringType::kNormal,
                con->get_remote_close_reason().size())
                .ToLocalChecked()};
        Handles[ON_CLOSE].Get(Isolate)->Call(GContext.Get(Isolate), v8::Undefined(Isolate), 3, args);
    }
    void* key = InHandle.lock().get();
    IdToHdl.erase(id);
    HdlToId.erase(key);
}

void V8WebSocketServerImpl::OnFail(wspp_connection_hdl InHandle)
{
    v8::Isolate::Scope IsolateScope(Isolate);
    v8::HandleScope HandleScope(Isolate);
    if (!Handles[ON_FAIL].IsEmpty())
    {
        wspp_server::connection_ptr con = Server.get_con_from_hdl(InHandle);
        std::stringstream ss;
        ss << "on fail: " << con->get_ec().message() << "[" << con->get_ec().value() << "]";
        v8::Local<v8::Value> args[1] = {v8::String::NewFromUtf8(Isolate, ss.str().c_str(), v8::NewStringType::kNormal,
            ss.str().size()).ToLocalChecked()};
        Handles[ON_FAIL].Get(Isolate)->Call(GContext.Get(Isolate), v8::Undefined(Isolate), 1, args);
    }
}

void V8WebSocketServerImpl::Cleanup()
{
    if (!Isolate)
    {
        return;
    }
    v8::Isolate::Scope IsolateScope(Isolate);
    v8::HandleScope HandleScope(Isolate);
    if (!GContext.IsEmpty())
    {
        v8::Local<v8::Context> LocalContext = GContext.Get(Isolate);
        v8::Context::Scope ContextScope(LocalContext);
        if (!GSelf.IsEmpty())
        {
            v8::Local<v8::Object> LocalSelf = GSelf.Get(Isolate);
            LocalSelf->SetAlignedPointerInInternalField(0, nullptr);
        }
    }
    Listening = false;
    IdToHdl.clear();
    HdlToId.clear();
    for (int i = 0; i < HANDLE_TYPE_END; ++i)
    {
        Handles[i].Reset();
    }
    GContext.Reset();
    GSelf.Reset();
    Isolate = nullptr;
}

} // namespace PUERTS_NAMESPACE

void InitWebsocketPPServerWrap(v8::Local<v8::Context> Context)
{
    auto Isolate = Context->GetIsolate();
    auto WSTemplate = v8::FunctionTemplate::New(Context->GetIsolate(),
        [](const v8::FunctionCallbackInfo<v8::Value>& Info)
        {
            auto srv = new PUERTS_NAMESPACE::V8WebSocketServerImpl(Info.GetIsolate(), Info.GetIsolate()->GetCurrentContext(), Info.This());
            Info.This()->SetAlignedPointerInInternalField(0, srv);
            srv->Listen(Info);
        });
    WSTemplate->InstanceTemplate()->SetInternalFieldCount(1);

    WSTemplate->PrototypeTemplate()->Set(v8::String::NewFromUtf8(Isolate, "setHandles").ToLocalChecked(),
        v8::FunctionTemplate::New(Isolate,
            [](const v8::FunctionCallbackInfo<v8::Value>& Info)
            {
                auto* Srv = PUERTS_NAMESPACE::GetWebSocketServerFromHolder(Info);
                if (!Srv)
                {
                    return;
                }
                Srv->SetHandles(Info);
            }));

    WSTemplate->PrototypeTemplate()->Set(v8::String::NewFromUtf8(Isolate, "send").ToLocalChecked(),
        v8::FunctionTemplate::New(Isolate,
            [](const v8::FunctionCallbackInfo<v8::Value>& Info)
            {
                auto* Srv = PUERTS_NAMESPACE::GetWebSocketServerFromHolder(Info);
                if (!Srv)
                {
                    return;
                }
                Srv->Send(Info);
            }));

    WSTemplate->PrototypeTemplate()->Set(v8::String::NewFromUtf8(Isolate, "closeConn").ToLocalChecked(),
        v8::FunctionTemplate::New(Isolate,
            [](const v8::FunctionCallbackInfo<v8::Value>& Info)
            {
                auto* Srv = PUERTS_NAMESPACE::GetWebSocketServerFromHolder(Info);
                if (!Srv)
                {
                    return;
                }
                Srv->CloseConn(Info);
            }));

    WSTemplate->PrototypeTemplate()->Set(v8::String::NewFromUtf8(Isolate, "close").ToLocalChecked(),
        v8::FunctionTemplate::New(Isolate,
            [](const v8::FunctionCallbackInfo<v8::Value>& Info)
            {
                auto* Srv = PUERTS_NAMESPACE::GetWebSocketServerFromHolder(Info, true);
                if (!Srv)
                {
                    return;
                }
                Srv->CloseServer(Info);
            }));

    WSTemplate->PrototypeTemplate()->Set(v8::String::NewFromUtf8(Isolate, "poll").ToLocalChecked(),
        v8::FunctionTemplate::New(Isolate,
            [](const v8::FunctionCallbackInfo<v8::Value>& Info)
            {
                auto* Srv = PUERTS_NAMESPACE::GetWebSocketServerFromHolder(Info, true);
                if (!Srv)
                {
                    return;
                }
                Srv->PollOne();
            }));

    Context->Global()->Set(Context, v8::String::NewFromUtf8(Isolate, "WebSocketPPServer").ToLocalChecked(),
        WSTemplate->GetFunction(Context).ToLocalChecked());
}

// Force close and delete all live websocket servers (called from JsEnv destruction)
void ShutdownWebsocketPPServers()
{
    // Make a copy to avoid iterator invalidation while deleting
    std::vector<PUERTS_NAMESPACE::V8WebSocketServerImpl*> ToClose;
    ToClose.reserve(PUERTS_NAMESPACE::GAllWsServers.size());
    for (auto* Srv : PUERTS_NAMESPACE::GAllWsServers)
    {
        ToClose.push_back(Srv);
    }
    for (auto* Srv : ToClose)
    {
        if (Srv)
        {
            Srv->StopImmediately();
            PUERTS_NAMESPACE::GAllWsServers.erase(Srv);
            delete Srv;
        }
    }
}

#endif
