// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "session.h"
namespace wirescape::sidecar {
// The control loop, shared by the desktop process and any host that runs the engine in-process.
// Call after hello and Session::start; returns when the transport reaches end of input.
inline void serve(Session &session, Transport &transport) {
    auto status = std::chrono::steady_clock::now(), telemetry = status, devices = status;
    for (;;) {
        Request request;
        if (transport.next(request, std::chrono::milliseconds(5))) {
            auto reply = session.reply(request);
            // Unsubscribe drops queued but never interrupts an in-flight
            // controller write; that write finishes before this reply.
            if (reply.value("ok", false) && request.value.contains("type") &&
                request.value["type"] == "controllerStream" && reply["result"]["kinds"].empty())
                transport.discard_controller();
            transport.send(reply);
            transport.complete(request);
            for (auto &event : session.take_config_events()) transport.send(std::move(event));
            if (reply.value("ok", false) && request.value.contains("type") &&
                (request.value["type"] == "selectAudioDevice" || request.value["type"] == "setMidiEnabled"))
                transport.send(session.devices());
        }
        if (transport.eof()) break;
        auto now = std::chrono::steady_clock::now();
        if (now - status >= std::chrono::milliseconds(100)) {
            auto snapshot = session.status();
            const bool lost = snapshot["status"]["audio"]["state"] == "device-lost";
            transport.send(std::move(snapshot), !lost); // Do not coalesce away the loss notification.
            status = now;
        }
        if (now - telemetry >= std::chrono::milliseconds(34)) {
            transport.send(session.telemetry(), true);
            telemetry = now;
        }
        if (now - devices >= std::chrono::milliseconds(100)) {
            if (session.poll()) transport.send(session.devices());
            for (auto &event : session.take_config_events()) transport.send(std::move(event));
            devices = now;
        }
        // Status/telemetry retain priority. No drain while a previous
        // controller push is queued or in-flight; keep events in capture.
        if (transport.controller_available()) {
            auto controller = session.controller();
            if (!controller.is_null()) transport.send(std::move(controller), true);
        }
    }
}
} // namespace wirescape::sidecar
