// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/challenge/graph_data.hpp"

namespace skate3::challenge {
namespace {
using Ref = assets::ChallengeDb::Ref;

std::string text_of(const assets::ChallengeDb& db, const Ref& ref, std::string_view field) {
    const auto* value = db.field(ref, field);
    return value && value->is_text() && !value->array ? value->text() : std::string();
}
Ref follow_field(const assets::ChallengeDb& db, const Ref& ref, std::uint64_t field) {
    const auto* value = db.field(ref, field);
    if (!value || value->array) return {};
    return db.follow(ref, value->raw, value->heap);
}
} // namespace

std::optional<ChallengeRecords> find_challenge(const assets::ChallengeDb& db, std::string_view id) {
    ChallengeRecords out;
    out.definition = db.find(kMainBank, "challenges", id);
    if (!out.definition) return std::nullopt;
    out.id = std::string(id);
    out.global_data = follow_field(db, out.definition, assets::attrib_hash64("GlobalData"));
    out.local_data = follow_field(db, out.definition, kFieldLocalData);
    out.graph = follow_field(db, out.definition, assets::attrib_hash64("StateGraph"));
    return out;
}

std::vector<std::string> challenge_ids(const assets::ChallengeDb& db) {
    std::vector<std::string> out;
    const auto* bank = db.vault(kMainBank);
    if (!bank) return out;
    const auto class_key = assets::attrib_hash64("challenges");
    const auto name_key = assets::attrib_hash64("Name");
    for (const auto& collection : bank->collections()) {
        if (collection.class_key != class_key) continue;
        if (const auto* name = collection.own(name_key); name && name->is_text() && !name->array) out.push_back(name->text());
    }
    return out;
}

missions::GraphDef load_graph(const assets::ChallengeDb& db, const Ref& graph, std::vector<std::string>* problems) {
    missions::GraphDef out;
    if (!graph) return out;
    const auto note = [&](std::string text) {
        if (problems) problems->push_back(std::move(text));
    };
    out.key = graph.collection->key;
    out.vault = graph.vault;
    out.name = text_of(db, graph, "Name");
    const auto* states = db.field(graph, kFieldGraphStates);
    if (!states) return out;
    for (const auto& state_ref : db.follow_all(graph, *states)) {
        if (!state_ref) {
            note(out.name + ": a state reference does not resolve");
            continue;
        }
        missions::StateDef state;
        state.key = state_ref.collection->key;
        state.name = text_of(db, state_ref, "Name");
        if (const auto* handlers = db.field(state_ref, kFieldStateHandlers)) {
            for (const auto& handler_ref : db.follow_all(state_ref, *handlers)) {
                if (!handler_ref) {
                    note(out.name + "/" + state.name + ": a handler reference does not resolve");
                    continue;
                }
                missions::HandlerDef handler;
                handler.key = handler_ref.collection->key;
                handler.message = text_of(db, handler_ref, "Name");
                if (const auto* id = db.field(handler_ref, kFieldHandlerMessageId); id && !id->array) handler.message_id = id->as_u32();
                if (const auto* chunk = db.field(handler_ref, kFieldHandlerChunk); chunk && !chunk->array) handler.chunk = assets::ChallengeDb::blob(*chunk);
                if (handler.chunk.empty()) note(out.name + "/" + state.name + "/" + handler.message + ": no Lua chunk");
                state.handlers.push_back(std::move(handler));
            }
        }
        out.states.push_back(std::move(state));
    }
    return out;
}

} // namespace skate3::challenge
