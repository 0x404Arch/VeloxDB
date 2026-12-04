#pragma once

#include "config/config.hpp"
#include "store/store.hpp"

#include <string>

// Per-connection state for the single-threaded event loop.
// The RESP parser is pure and incremental; this struct holds the byte
// buffers that the event loop feeds to it and drains writes into.
struct connection
{
    int fd = -1;            // client socket
    std::string inbuf;      // unparsed inbound bytes
    std::string outbuf;     // outbound RESP responses pending write
    size_t out_written = 0; // bytes of outbuf already sent
    bool closed = false;    // set when the connection should be removed after draining
};

// Single-threaded event loop: accepts connections, drives the RESP parser,
// executes commands, and writes responses — all on one thread via a Poller.
void tcp_server(store* s, const config::Config& cfg);
