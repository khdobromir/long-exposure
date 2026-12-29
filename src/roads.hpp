#pragma once

#include "routing.hpp"

namespace roads {
using Id = std::size_t;
constexpr Id missing = std::numeric_limits<Id>::max();

constexpr float track_offset = 1.62f, rail_offset = .72f;

struct Point {
    Vector2 xz;
    float height;
};

struct Node {
    Point site;
    std::vector<Id> incident;
};

struct Edge {
    Id from, to;
    Class kind;
    Design design;
    std::vector<Point> line;
    float length{}, peak_grade{}, min_radius{blocked};
    float distance{}; // physical length along the profile
};

struct Graph {
    std::vector<Node> nodes;
    std::vector<Edge> edges;

    Id add(Point point);
    Id connect(Edge edge);
    Id split(Id edge, std::size_t sample);
    int components() const;
    bool connected(Id a, Id b) const;
    float length() const;
};

struct Nearby {
    Id edge{missing};
    float distance{blocked}, grade{};
};
Nearby nearest(const Graph& graph, Vector2 position);

enum Place : Id { west_gate, east_gate, lower, valley, west, east, overlook, places };
constexpr std::array names{"West gate",  "East gate", "Lower junction", "Valley",
                           "West ridge", "East spur", "Overlook"};
struct Anchor {
    Vector2 target{};
    Id node{missing};
};

struct Connection {
    const char* name;
    Failure failure{Failure::invalid};
    std::vector<Vector2> raw;
};

struct Timings {
    double anchors{}, routing{}, refinement{}, profile{}, network{}; // ms, exclusive
};

struct Network {
    Graph graph;
    std::array<Anchor, places> anchors{};
    std::vector<Connection> links;
    int loops{};
    int searches{}, routing_failures{}, geometry_failures{}, refinement_rejections{}, expanded{};
    std::size_t frontier{}, search_bytes{};
    Timings ms;
    int unresolved() const;
};

struct Settings {
    Parameters routing;
    std::array<Design, 3> classes{designs};
    float sample_spacing{0.8f};
    float profile_window{10};
    float shoulder{5};
};

Network generate(const terrain::Field& field, const terrain::Landscape& land = terrain::coast,
                 const Settings& settings = {});
} // namespace roads
