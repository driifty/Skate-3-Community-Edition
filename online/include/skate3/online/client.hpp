#pragma once
// Online play: the game's side of the connection to the Skate 2 Rust port's dedicated server (skate2-net
// `client.rs`). ClientCore is the logic over datagrams; Client runs it on a UDP socket in its own thread, so neither
// a slow network nor the frame codec ever holds up a simulation tick.
#include "skate3/online/frames.hpp"
#include "skate3/online/protocol.hpp"
#include "skate3/online/transport.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace skate3::online {

// Why the connection ended.
struct Disconnect {
    enum class Kind {
        Unreachable, // the server never answered
        Refused,     // the server refused the connection (code: refuse::*)
        Closed,      // the server closed it (code: leave::*)
        TimedOut,    // no datagram arrived for TIMEOUT
        Network,     // the address could not be resolved or the socket failed (text)
    };
    Kind kind = Kind::Network;
    std::uint8_t code = 0;
    std::string text;
};

// What the game hears from the client.
struct ClientEvent {
    enum class Kind {
        SignedIn,     // user_id
        Disconnected, // disconnect
        Message,      // message
        Frame,        // user_id, frame, run_end: a remote player's replay frame, decoded
        Facts,        // user_id, message (tick, stint, notes, data): a remote player's challenge facts of one tick
    };
    Kind kind = Kind::Message;
    std::uint64_t user_id = 0;
    Disconnect disconnect;
    ServerMessage message;
    NetFrame frame;
    bool run_end = false;
};

// The client's logic over datagrams.
class ClientCore {
public:
    ClientCore(std::uint64_t nonce, std::string_view nickname, std::string_view game_version, const Build& build, TimePoint now);

    bool closed() const { return state_ == State::Closed; }
    bool connected() const { return state_ == State::Connected; }
    std::optional<Duration> rtt() const { return rtt_; } // the last ping's round trip
    TransportStats stats() const { return endpoint_ ? endpoint_->stats() : TransportStats(); }
    std::vector<ClientEvent> take_events();
    std::vector<Bytes> take_outgoing();

    void disconnect();                                      // ends the connection, telling the server
    void send(ByteSpan message);                            // an encoded client message, for reliable delivery
    void send_frames(const std::vector<NetFrame>& frames);  // a run of the player's frames
    void receive(ByteSpan datagram, TimePoint now);         // a datagram from the server
    void update(TimePoint now);                             // retries, acks, pings and the connection's datagrams

private:
    enum class State { Connecting, Connected, Closed };
    void close(Disconnect reason);
    void drain(TimePoint now);
    void handle(ServerMessage message, TimePoint now);
    std::optional<std::uint64_t> user_of(std::uint8_t slot) const;

    State state_ = State::Connecting;
    Build build_;
    Bytes hello_;
    std::uint64_t nonce_ = 0;
    TimePoint next_attempt_;
    TimePoint deadline_;
    std::optional<Handshake> handshake_;
    std::unique_ptr<Endpoint> endpoint_;
    std::vector<ClientEvent> events_;
    std::vector<Bytes> outgoing_;
    FrameSender own_frames_;
    std::unordered_map<std::uint64_t, FrameReceiver> remote_frames_;
    std::unordered_map<std::uint64_t, std::uint8_t> slots_;
    std::unordered_map<std::uint64_t, std::pair<std::uint32_t, std::uint32_t>> acks_sent_;
    TimePoint epoch_;
    std::optional<TimePoint> last_ping_;
    std::optional<Duration> rtt_;
    bool signed_in_ = false;
};

// A connection to the dedicated server on its own thread.
class Client {
public:
    // Starts connecting to `server` ("host:port", or a host at the default port) as `nickname`.
    Client(std::string server, std::string nickname, std::string game_version, const Build& build);
    ~Client(); // tells the server and joins the thread
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    void send(Bytes message); // an encoded client message, reliable
    // Reliable messages, then a run of replay frames: one datagram where they fit.
    void send_tick(std::vector<Bytes> messages, std::vector<NetFrame> frames);
    // Whether the game is loading: meanwhile the thread says Busy for it whenever the game has said nothing for a
    // while (the server drops a member silent for two seconds).
    void set_loading(bool loading);
    std::vector<ClientEvent> poll(); // everything heard since the last call
    // The last ping's round trip in milliseconds, or a negative value before one.
    double rtt_ms() const;
    TransportStats stats() const;

    struct Shared; // the thread's side (client.cpp)

private:
    std::shared_ptr<Shared> shared_;
};

} // namespace skate3::online
