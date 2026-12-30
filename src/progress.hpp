#pragma once

#include "journal.hpp"
#include "transformation.hpp"

#include <map>
#include <optional>

// Only the current district and districts with unfinished writes stay resident.
// Never replace a dirty district when the bounded set fills.
class Progress {
public:
    Progress() = default;
    Progress(const Progress&) = delete;
    Progress& operator=(const Progress&) = delete;
    bool can_switch(terrain::Seed seed);
    void select(terrain::Seed seed);
    void open_notes(std::span<const journal::Spot> spots);
    bool visit(Vector3 eye, bool aerial);
    void hold_photo();
    void finish_photo(std::optional<Vector3> eye);
    bool open_changes(const terrain::Field& field, std::optional<double> seek);
    void tick(float seconds);
    [[nodiscard]] bool flush();
    [[nodiscard]] bool unsaved() const { return failed_; }
    const journal::Notebook* notes() const;
    transformation::System& changes() { return current_->changes; }
    bool has_changes() const { return current_ && current_->initialized; }

private:
    struct District {
        std::optional<journal::Notebook> notes;
        transformation::System changes;
        bool initialized{}, persist{}, dirty_notes{}, dirty_changes{};
    };
    std::map<terrain::Seed,District> districts_;
    District* current_{};
    District* exporting_{};
    terrain::Seed seed_{};
    float retry_{}, elapsed_{};
    bool failed_{};

    void write_pending();
};
