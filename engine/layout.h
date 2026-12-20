// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "instance.h"

namespace wirescape::engine2 {
// 0029 section 4: one instance's host-owned readout floats, 16-byte aligned.
// Created once with the instance (add_node) and shared by every layout entry
// of that same instance, so a kept instance keeps its last values across an
// edit (A166 9.4). Only render writes or reads the floats; only the control
// owner copies or drops the shared owner (layout build and retirement).
struct ReadoutStore {
    uint32_t count = 0;
    float *values = nullptr;
    explicit ReadoutStore(uint32_t n) : count(n) {
        values = static_cast<float *>(::operator new(sizeof(float) * n, std::align_val_t(16)));
        std::fill(values, values + n, 0.f);
    }
    ~ReadoutStore() { ::operator delete(values, std::align_val_t(16)); }
    ReadoutStore(const ReadoutStore &) = delete;
    ReadoutStore &operator=(const ReadoutStore &) = delete;
};
// Render view of the store: {0, nullptr} for a module that declares none.
struct ReadoutSlots {
    uint32_t count = 0;
    float *values = nullptr;
    std::shared_ptr<ReadoutStore> owner;
    void create(uint32_t n) {
        owner = n ? std::make_shared<ReadoutStore>(n) : nullptr;
        count = n;
        values = owner ? owner->values : nullptr;
    }
};
struct Slot {
    uint32_t index = 0, component = 0;
    bool loop = false, touched = false;
    Instance::Pitch pitch; // Layout-owned observation mapping; live pitch history stays in Instance.
    std::vector<Edge *> incoming, signal_edges;
    std::vector<std::vector<Edge *>> modulation, outgoing, transition_inputs;
    std::vector<uint8_t> output_connected; // 1 when a live (not removed) cable leaves the output port
    std::vector<Buffer> in;
    std::vector<ws2_signal> in_view, param_view;
    std::vector<uint32_t> event_tap_slots; // Precomputed event-output -> telemetry slot; empty when untapped.
    ReadoutSlots readouts;
};
// A topology entry belongs to exactly one layout; the instance can outlive it.
// Layouts reference instances; only the control owner owns their lifetime.
struct Node {
    Instance &instance;
    Slot slot;
    bool retired = false; // Process only for outgoing fades, not ingress or descriptor lookup.
    explicit Node(Instance &value) : instance(value) {}
    Node(const Node &) = delete;
    Node &operator=(const Node &) = delete;
};

// Topology is built before publication. Scratch buffers and telemetry values
// are mutable render state; the routing entries are not edited after adoption.
struct Layout {
    std::vector<std::unique_ptr<Node>> nodes;
    std::vector<Edge> edges;
    std::vector<Component> components;
    std::vector<std::pair<uint32_t, Node *>> node_table;
    std::array<uint32_t, 32> bus_latency{};
    std::vector<uint32_t> distance;
    std::vector<Bus> buses;
    std::vector<Tap> taps;
    std::vector<Node *> tap_nodes;
    std::unique_ptr<std::atomic<float>[]> tap_values;
    std::unique_ptr<std::atomic<uint32_t>[]> tap_counts;

    uint64_t revision = 0;
    bool housekeeping = false;
    std::vector<EdgeState *> ramps;
    struct GainAdoption { EdgeState *state, *prior; float target; uint32_t frames = 0; };
    // prior is used only before the adoption acknowledgement. tail, if any,
    // is owned by the transition layout until the consumer fade settles.
    struct Replacement { Instance *prior; Node *successor, *tail; bool adopted = false; };
    std::vector<Replacement> replacements;
    struct DataAdoption { Instance *instance; uint32_t slot; const void *bytes; uint32_t serial; };
    std::vector<DataAdoption> data_adoption;
    std::vector<GainAdoption> gain_adoption;
    uint32_t feedback_count = 0;
    size_t setup_bytes = 0;
    std::vector<std::array<uint32_t, 4>> removed_routes;
    std::vector<std::pair<uint32_t, uint32_t>> chokes;
    struct ModAdoption { Edge *edge; EdgeState *prior; bool authored; bool reborn = false; };
    std::vector<ModAdoption> modulation_adoption;
    Node *find(uint32_t id) const noexcept {
        auto it = std::lower_bound(node_table.begin(), node_table.end(), id,
                                   [](const auto &entry, uint32_t key) { return entry.first < key; });
        return it != node_table.end() && it->first == id ? it->second : nullptr;
    }

    Edge *find_mod_edge(uint32_t from, uint32_t output, uint32_t to, uint32_t input) noexcept {
        const auto key = std::tuple{from, output, to, input, 2};
        auto edge = std::lower_bound(edges.begin(), edges.end(), key,
                                     [](const Edge &e, const auto &k) { return e.key() < k; });
        // A transition may contain a retired and a live edge with the same key.
        // Never deliver a live amount packet to the retired edge.
        for (; edge != edges.end() && edge->key() == key; ++edge)
            if (!edge->removed) return &*edge;
        return nullptr;
    }
};
} // namespace wirescape::engine2
