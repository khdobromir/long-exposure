#include "building_mesh.hpp"

namespace buildings {
namespace {
using parcels::Id;
constexpr Color cedar{99, 60, 42, 255}, walnut{67, 44, 37, 255}, bronze{76, 62, 54, 255},
    charcoal{49, 53, 60, 255}, zinc{159, 163, 158, 255}, milk{239, 232, 211, 255}, cement{156, 151, 140, 255},
    shade{52, 46, 48, 255}, brass{215, 164, 92, 255};
constexpr Color accents[]{{171, 48, 38, 255}, {29, 106, 108, 255}, {218, 144, 51, 255}, {50, 83, 115, 255},
                          {56, 110, 79, 255}, {123, 48, 48, 255},  {205, 91, 46, 255}};

struct Palette {
    Color frame, trim, accent;
    bool traditional, dark, shutters, rails;
    Finish emblem, storefront;
    explicit Palette(const Building& b) {
        const auto v = b.variation(40);
        traditional = b.family == Family::old_house || b.family == Family::shop ||
                      (b.family == Family::hillside && b.variation(41) < .44f);
        dark = b.variation(43) < .5f;
        frame = traditional && v < .66f ? walnut : v < .42f ? charcoal : v < .76f ? bronze : zinc;
        trim = traditional ? (dark ? walnut : cedar) : dark ? charcoal : zinc;
        accent = accents[static_cast<Id>(b.variation(44) * std::size(accents))];
        constexpr Finish emblems[]{Finish::signboard, Finish::diamond, Finish::sunrise, Finish::banner};
        emblem = emblems[static_cast<Id>(b.variation(65) * std::size(emblems))];
        // Carry the same glazing across the doors, shop bays and corner returns.
        const auto frontage = b.variation(66);
        storefront = b.family == Family::apartment || frontage < .24f ? Finish::privacy
                     : traditional && v < .66f                        ? Finish::shop_glass
                     : frontage < .64f                                ? Finish::display
                                                                      : Finish::shop_glass;
        shutters = b.variation(45) < (traditional ? .72f : .32f);
        rails = b.variation(46) < .53f;
    }
};

// The origin is at one end of a storey. U follows the perimeter and positive
// depth points outside. All four faces share the same reveal and trim rules.
struct Wall {
    const Builder& mesh;
    const Palette& style;
    Id side;
    int floor;
    Vector3 origin, along, out;
    float width, height;

    Vector3 at(float u, float y, float depth = 0) const {
        return origin + along * u + Vector3{0, y, 0} + out * depth;
    }
    float pick(unsigned channel, int bay = 0) const {
        return mesh.b.variation(100 + channel + static_cast<unsigned>(side) * 1000u +
                                static_cast<unsigned>(floor) * 5000u + static_cast<unsigned>(bay) * 32u);
    }
    void panel(float l, float r, float y, float h, float depth, Color color, Finish finish = Finish::plain,
               float panes = 1) const {
        mesh.quad(at(l, y, depth), at(l, h, depth), at(r, h, depth), at(r, y, depth), color, finish, panes);
    }

    // Attached projections have no concealed back. Freestanding rails and
    // partitions close all six sides. A drop inclines the top of a shop hood.
    void box(float l, float r, float y, float h, float depth, Color color, Finish finish = Finish::plain,
             float back = 0, float drop = 0) const {
        const auto a = at(l, y, depth), c = at(l, h, depth), d = at(r, h, depth), e = at(r, y, depth);
        const auto f = at(l, y, back), g = at(l, h + drop, back), j = at(r, h + drop, back),
                   k = at(r, y, back);
        mesh.quad(a, c, d, e, color, finish == Finish::blade ? Finish::metal : finish);
        mesh.quad(c, g, j, d, color, drop > 0 ? finish : Finish::plain);
        mesh.quad(e, k, f, a, color);
        const auto end = finish == Finish::blade ? style.emblem : Finish::plain;
        mesh.quad(f, g, c, a, color, end);
        mesh.quad(e, d, j, k, color, end);
        if (back != 0) mesh.quad(k, j, g, f, color);
    }

