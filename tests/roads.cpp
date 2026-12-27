#include "roads.hpp"
#include "road_geometry.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace roads;

void check(bool pass, const char* message) {
    if (!pass) {
        std::puts(message);
        std::exit(1);
    }
}

void splitting() {
    Graph graph;
    const Point a{{0, 0}, 0}, b{{30, 0}, 2}, c{{60, 0}, 5};
    graph.add(a);
    graph.add(c);
    check(graph.components() == 2 && !graph.connected(0, 1), "Disconnected nodes");
    graph.connect({0, 1, Class::collector, designs[1], {a, b, c}});
    const auto middle = graph.split(0, 1);
    check(graph.length() == 60 && graph.components() == 1 && graph.connected(0, 1) &&
              graph.nodes[middle].incident.size() == 2 && graph.nodes[1].incident == std::vector<Id>{1} &&
              graph.edges[0].peak_grade < 0.07f && graph.edges[1].peak_grade == 0.1f,
          "Split lost connectivity or statistics");
    check(nearest(graph, {42, 2}).edge == 1 && nearest(graph, {42, 2}).distance == 2, "Nearest road query");
}

void topology(const Network& n, const terrain::Field& field) {
    const auto& g = n.graph;
    check(n.unresolved() == 0 && g.components() == 1 && n.loops >= 1 &&
              g.edges.size() + 1 == g.nodes.size() + static_cast<Id>(n.loops),
          "Missing destination or loop");
    for (auto anchor : n.anchors)
        check(g.connected(n.anchors[west_gate].node, anchor.node), "Unreachable anchor");
    std::size_t incidence = 0;
    for (Id i = 0; i < g.nodes.size(); ++i) {
        const auto& node = g.nodes[i];
        incidence += node.incident.size();
        for (Id id : node.incident) {
            check(id < g.edges.size() && std::ranges::count(node.incident, id) == 1, "Bad incident edge");
            const auto& e = g.edges[id];
            check(e.from == i || e.to == i, "Detached edge");
            const auto p = e.from == i ? e.line.front() : e.line.back();
            check(p.xz == node.site.xz && p.height == node.site.height, "Junction discontinuity");
        }
    }
    check(incidence == 2 * g.edges.size(), "Missing incidence");
    const auto terrace = terrain::coast.terraces.front();
    const Disc protected_area[]{{terrace.center, terrace.radius + 5}};
    for (Id i = 0; i < g.edges.size(); ++i) {
        const auto& e = g.edges[i];
        check(e.from != e.to && e.from < g.nodes.size() && e.to < g.nodes.size() && e.length >= 20 &&
                  e.design.width > 0 && e.peak_grade <= e.design.limit && e.min_radius >= e.design.radius,
              "Invalid edge geometry");
        const Request r{{e.line.front().xz},  {e.line.back().xz}, e.design, protected_area, {},
                        e.kind == Class::tram};
        check(valid_path(e.line, field, r, {}), "Unsafe smoothed road");
        for (Id j = 0; j < i; ++j) {
            const auto& other = g.edges[j];
            check(!((e.from == other.from && e.to == other.to) || (e.to == other.from && e.from == other.to)),
                  "Duplicate street");
        }
    }
}

void repeatability(const Network& a, const Network& b) {
    check(a.graph.edges.size() == b.graph.edges.size() && a.graph.nodes.size() == b.graph.nodes.size(),
          "Seed changed graph size");
    for (Id i = 0; i < a.graph.edges.size(); ++i) {
        const auto& e = a.graph.edges[i];
        const auto& f = b.graph.edges[i];
        check(e.from == f.from && e.to == f.to && e.kind == f.kind && e.line.size() == f.line.size(),
              "Seed changed topology");
        for (Id j = 0; j < e.line.size(); ++j)
            check(e.line[j].xz == f.line[j].xz && e.line[j].height == f.line[j].height, "Seed changed road");
    }
}
} // namespace

int main() {
    splitting();
    const auto field = terrain::generate(42);
    const auto a = roads::generate(field);
    topology(a, field);
    repeatability(a, roads::generate(field));
    // Two consecutive near-limit turns at the valley exit need accurate fillet sampling.
    const auto tight = terrain::generate(61);
    topology(roads::generate(tight), tight);
    const auto detour = terrain::generate(305);
    const auto network = roads::generate(detour);
    const auto ridge = network.anchors[west];
    check(network.unresolved() == 0 && network.graph.connected(ridge.node, network.anchors[overlook].node) &&
              Vector2Distance(network.graph.nodes.at(ridge.node).site.xz, ridge.target) <
                  .4f * terrain::coast.curves.front().width,
          "Western frontage outside the destination region");
    Settings constrained;
    constrained.routing.budget = 1;
    const auto failed = roads::generate(field, terrain::coast, constrained);
    check(failed.unresolved() == places && failed.graph.nodes.empty() &&
              failed.links.front().failure == Failure::budget,
          "Fabricated failed connection");
}
