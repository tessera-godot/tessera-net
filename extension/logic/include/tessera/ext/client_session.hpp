// SPDX-License-Identifier: Apache-2.0
// The client of a Tessera server without anything from Godot: a connection, the state it holds, and the
// events that a script would hear about. The Godot class is a thin layer over this one.
#pragma once

#include "tessera/ext/schema_description.hpp"
#include "tessera/ext/value_conversion.hpp"
#include "tessera/net/client_replica.hpp"
#include "tessera/net/input_round_trip.hpp"
#include "tessera/net/transport/transport.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tessera::ext {

enum class SessionState : uint8_t { Connecting, Handshaking, Connected, Rejected, Disconnected };

struct SessionEvent {
    enum class Kind : uint8_t { Connected, Disconnected, Rejected, EntityAppeared, EntityRemoved };

    Kind kind = Kind::Connected;
    uint64_t entity = 0;
    std::string reason; ///< Only for `Rejected`: why the server said no, in words.
};

struct NamedValue {
    std::string name;
    Value value;
};

struct EntityView {
    uint64_t id = 0;
    uint32_t type = 0;
    std::vector<NamedValue> properties;
};

/// The movement rule of the game, for the values a script sees: it changes `state` (the predicted
/// properties, by name; a position is a Vector3, an angle a Float, an integer or a choice an Int) to what it
/// becomes after one step of `dt_seconds` with `input`, and returns false if it could not. It may throw.
using ValueRule =
    std::function<bool(std::vector<NamedValue>& state, std::span<const uint8_t> input, double dt_seconds)>;

/// How a difference between the prediction and the server is shown (see `net::PredictionConfig`). The fields
/// are in the order smoothing, snap distance, longest time, so that the older form with two numbers still
/// works; `net::Predictor::SetSettings` takes smoothing, longest time, snap distance. Name the fields (or
/// assign them one by one) when you set the longest time.
struct PredictionSettings {
    double smoothing_seconds = 0.1;
    double snap_distance = 2.0;
    /// The longest a correction may take; 0 means the same as `smoothing_seconds` (see
    /// `net::PredictionConfig::smoothing_max_seconds`).
    double smoothing_max_seconds = 0.0;
};

struct PredictionReport {
    net::PredictionStatus status = net::PredictionStatus::Off;
    net::PredictionStats stats;
    std::string failure; ///< Why the rule failed, when `status` is `Failed`.
};

struct InterpolationReport {
    bool configured = false; ///< `SetInterpolation` was called (and not undone).
    bool running = false;    ///< Connected, and a state buffer has arrived since.
    uint32_t delay_ticks = 0;
    uint32_t max_delay_ticks = 0; ///< The longest delay it may choose; 0 when the delay is fixed.
    double snap_distance = 0.0;
    net::InterpolationStats stats;
    double lag_ticks = 0.0; ///< The newest tick applied minus the tick being shown.
};

/// Opens the transport for a connection to `host:port`. May throw; the session turns that into an error.
using TransportFactory =
    std::function<std::unique_ptr<net::ITransport>(const std::string& host, uint16_t port)>;

/// The time now in milliseconds, from a clock that only goes forward. Only the differences between two
/// readings matter.
using ClockMs = std::function<int64_t()>;

class ClientSession {
public:
    /// `clock` times the inputs (see `InputRoundTripReport`); without one the session reads the steady clock
    /// of the system.
    explicit ClientSession(TransportFactory factory, ClockMs clock = {});
    ~ClientSession();
    ClientSession(const ClientSession&) = delete;
    ClientSession& operator=(const ClientSession&) = delete;

    /// Starts a connection, closing the one there is (without events). Returns false, with the reason in
    /// `error`, if the schema is missing, the port is outside 1 to 65535, or the transport cannot open; the
    /// session is then disconnected. The session shares the schema: it stays alive as long as the session
    /// needs it.
    bool Connect(std::shared_ptr<const BuiltSchema> schema, const std::string& host, int port,
                 std::string& error);

    /// Closes the connection. Harmless in any state and when repeated; raises no events.
    void Disconnect() noexcept;

    /// Reads what arrived and appends the events it caused to `out`, in this order: Connected, EntityRemoved
    /// (by increasing id), EntityAppeared (by increasing id), then Rejected or Disconnected. A call from
    /// inside a call (a transport that calls back) does nothing.
    void Poll(std::vector<SessionEvent>& out);

    SessionState State() const noexcept;
    std::string RejectionText() const;

    /// Grows with every successful `Connect` and every `Disconnect` that ended a connection, so that a caller
    /// that hands out events can tell that its own handlers changed the connection under it.
    uint64_t Generation() const noexcept {
        return generation_;
    }

    /// Sends one input of the player and returns its sequence number (1, 2, 3, ...). Returns 0, and sends
    /// nothing, when the session is not connected, when the input is larger than `net::kMaxInputBytes`, or if
    /// anything goes wrong. Never throws, and may be called from anywhere, a transport callback included.
    uint32_t SendInput(std::span<const uint8_t> bytes) noexcept;

    /// The newest input the server has said it used (see `net::ClientReplica::ConfirmedInputSequence`); 0
    /// when none, and when there is no connection.
    uint32_t ConfirmedInputSequence() const noexcept;