    void plaster(float l, float r, float y, float h) const {
        if (r - l < .0001f || h - y < .0001f) return;
        const auto& b = mesh.b;
        const bool base = floor == 0;
        const float plinth = b.business() ? .18f : .32f;
        if (base && y < plinth) {
            panel(l, r, y, std::min(h, plinth), 0, cement, Finish::concrete);
            y = plinth;
            if (h <= y) return;
        }
        auto finish = base && style.traditional                                       ? Finish::timber
                      : b.family == Family::apartment                                 ? Finish::concrete
                      : (!style.traditional && !b.business() && (base || style.dark)) ? Finish::siding
                                                                                      : Finish::wall;
        Color color = base ? b.siding : b.plaster;
        if (!style.traditional && !b.business() && base && side == 0 && style.dark) {
            color = b.variation(56) < .5f ? cedar : charcoal;
            finish = Finish::cladding;
        }
        if (b.family == Family::commercial && floor && b.variation(55) < .45f && (side == 0 || side == 2)) {
            color = style.dark ? charcoal : style.frame;
            finish = Finish::cladding;
        }
        float top = height;
        if (base && b.skirt()) top -= .34f;

        mesh.quad(at(l, y), at(l, h), at(r, h), at(r, y), color, finish, 1, origin.y - mesh.site.level + top);
    }

    // Split the solid wall around a true inset. The four returns meet the
    // backing exactly, including the threshold at the bottom of a door.
    void opening(float l, float r, float y, float h, Finish finish, Color color, float panes,
                 float depth = .105f) const {
        plaster(l, r, 0, y);
        plaster(l, r, h, height);
        const auto a = at(l, y), c = at(l, h), d = at(r, h), e = at(r, y);
        const auto f = at(l, y, -depth), g = at(l, h, -depth), j = at(r, h, -depth), k = at(r, y, -depth);
        mesh.quad(a, c, g, f, style.trim);
        mesh.quad(c, d, j, g, shade);
        mesh.quad(d, e, k, j, style.trim);
        mesh.quad(e, a, f, k, style.frame);
        panel(l, r, y, h, -depth, color, finish, panes);
    }

    void entry(float l, float r) const {
        const auto& b = mesh.b;
        const bool shop = b.business() && b.family != Family::apartment;
        const float h = shop ? 2.62f : b.business() ? 2.54f : 2.14f;
        const bool sliding = style.traditional && r - l > 1.19f;
        const bool closed = b.family == Family::shop && b.variation(52) < .24f;
        const bool modern = !style.traditional && b.variation(57) < .58f;
        opening(l, r, .055f, h,
                closed         ? Finish::shutter
                : b.business() ? style.storefront
                : sliding      ? Finish::lattice
                : modern       ? Finish::lacquer
                               : Finish::door,
                closed              ? zinc
                : b.business()      ? style.frame
                : style.traditional ? cedar
                : modern            ? charcoal
                : style.dark        ? bronze
                                    : cedar,
                sliding || b.business() ? 2.f : 1.f, .19f);
        box(l - .065f, r + .065f, 0, .074f, .108f, cement, Finish::entrance);
        for (float x : {l, r}) box(x - .04f, x + .04f, .074f, h, .075f, style.trim);
        box(l - .04f, r + .04f, h, h + .085f, .075f, style.trim);
        const float x = sliding || b.business() ? (l + r) * .5f + .09f : r - .16f;
        if (!closed)
            box(x - .017f, x + .017f, .82f, 1.34f, -.109f, modern ? zinc : brass, Finish::plain, -.19f);
        // A short split curtain hangs inside the reveal, below the shop hood.
        if (b.family == Family::shop && !closed && b.variation(90) < .64f) {
            box(l, r, h - .073f, h - .044f, -.06f, walnut, Finish::plain, -.089f);
            const float length = .32f + .16f * b.variation(91);
            for (int i = 0; i < 3; ++i) {
                const float a = l + (r - l) * static_cast<float>(i) / 3;
                panel(a + .022f, a + (r - l) / 3 - .022f, h - length, h - .056f, -.054f,
                      style.dark ? style.accent : charcoal, i == 1 ? style.emblem : Finish::plain);
            }
        }
        if (!b.business() && !sliding && b.variation(58) < .65f)
            box(l + .15f, l + .445f, .714f, .782f, -.128f, style.dark ? zinc : charcoal, Finish::metal,
                -.19f);
        if (!b.business()) {
            const float edge = width - r > l ? r + .147f : l - .147f;
            if (edge > .15f && edge < width - .15f) {
                box(edge - .055f, edge + .055f, 1.29f, 1.47f, .056f, charcoal);
                panel(edge - .022f, edge + .022f, 1.32f, 1.36f, .063f, milk);
                box(edge - .066f, edge + .066f, 1.86f, 2.073f, .09f, milk, Finish::metal);
            }
        }
    }

