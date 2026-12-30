#include "progress.hpp"
#include "road_surface.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>

namespace {
void require(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
}

int main() {
    namespace fs = std::filesystem;
    const auto root = fs::current_path() / "validation" /
        ("progress-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
#ifdef _WIN32
    _putenv_s("LOCALAPPDATA", root.string().c_str());
#else
    setenv("XDG_DATA_HOME", root.c_str(), 1);
#endif
    require(journal::data_directory().parent_path() == root, "Isolated profile");
    const auto file = journal::journal_file(42);
    const auto ages = journal::data_directory() / "architecture" / "42.txt";
    const auto raw = terrain::generate(42);
    const auto network = roads::generate(raw);
    const auto district = streets::grow(raw,network.graph,42);
    auto field = roads::integrate(raw,district.graph,terrain::coast,{},district.stairs).field;
    field.develop(parcels::develop(field,district,42));
    field.build(district,42);
    const std::array spots{journal::Spot{journal::Place::lookout,"Lookout","",{},10}};
    const Vector3 eye{0,1.65f,0};
    Progress progress;
    const auto select = [&](unsigned seed) {
        require(progress.can_switch(seed), "Switch with writes blocked");
        progress.select(seed);
        progress.open_notes(spots);
    };
    select(42);
    require(progress.visit(eye,false), "Visit recorded");
    require(progress.open_changes(field,{}), "Open generated ages");
    progress.changes().set_elapsed(12);
    require(progress.flush(), "Initial files");
    fs::create_directory(file.string()+".tmp");
    fs::create_directory(ages.string()+".tmp");
    progress.changes().set_elapsed(88);
    progress.hold_photo();
    progress.finish_photo(eye);
    require(!progress.flush() && progress.unsaved(), "Failed writes retained");
    select(43);
    require(progress.visit(eye,false), "Independent seed");
    select(44);
    select(42);
    require(!progress.visit(eye,false) && progress.notes()->photographed()==1, "No repeated discovery");
    require(progress.open_changes(field,{}) && progress.changes().features().front().elapsed==88,
            "Unsaved architecture preserved");
    journal::Notebook disk;
    disk.reset(42,spots);
    require(disk.load(file) && !disk.photographed(), "Prior journal intact");
    transformation::System previous;
    require(previous.sync(field,42) && previous.load(ages) && previous.features().front().elapsed==12,
            "Prior age intact");
    select(43);
    fs::remove(file.string()+".tmp");
    fs::remove(ages.string()+".tmp");
    for (int i=0; i<40; ++i) progress.tick(.1f);
    require(!progress.unsaved(), "Retry inactive seed");
    select(42);
    require(progress.notes()->photographed()==1 && progress.flush(), "Return after recovery");
    Progress restart;
    restart.select(42);
    restart.open_notes(spots);
    require(restart.notes()->photographed()==1 && restart.open_changes(field,{}) &&
            restart.changes().features().front().elapsed==88, "Restart agrees with memory");
    select(50);
    require(progress.visit(eye,false), "Visit before async export");
    progress.hold_photo();
    select(51);
    require(progress.visit(eye,false), "Visit another seed before export completes");
    progress.finish_photo(eye);
    require(!progress.notes()->photographed(), "Never mark the new seed");
    select(50);
    require(progress.notes()->photographed()==1, "Late export updates its original seed");
    for (unsigned seed = 60; seed < 68; ++seed) {
        select(seed);
        fs::create_directory(journal::journal_file(seed).string()+".tmp");
        require(progress.visit(eye,false), "New unsaved seed");
    }
    require(!progress.can_switch(68), "Full set refuses eviction");
    select(60);
    require(!progress.visit(eye,false), "Full set still permits returning");
    for (unsigned seed = 60; seed < 68; ++seed)
        fs::remove(journal::journal_file(seed).string()+".tmp");
    require(progress.flush() && progress.can_switch(68), "Capacity recovered");
    fs::remove_all(root);
}
