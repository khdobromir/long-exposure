#pragma once

struct View;
struct Lighting;
namespace terrain { class Field; }
namespace climate { class System; }

namespace weather {
// Draw inside the scene's existing BeginMode3D/EndMode3D pair, after opaque
// geometry. Uses geometric depth testing, leaves depth-write/culling restored,
// owns no GPU handles and does not advance weather time.
void draw_precipitation(const View& view, const terrain::Field& field,
                        const climate::System& climate, const Lighting& lighting);
} // namespace weather