    void window(float l, float r, int bay, bool utility, bool balcony = false) const {
        const auto& b = mesh.b;
        const bool office = b.family == Family::commercial;
        const bool narrow = utility || r - l < .94f;
        const bool slit = narrow && !style.traditional && pick(1, bay) > .46f;
        const float y = balcony             ? .095f
                        : slit              ? .64f
                        : narrow            ? 1.43f
                        : office            ? .54f
                        : style.traditional ? .86f
                                            : .73f;
        const float h = balcony             ? 2.19f
                        : slit              ? 2.23f
                        : narrow            ? 2.01f
                        : office            ? 2.27f
                        : style.traditional ? 2.02f
                                            : 2.14f;
        const float panes = std::max(1.f, std::round((r - l) / (.76f + .19f * b.variation(49))));
        const float room = pick(2, bay);
        const auto finish = balcony       ? Finish::balcony_door
                            : narrow      ? Finish::frosted
                            : office      ? (room < .44f ? Finish::blinds : Finish::glass)
                            : room < .28f ? Finish::curtain
                            : room < .48f ? Finish::privacy
                            : room < .62f ? Finish::blinds
                                          : Finish::glass;
        opening(l, r, y, h, finish, style.frame, panes);
        if (!balcony && !narrow && (style.traditional || b.variation(59) < .38f)) {
            for (float edge : {l, r}) box(edge - .025f, edge + .025f, y, h, .033f, style.frame);
        }
        if (!balcony) box(l - .047f, r + .047f, y - .056f, y, .089f, style.trim, Finish::metal);
        const bool shutter = !balcony && !narrow && style.shutters && !office;
        if (shutter || style.traditional) {
            box(l - .052f, r + .052f, h, h + (shutter ? .146f : .068f), .096f, style.trim, Finish::metal);
            if (shutter && pick(3, bay) < .36f) {
                const float end = pick(4, bay) < .54f ? y : h - (h - y) * .44f;
                box(l, r, end, h, .042f, style.dark ? bronze : cement, Finish::shutter);
            }
        }
        if (style.traditional && !shutter && !balcony && !narrow && pick(5, bay) < .56f) {
            const bool guard = floor > 0;
            const float top = guard ? y + .47f : h;
            for (float x = l + .07f; x < r - .04f; x += .145f)
                box(x - .016f, x + .016f, y, top, .048f, style.trim, Finish::plain, .018f);
            if (guard) box(l - .02f, r + .02f, top, top + .051f, .07f, style.trim);
        }
    }

    void bays(float left, float right, bool tight, bool store = false, bool closed = false) const {
        const auto& b = mesh.b;
        const float span = right - left;
        if (span < (store ? .77f : .81f)) {
            plaster(left, right, 0, height);
            return;
        }
        const bool office = b.family == Family::commercial;
        const bool apartment = b.family == Family::apartment;
        const float pitch = store       ? 3.8f
                            : tight     ? 4.1f
                            : office    ? 2.03f + 1.57f * b.variation(59)
                            : apartment ? 3.15f
                                        : 2.51f + b.variation(48) * 1.12f;
        const int count = std::max(1, static_cast<int>(std::round(span / pitch)));
        const float step = span / static_cast<float>(count);
        for (int i = 0; i < count; ++i) {
            const auto start = left + static_cast<float>(i) * step, end = start + step;
            const bool service = side != 0 && out.z > -.58f && mesh.site.secondary == roads::missing;
            const bool utility =
                !store &&
                (tight || (!office && !apartment && step > 1.4f && pick(6, i) < (service ? .29f : .07f)) ||
                 (apartment && side != 0 && i == 0 && count > 1));
            const float scale = store               ? .92f
                                : utility           ? .36f
                                : office            ? .89f
                                : style.traditional ? .76f
                                                    : .56f + .21f * b.variation(50);
            const float w = std::min({step - (store ? .41f : .32f), std::max(.39f, step * scale),
                                      utility ? (style.traditional ? 1.13f : .76f)
                                      : store ? 4.2f
                                              : 3.2f});
            const float drift =
                office || store || apartment ? 0 : (step - w - .32f) * (pick(7, i) - .5f) * .8f;
            const float l = (start + end - w) * .5f + drift, r = l + w;
            plaster(start, l, 0, height);
            plaster(r, end, 0, height);
            if (store)
                opening(l, r, .22f, 2.62f, closed ? Finish::shutter : style.storefront,
                        closed ? zinc : style.frame, std::max(1.f, std::round(w / 1.1f)), .15f);
            else
                window(l, r, i, utility);
            if (style.traditional && i > 0) box(start - .044f, start + .044f, 0, height, .034f, style.trim);
            if (floor == 0 && side != 0 && i == 0 && !store && !office && step > 1.6f && pick(8) < .43f) {
                const float x = start + step * .5f;
                box(x - .384f, x + .384f, .071f, .559f, .109f, milk, Finish::condenser);
                for (float foot : {x - .29f, x + .29f})
                    box(foot - .037f, foot + .037f, 0, .071f, .102f, zinc);
            }
        }
    }

