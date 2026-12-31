#pragma once
#include <raylib.h>

struct View;
struct Lighting;
namespace terrain { class Field; }
namespace climate { class System; }

namespace weather {
float surface_height(const terrain::Field& field, Vector2 xz);
// Draw inside the scene's existing BeginMode3D/EndMode3D pair, after opaque
// geometry. Uses geometric depth testing, leaves depth-write/culling restored,
// owns no GPU handles and does not advance weather time.
void draw_precipitation(const View& view, const terrain::Field& field,
                        const climate::System& climate, const Lighting& lighting, bool linear = false);
} // namespace weather
