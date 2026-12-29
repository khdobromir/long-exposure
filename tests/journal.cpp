#include "journal.hpp"

#include <array>
#include <cstdio>
#include <fstream>

int main() {
    using namespace journal;
    const std::array spots{Spot{Place::lookout, "Lookout", "", {0, 0, 0}, 10},
                           Spot{Place::tram, "Tram", "", {50, 0, 50}, 8}};
    Notebook notebook;
    notebook.reset(42, spots);
    if (notebook.visit({0, 30, 0}, true) || notebook.visit({0, 30, 0}, false) ||
        notebook.photograph({0, 1.65f, 0}) || notebook.visited() != 0) return 1;
    if (!notebook.visit({0, 1.65f, 0}, false) || notebook.visit({0, 1.65f, 0}, false) ||
        !notebook.photograph({2, 20, 1}) || notebook.photograph({2, 20, 1}) ||
        notebook.visited() != 1 || notebook.photographed() != 1) return 2;
    const auto file = std::filesystem::current_path() / "journal-test.tmp";
    if (!notebook.save(file)) return 3;
    Notebook restored;
    restored.reset(42, spots);
    if (!restored.load(file) || restored.visited() != 1 || restored.photographed() != 1 ||
        !restored.visit({50, 1.65f, 50}, false) || restored.visited() != 2) return 4;
    Notebook another;
    another.reset(43, spots);
    if (another.load(file) || another.visited()) return 5;
    {
        std::ofstream out(file);
        out << "LE-JOURNAL-1 42 0 2\n"; // a photo without the corresponding discovered spot
    }
    if (restored.load(file) || restored.visited() != 2 || restored.save(file)) return 6;
    std::filesystem::remove(file);
    std::puts("Journal visitation, photograph and persistence invariants passed");
}
