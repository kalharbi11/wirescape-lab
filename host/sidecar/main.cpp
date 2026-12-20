// SPDX-License-Identifier: GPL-3.0-only
#include "../audio/asio_diagnose.h"
#include "serve.h"
#include "session.h"
#include <csignal>
#include <iostream>
int main(int argc, char **argv) {
#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);
#endif
    try {
#ifndef _WIN32
        wirescape::sidecar::install_shutdown_signals();
#endif
        auto options = wirescape::sidecar::parse_options(argc, argv);
        if (options.asio_diagnose) { // before any Session or stream; no hello
            std::cout << wirescape::audio::run_asio_diagnose(options.directory) << std::endl;
            return 0;
        }
        wirescape::sidecar::Session session(std::move(options));
        wirescape::sidecar::Transport transport;
        transport.send(session.hello());
        transport.start();
        transport.wait_hello(); // strictly before render/pacing and device startup
        try {
            session.start();
            wirescape::sidecar::serve(session, transport);
            session.shutdown();
        } catch (const std::exception &e) {
            // Report the original control error before Transport's destructor
            // waits for stdin EOF and its shutdown watchdog can terminate us.
            std::cerr << "wirescape-engine control failure: " << e.what() << '\n';
            std::cerr.flush();
            throw;
        }
        transport.finish();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "wirescape-engine: " << e.what() << '\n';
        return 1;
    }
}