    /// How long the inputs sent on this connection took to be confirmed, over the newest 120 (see
    /// `net::InputRoundTrip`); `silent_ms` is read against the clock of the session now. All zero or -1 when
    /// there is no connection. The times are the ones of the clock the session was given.
    net::InputRoundTripStats InputRoundTripReport() const;

    /// The id the server gave this client, or -1 while the session is not `Connected`.
    int64_t ConnectionId() const noexcept;

    /// Starts predicting the player's `entity`: `properties` are the names of what `rule` moves (positions,
    /// angles, integers and choices; flags and masks cannot be predicted). From then on `SendInput` applies
    /// the rule at once and each state of the server corrects it, and `PredictedProperty` reads the result.
    /// It begins with the first state that arrives after this call. Returns false, with the reason in
    /// `error`, when there is no connection, the entity or a name is not valid, the rule is empty or the
    /// settings are out of range. A rule that fails ends the prediction (see `Prediction`); the session goes
    /// on. The rule must not call back into the session (see `RuleRunning`).
    bool SetPrediction(uint64_t entity, const std::vector<std::string>& properties, ValueRule rule,
                       const PredictionSettings& settings, std::string& error);
    /// Stops predicting. Harmless in any state; a disconnection does the same.
    void ClearPrediction() noexcept;
    /// Changes the settings of the prediction that is set (and the ones a later `SetPrediction` would use are
    /// not touched). Returns false, with the reason in `error`, outside the ranges or with nothing set.
    bool SetPredictionSettings(const PredictionSettings& settings, std::string& error);
    /// Lets the correction of the prediction slide, and the time shown by the interpolation advance, by
    /// `seconds` (call it with the time that passed). Negative or not finite time does nothing.
    void Advance(double seconds) noexcept;
    /// The value to show for a property: the predicted one if `entity` is the predicted entity, the
    /// prediction is active and `name` is one of the predicted properties; otherwise the same as `Property`.
    std::optional<Value> PredictedProperty(uint64_t entity, std::string_view name) const;
    PredictionReport Prediction() const;
    /// True while the movement rule runs. The rule must not call back into the session: while it runs,
    /// `SendInput`, `Poll`, `Connect`, `Disconnect`, `SetPrediction`, `ClearPrediction`,
    /// `SetPredictionSettings` and `Advance` refuse to act (`SendInput` returns 0, `Connect` and
    /// `SetPrediction` return false with the reason in `error`).
    bool RuleRunning() const noexcept;
    /// Why the rule failed, the first time this is asked after it failed; empty before and afterwards. A
    /// new `SetPrediction` that fails again gives a new answer.
    std::string TakeRuleFailure();

    /// Shows the entities that are not predicted a little in the past, smoothed between two states of the
    /// server (see `net::Interpolator`): `delay_ticks` (0 to 30) is how far behind the newest state, and
    /// `snap_distance` (above 0, in world units) how far apart two states may be and still be blended. It
    /// works with or without a connection, and the settings stay through a disconnect and a new `Connect`.
    /// `max_delay_ticks`, 0 or from `delay_ticks` up to 30, lets the delay follow how late the states arrive,
    /// between `delay_ticks` and `max_delay_ticks` (0 keeps it fixed); the others are then shown further in
    /// the past when the network is bad. Returns false, with the reason in `error`, for a value out of range.
    /// The clock advances with `Advance`.
    bool SetInterpolation(uint32_t delay_ticks, double snap_distance, std::string& error,
                          uint32_t max_delay_ticks = 0);
    /// Stops interpolating and forgets the settings. Harmless in any state.
    void ClearInterpolation() noexcept;
    /// The value to show for a property of an entity that moves by itself. For the predicted entity (a
    /// prediction is set, in any state but off) it is what `PredictedProperty` gives, never an interpolated
    /// value. Otherwise, with interpolation running, a position or an angle is blended between the two
    /// states around the time being shown and anything else is the state in force at that time; in every
    /// other case it is the same as `Property`.
    std::optional<Value> InterpolatedProperty(uint64_t entity, std::string_view name) const;
    InterpolationReport Interpolation() const;

    /// The entities that have a state, by increasing id.
    std::vector<uint64_t> Entities() const;
    std::optional<Value> Property(uint64_t entity, std::string_view name) const;
    std::vector<EntityView> Snapshot() const;

private:
    void Close() noexcept;
    bool IsKnown(uint64_t entity) const noexcept;

    struct PredictionState; // the names the rule works on, and why it failed

    TransportFactory factory_;
    std::shared_ptr<const BuiltSchema> schema_;
    std::unique_ptr<net::ITransport> transport_;
    std::unique_ptr<net::ClientReplica> replica_;
    ClockMs clock_;
    net::InputRoundTrip round_trip_;
    std::vector<uint64_t> known_; // the entities with a state at the last poll, sorted
    SessionState previous_ = SessionState::Disconnected;
    uint64_t generation_ = 0;
    bool polling_ = false;
    std::shared_ptr<PredictionState> prediction_;
    mutable std::vector<double> predicted_numbers_; // what `PredictedProperty` reads into, sized when set
    bool interpolation_set_ = false; // the settings below are in force, whatever the connection
    net::InterpolationConfig interpolation_;
};

} // namespace tessera::ext