    void railing(float l, float r, float depth, float y, bool solid) const {
        const float h = y + 1.06f;
        const auto color = solid ? mesh.b.plaster : style.frame;
        const float toe = solid ? h - .15f : y + .105f;
        box(l, r, y, toe, depth, color, solid ? Finish::siding : Finish::plain, depth - .095f);
        box(l, r, h - .05f, h, depth + .008f, style.frame, Finish::metal, depth - .09f);
        const int n = std::max(2, static_cast<int>(std::ceil((r - l) / (solid ? 1.28f : .153f))));
        for (int i = 0; i <= n; ++i) {
            const float x = std::lerp(l + .024f, r - .024f, static_cast<float>(i) / static_cast<float>(n));
            box(x - .016f, x + .016f, toe, h - .05f, depth - .027f, style.frame, Finish::plain,
                depth - .061f);
        }
        for (float x : {l, r - .078f}) {
            box(x, x + .078f, y, toe, depth - .095f, color);
            box(x, x + .078f, h - .05f, h, depth - .09f, style.frame);
            if (!solid)
                for (float d = .08f; d < depth - .124f; d += .143f)
                    box(x + .023f, x + .055f, toe, h - .05f, d, style.frame, Finish::plain, d - .032f);
        }
    }

    void balconies() const {
        const auto& b = mesh.b;
        if (b.family == Family::apartment) {
            const int count = std::max(2, static_cast<int>(std::round(width / 3.35f)));
            const float step = width / static_cast<float>(count);
            for (int i = 0; i < count; ++i) {
                float start = static_cast<float>(i) * step, end = start + step;
                const float margin = std::max(.23f, step * .138f);
                plaster(start, start + margin, 0, height);
                window(start + margin, end - margin, i, false, true);
                plaster(end - margin, end, 0, height);
                if (i > 0) box(start - .045f, start + .045f, .01f, height - .16f, .69f, cement);
            }
            railing(.022f, width - .022f, .85f, 0, !style.rails);
        } else {
            const auto q = b.balcony;
            const float l = q.left - b.upper.left, r = l + q.width();
            bays(0, l, false);
            bays(r, width, false);
            plaster(l, l + .21f, 0, height);
            window(l + .21f, r - .21f, 0, false, true);
            plaster(r - .21f, r, 0, height);
            box(l, r, b.base.front < b.upper.front ? 0.f : -.14f, .055f, q.depth(), style.trim);
            railing(l + .024f, r - .024f, q.depth() - .013f, .055f, !style.rails);
        }
    }

    void storefront() const {
        const auto& b = mesh.b;
        const bool hood = b.canopy.width() > 0;
        const float y = hood ? b.lintel() : 2.82f;
        if (b.awning()) {
            // Fixed to the underside of the canopy or the existing lower eave.
            const float depth = hood ? b.canopy.depth() : b.skirt() ? b.eave : .1f;
            const float top = hood ? y : b.skirt() ? height - .34f : y;
            const float bottom = std::max(2.42f, top - .43f);
            box(b.blade() ? .324f : .12f, width - .12f, bottom, bottom + .14f, depth - .012f, style.accent,
                style.dark ? Finish::canvas : Finish::plain, 0, top - bottom - .14f);
        }
        if (b.blade()) {
            const float x = b.canopy.left - b.base.left + .09f;
            const float d = b.canopy.depth();
            for (float mount : {.225f, d - .067f}) {
                const float rise = b.roof == Roof::flat ? 0.f : .16f * (1 - (mount - .048f) / d);
                box(x - .024f, x + .024f, 2.733f, y + rise, mount, charcoal, Finish::plain, mount - .048f);
            }
            box(x - .072f, x + .072f, 2.12f, 2.733f, d - .018f, style.accent, Finish::blade, .14f);
        }
        const float low = hood ? y + (b.roof == Roof::flat ? .17f : .31f) : 2.78f;
        const float high = height - (b.skirt() ? .38f : .07f);
        if (high - low > .22f && !(b.skirt() && b.awning())) {
            const float margin = style.dark ? .13f : width * .135f;
            box(margin, width - margin, low, high, .095f, style.accent, style.emblem);
        }
        for (float x : {.073f, width - .19f}) box(x, x + .117f, .005f, 2.77f, .083f, style.trim);
    }

