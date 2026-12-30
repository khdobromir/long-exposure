#include "progress.hpp"

#include <algorithm>

namespace {
std::filesystem::path architecture_file(terrain::Seed seed) {
    auto root = journal::data_directory();
    if (root.empty()) return {};
    return root / "architecture" / (std::to_string(seed) + ".txt");
}
}

bool Progress::can_switch(terrain::Seed seed) {
    constexpr std::size_t capacity = 8;
    static_cast<void>(flush());
    return districts_.contains(seed) || districts_.size() < capacity ||
           (current_ && current_ != exporting_ && !current_->dirty_notes && !current_->dirty_changes);
}

void Progress::select(terrain::Seed seed) {
    if (current_ && current_ != exporting_ && seed_ != seed && !current_->dirty_notes && !current_->dirty_changes)
        districts_.erase(seed_);
    seed_ = seed;
    current_ = &districts_[seed];
    elapsed_ = 0;
}

const journal::Notebook* Progress::notes() const {
    return current_ && current_->notes ? &*current_->notes : nullptr;
}

void Progress::open_notes(std::span<const journal::Spot> spots) {
    if (notes()) return;
    auto& book = current_->notes.emplace();
    book.reset(seed_, spots);
    static_cast<void>(book.load(journal::journal_file(seed_)));
}

bool Progress::visit(Vector3 eye, bool aerial) {
    if (!notes() || !current_->notes->visit(eye, aerial)) return false;
    current_->dirty_notes = true;
    write_pending();
    return true;
}

void Progress::hold_photo() {
    // Map nodes stay stable across seed changes, including while storage is offline.
    if (notes()) exporting_ = current_;
}

void Progress::finish_photo(std::optional<Vector3> eye) {
    if (!exporting_) return;
    if (eye && exporting_->notes->photograph(*eye)) exporting_->dirty_notes = true;
    exporting_ = nullptr;
    write_pending();
}

bool Progress::open_changes(const terrain::Field& field, std::optional<double> seek) {
    if (has_changes()) return true;
    if (!changes().sync(field, seed_)) return false;
    current_->initialized = true;
    current_->persist = !seek;
    if (seek) changes().set_elapsed(*seek);
    else {
        const auto path = architecture_file(seed_);
        std::error_code ec;
        if (!path.empty() && std::filesystem::exists(path,ec) && !changes().load(path))
            TraceLog(LOG_WARNING, "Ignoring incompatible architecture snapshot");
    }
    return true;
}

void Progress::write_pending() {
    failed_ = false;
    for (auto& [seed,district] : districts_) {
        if (district.dirty_notes)
            district.dirty_notes = !district.notes->save(journal::journal_file(seed));
        if (district.dirty_changes)
            district.dirty_changes = !district.changes.save(architecture_file(seed));
        failed_ |= district.dirty_notes || district.dirty_changes;
    }
    std::erase_if(districts_, [this](const auto& entry) {
        const auto& d = entry.second;
        return entry.first != seed_ && &d != exporting_ && !d.dirty_notes && !d.dirty_changes;
    });
    retry_ = 3.f;
}

bool Progress::flush() {
    if (current_ && current_->persist) current_->dirty_changes = true;
    write_pending();
    elapsed_ = 0;
    return !failed_;
}

void Progress::tick(float seconds) {
    if (current_ && current_->persist) elapsed_ += seconds;
    if (failed_) retry_ -= seconds;
    if (elapsed_ >= 30 && current_ && current_->persist) static_cast<void>(flush());
    else if (failed_ && retry_ <= 0) write_pending();
}
