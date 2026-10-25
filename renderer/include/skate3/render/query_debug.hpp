#pragma once
#include "skate3/render/gizmos.hpp"
#include "skate3/world_query.hpp"
#include <filesystem>
#include <string>

namespace skate3::render {
// Read-only replay of the existing 24-word SK3WQR01 test corpus. It does not
// create world dispatch, retention, a wheel query, or any mutable simulation.
struct QueryDebugCase {
    std::array<std::uint32_t,24> words{};
    std::uint32_t index{},count{};
};
struct QueryPolicyView {
    research::GpTriangle triangle;
    std::uint32_t limit{};
    research::PairQueryRecord record;
    research::PairQueryResult result;
    research::VectorWords refinement_forward{},refinement_reverse{},refinement_chosen{};
};
struct QueryDebugView {
    QueryDebugCase input;
    QueryPolicyView candidate,rust;
};
QueryDebugCase read_query_debug_case(const std::filesystem::path&,std::uint32_t index);
QueryDebugView evaluate_query_debug_case(const QueryDebugCase&);
std::string describe_query_debug(const QueryDebugView&);
// Diagnostic one-factor backend substitutions. Never used for displayed
// default-policy results or to change native acceptance rules.
std::string diagnose_query_debug_arithmetic(const QueryDebugCase&);
Vec3 query_debug_focus(const QueryDebugView&);
float query_debug_span(const QueryDebugView&);
// Presentation-only lengths/colours. Never change/reproject the query values.
void append_query_debug_lines(std::vector<LineVertex>&,const QueryDebugView&,
                              bool candidate=true,bool rust=true);
}