    void compose() const {
        const auto& b = mesh.b;
        const bool apartment = b.family == Family::apartment;
        const bool shop = b.business() && !apartment;
        const bool front = side == 0;
        if (front && !floor) {
            const float x = mesh.site.gate.x - b.base.left;
            const float half = std::min({x - .19f, width - x - .19f,
                                         b.business()        ? .883f
                                         : style.traditional ? .742f
                                                             : .542f});
            const bool closed = b.family == Family::shop && b.variation(52) < .24f;
            const float margin = shop ? .176f : .19f;
            entry(x - half, x + half);
            const bool blank = !b.business() && width < 4.8f && b.variation(60) < .51f;
            if (blank && style.dark)
                plaster(0, x - half, 0, height);
            else {
                bays(0, x - half - margin, false, shop, closed);
                plaster(x - half - margin, x - half, 0, height);
            }
            if (blank && !style.dark)
                plaster(x + half, width, 0, height);
            else {
                plaster(x + half, x + half + margin, 0, height);
                bays(x + half + margin, width, false, shop, closed);
            }
            if (shop)
                storefront();
            else if (apartment) {
                box(.12f, width - .12f, 2.68f, 2.81f, .103f, style.frame);
                box(.12f, width - .12f, 2.92f, height - .08f, .066f, style.accent, Finish::metal);
            }
        } else if (front && floor && (apartment || (floor == 1 && b.balcony.width() > 0))) {
            balconies();
        } else {
            const bool tight = !front && b.sheltered[side] && floor < 2;
            const bool secondary =
                shop && floor == 0 && !tight && (mesh.site.secondary != roads::missing || out.z < -.78f);
            bays(0, width, tight, secondary);
        }
        if ((side == 1 && !b.flush_corner[1] && b.variation(61) < .66f) ||
            (side == 3 && !b.flush_corner[0] && b.variation(62) < .5f)) {
            const float x = side == 1 ? width - .08f : .08f;
            box(x - .038f, x + .038f, floor ? 0.f : .072f, height, .103f, style.traditional ? bronze : zinc,
                Finish::drain);
        }
        if (floor && !front && b.family == Family::commercial && width > 5 && style.dark) {
            for (float x : {.025f, width - .146f}) box(x, x + .121f, 0, height, .063f, style.trim);
        }
        if (style.traditional && !(front && shop && floor == 0)) {
            for (float x : {.01f, width - .103f}) box(x, x + .093f, .006f, height - .006f, .038f, style.trim);
            box(0, width, height - .138f, height, .052f, style.trim);
        }
    }
};

Wall elevation(const Builder& mesh, const Palette& style, Rect q, Id side, int floor, float y, float h) {
    const auto corners = q.corners(mesh.site);
    const auto p = corners[side], delta = corners[(side + 1) % 4] - p;
    const auto u = Vector2Normalize(delta);
    return {mesh,
            style,
            side,
            floor,
            {p.x, mesh.site.level + y, p.y},
            {u.x, 0, u.y},
            {u.y, 0, -u.x},
            Vector2Length(delta),
            h};
}
} // namespace

void facades(const Builder& mesh) {
    const auto& b = mesh.b;
    const Palette style(b);
    for (int floor = 0; floor < b.floors; ++floor) {
        auto q = floor ? b.upper : b.base;
        float y = floor ? b.first + static_cast<float>(floor - 1) * b.floor : 0;
        float height = floor ? b.floor : b.first;
        if (floor && (b.family == Family::commercial || b.family == Family::apartment)) {
            const float slab = b.slab();
            y += slab;
            height -= slab;
            q.front += b.recess();
        }
        for (Id side = 0; side < 4; ++side) elevation(mesh, style, q, side, floor, y, height).compose();
    }
    if (b.roof == Roof::flat) {
        if (b.access.width() > 0) {
            const auto access = elevation(mesh, style, b.access, 0, 0, b.deck(), 2.28f);
            access.box(.54f, 1.58f, .012f, 2.12f, .064f, style.trim, Finish::door);
        }
        if (b.business() || b.variation(53) < .56f) {
            const auto roof = elevation(mesh, style, b.upper, 0, 0, b.deck(), b.rise);
            const float h = std::min(.585f, b.rise - .03f);
            roof.box(.32f, b.access.width() > 0 ? 1.04f : 1.35f, 0, h, -.38f, zinc, Finish::condenser, -.95f);
        }
    }
}
} // namespace buildings
