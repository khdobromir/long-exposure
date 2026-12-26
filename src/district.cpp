#include "district.hpp"

#include <raymath.h>

#include <utility>

namespace district {
namespace {
constexpr Color asphalt{103, 118, 132, 255}, paving{169, 179, 181, 255}, verge{142, 158, 153, 255};
constexpr Color concrete{162, 169, 170, 255}, trim{224, 221, 207, 255}, steel{82, 100, 115, 255};
constexpr Color slate{96, 118, 139, 255}, tile{153, 114, 103, 255}, wire{45, 56, 71, 255};
constexpr Color chalk{224, 224, 216, 255}, sand{218, 200, 176, 255}, mist{181, 200, 208, 255};
constexpr Color blue{129, 158, 177, 255}, ochre{219, 155, 90, 255}, glass{89, 119, 139, 255};

// Faces wind counterclockwise as seen from outside. Repeat c as d to mark a triangle.
struct Site : District {
    void slab(float x0, float x1, float z0, float z1, Color color, float offset = 0) {
        const float y0 = height(z0) + offset, y1 = height(z1) + offset;
        faces.push_back({{x0, y0, z0}, {x0, y1, z1}, {x1, y1, z1}, {x1, y0, z0}, color});
    }

    void box(float x, float base, float z, float width, float rise, float depth, Color color,
             bool solid = true) {
        const Vector3 lo{x - width / 2, base, z - depth / 2}, hi{x + width / 2, base + rise, z + depth / 2};
        if (solid && lo.x < limit && hi.x > -limit && lo.z < limit && hi.z > -limit)
            solids.push_back({lo, hi});
        const Vector3 a = lo, b{lo.x, base, hi.z}, c{hi.x, base, hi.z}, d{hi.x, base, lo.z}, up{0, rise, 0};
        faces.push_back({a, d, c, b, color});
        faces.push_back({a + up, b + up, c + up, d + up, color});
        faces.push_back({a, b, b + up, a + up, color});
        faces.push_back({b, c, c + up, b + up, color});
        faces.push_back({c, d, d + up, c + up, color});
        faces.push_back({d, a, a + up, d + up, color});
    }

    void roof(float x, float y, float z, float width, float depth, Color color) {
        // Ridge runs east-west. The slab and its conservative collision volume include the eaves.
        box(x, y, z, width, 0.18f, depth, color);
        y += 0.18f;
        const Vector3 a{x - width / 2, y, z - depth / 2}, b{a.x, y, z + depth / 2}, ridge{a.x, y + 1.25f, z},
            span{width, 0, 0};
        solids.push_back({a, {a.x + width, ridge.y, b.z}});
        faces.push_back({a, ridge, ridge + span, a + span, color});
        faces.push_back({ridge, b, b + span, ridge + span, color});
        faces.push_back({a, b, ridge, ridge, trim});
        faces.push_back({b + span, a + span, ridge + span, ridge + span, trim});
    }

    void cable(Vector3 start, Vector3 end, float sag) {
        const Vector3 side = start.x == end.x ? Vector3{0.022f, 0, 0} : Vector3{0, 0, 0.022f};
        constexpr Vector3 up{0, 0.022f, 0};
        auto a = start;
        for (int i = 1; i <= 6; ++i) {
            const float t = static_cast<float>(i) / 6;
            auto b = Vector3Lerp(start, end, t);
            b.y -= 4 * sag * t * (1 - t);
            // Crossed ribbons keep the silhouette visible from the street and above.
            for (auto v : {side, up}) {
                faces.push_back({a - v, b - v, b + v, a + v, wire});
                faces.push_back({a + v, b + v, b - v, a - v, wire});
            }
            a = b;
        }
    }
};

void streets(Site& s) {
    // Partition the ground instead of layering coplanar roads over a base plane.
    s.slab(-650, 650, -650, -90, verge);
    s.slab(-650, 650, 90, 650, verge);
    // Continue the alley through the gap beside the shops.
    s.slab(13.7f, 15.9f, -33, -17, paving, 0.012f);
    for (auto [north, south] : {std::pair{-90, -72},
                                {-72, -66},
                                {-66, -51},
                                {-51, -48},
                                {-48, -36},
                                {-36, -33},
                                {-33, -17},
                                {-17, -12},
                                {36, 44},
                                {80, 90}}) {
        const bool sidewalk = north == -51 || north == -36;
        const bool block = north == -90 || north == -66 || north == -33;
        s.slab(-650, 650, static_cast<float>(north), static_cast<float>(south),
               sidewalk ? paving
               : block  ? verge
                        : asphalt);
    }
    for (auto band : {1u, 3u}) {
        const float z0 = profile[band].z, z1 = profile[band + 1].z;
        const float west = band == 1 ? -39 : -30, east = band == 1 ? 32 : 40;
        float left = -650;
        for (float x : {-72.0f, west, 0.0f, east, 72.0f}) {
            if (x == east) {
                s.slab(left, 13.7f, z0, z1, verge);
                s.slab(13.7f, 15.9f, z0, z1, paving);
                left = 15.9f;
            }
            s.slab(left, x - 2.7f, z0, z1, verge);
            s.slab(x - 2.7f, x - 2.2f, z0, z1, paving);
            s.slab(x - 2.2f, x + 2.2f, z0, z1, asphalt);
            s.slab(x + 2.2f, x + 2.7f, z0, z1, paving);
            left = x + 2.7f;
        }
        s.slab(left, 650, z0, z1, verge);
        // Painted edge lines and drainage channel on the central descent.
        for (float x : {-2.1f, 2.0f})
            s.slab(x, x + 0.10f, z0, z1, trim, 0.018f);
        s.slab(-2.51f, -2.39f, z0, z1, steel, 0.016f);
    }
}

// Each plot has a level plinth reaching down through the grade, a short garden wall,
// an upper balcony and an entrance canopy facing the street.
void house(Site& s, float x, float z, float width, float depth, int facing, Color facade, Color cap,
           bool flat = false) {
    const float base = height(z + depth / 2 + 0.45f) + 0.12f;
    const float foot = height(z - depth / 2 - 0.6f) - 0.12f;
    const float side = static_cast<float>(facing);
    const float front = x + side * width / 2;
    s.box(x, foot, z, width + 1, base - foot, depth + 1, concrete);
    s.box(front + side * 0.49f, base, z - 1, 0.18f, 0.84f, depth - 1.6f, paving);
    s.box(x, base, z, width, 5.75f, depth, facade);
    s.box(front + side * 0.43f, base + 2.84f, z - 1, 0.88f, 0.19f, 3.8f, steel);
    s.box(front + side * 0.81f, base + 3.03f, z - 1, 0.12f, 0.88f, 3.8f, trim);
    s.box(front, base + 3.15f, z - 1, 0.08f, 1.66f, 3.1f, glass);
    s.box(front, base, z + 1.9f, 0.1f, 2.2f, 1.12f, steel);
    s.box(front + side * 0.47f, base + 2.32f, z + 1.9f, 1, 0.15f, 1.85f, cap);
    if (flat)
        s.box(x, base + 5.75f, z, width + 0.5f, 0.32f, depth + 0.5f, cap);
    else
        s.roof(x, base + 5.75f, z, width + 0.8f, depth + 0.8f, cap);
}

void hillside(Site& s) {
    // Stagger the gables along the sightline. Leave the eastern lip of the landing open.
    house(s, -8, 75, 8, 7, 1, sand, slate);
    house(s, 8, 74, 7.6f, 8, -1, chalk, tile);
    house(s, -8.6f, 64, 8, 8, 1, mist, steel, true);
    house(s, 7.5f, 62, 7.4f, 8, -1, sand, slate);
    house(s, -7.2f, 51, 7, 8, 1, chalk, tile);
    house(s, 8.5f, 50, 8, 7, -1, mist, slate);
    house(s, -8, 31, 8, 7, 1, sand, slate);
    house(s, 8, 22, 8, 8, -1, chalk, steel, true);
    house(s, -7.5f, 20, 7, 7, 1, mist, tile);
    house(s, 7.4f, 10, 7, 8, -1, sand, slate);
    house(s, -8, 9, 8, 8, 1, chalk, slate);
    house(s, 8, -4, 8, 9, -1, mist, tile);
    house(s, -7.5f, -4, 7, 8, 1, sand, steel, true);
    // A continuous pedestrian cut at x=14.8 links the lower shops to the ridge.
    for (float z : {-5.0f, 7.0f, 19.0f, 49.0f, 61.0f, 73.0f}) {
        house(s, 22, z, 11, 8, 1, z < 36 ? mist : sand, z == 61 ? tile : slate);
        house(s, -21, z + 1, 10, 8, -1, chalk, z == 7 ? tile : steel, z != 7);
    }
    s.box(9, 9.82f, 36, 9, 1.02f, 0.32f, concrete);
    s.box(9, 10.84f, 36, 9, 0.11f, 0.39f, steel);
    // Larger hillside flats beyond the two doglegs, stepped to meet the cross streets.
    for (float x : {-55.0f, 53.0f}) {
        for (float z : {-3.0f, 14.0f, 30.0f, 51.0f, 69.0f}) {
            const float base = height(z + 5.5f);
            s.box(x, -1, z, 20, base + 1, 11, concrete);
            s.box(x, base, z, 19, 8.9f, 10, x < 0 ? mist : chalk);
            for (float level : {3.0f, 6.0f, 9.0f})
                s.box(x, base + level - 0.1f, z - 5, 19, 0.32f, 1.8f, slate);
            s.box(x + 5, base + 8.9f, z, 5, 2.2f, 4, paving);
        }
    }
    for (float x : {-82.0f, 82.0f}) {
        for (float z : {-4.0f, 8.0f, 20.0f, 31.0f, 50.0f, 62.0f, 74.0f})
            house(s, x, z, 10, 8, x < 0 ? 1 : -1, z < 40 ? chalk : mist, z == 20 ? tile : slate);
    }
}

void power(Site& s, float x) {
    float previous = 0;
    for (float z : {-15.0f, 5.0f, 25.0f, 45.0f, 65.0f, 85.0f}) {
        const float h = height(z);
        s.box(x, h - 0.1f, z, 0.28f, 9.9f, 0.28f, steel);
        s.box(x, h + 8.85f, z, 2.3f, 0.13f, 0.17f, wire);
        s.box(x + 0.26f, h + 6.6f, z, 0.54f, 0.82f, 0.52f, concrete);
        for (float offset : {-0.94f, 0.0f, 0.94f}) {
            s.box(x + offset, h + 8.98f, z, 0.1f, 0.22f, 0.1f, trim);
            if (z > -15)
                s.cable({x + offset, height(previous) + 9.2f, previous}, {x + offset, h + 9.2f, z}, 0.68f);
        }
        if (z > -15) s.cable({x, height(previous) + 6.9f, previous}, {x, h + 6.9f, z}, 0.85f);
        previous = z;
    }
}

void tram(Site& s) {
    for (float z : {-44.0f, -40.0f}) {
        for (float rail : {z - 0.72f, z + 0.72f})
            s.box(0, 0, rail, 360, 0.045f, 0.105f, steel, false);
        s.box(0, 5.65f, z, 360, 0.038f, 0.038f, wire, false);
    }
    for (float z : {-47.8f, -36.2f})
        s.box(0, 0, z, 360, 0.07f, 0.24f, trim, false);
    for (float x = -144; x <= 150; x += 25) {
        for (float z : {-48.4f, -35.6f})
            s.box(x, 0, z, 0.19f, 7, 0.19f, steel);
        s.cable({x, 6.8f, -48.4f}, {x, 6.8f, -35.6f}, 1.26f);
    }
    for (float x : {-7.0f, -12.0f, -17.0f})
        s.box(x, 0, -34, 0.16f, 2.65f, 0.16f, steel);
    s.box(-12, 2.65f, -34.5f, 11.5f, 0.22f, 2.5f, slate);
    s.box(-12, 2.58f, -35.69f, 11.6f, 0.16f, 0.18f, ochre);
    s.box(-12, 0, -34.42f, 5, 0.44f, 0.44f, concrete);
    s.box(-5, 0, -35, 0.12f, 3, 0.12f, steel);
    s.box(-5, 2.35f, -35, 0.92f, 0.65f, 0.18f, ochre);
    for (float x : {-30.0f, 30.0f}) {
        for (float z = -47; z <= -37; z += 1)
            s.slab(x - 1.5f, x + 1.5f, z, z + 0.48f, trim, 0.014f);
    }
}

void shop(Site& s, float x, float z, float width, int floors, Color facade, Color accent) {
    const float rise = static_cast<float>(floors) * 3.1f;
    const float side = z < -42 ? 1.0f : -1.0f;
    const float front = z + side * 6;
    s.box(x, 0, z, width, rise, 12, facade);
    s.box(x, 0, front, width - 1.4f, 2.65f, 0.12f, glass);
    s.box(x, 2.65f, front + side * 0.4f, width, 0.46f, 1.2f, accent);
    for (int i = 1; i < floors; ++i) {
        const float y = 3.1f * static_cast<float>(i);
        s.box(x, y + 0.76f, front, width - 1.2f, 1.55f, 0.1f, glass);
        s.box(x, y + 0.4f, front + side * 0.25f, width, 0.4f, 0.72f, trim);
    }
    s.box(x, rise, z, width + 0.24f, 0.32f, 12.24f, steel);
    s.box(x + width / 5, rise + 0.32f, z, 3.1f, 2.15f, 4, concrete);
}

void commercial(Site& s) {
    shop(s, -82, -25, 16, 5, mist, steel);
    shop(s, -61, -25, 19, 3, sand, ochre);
    shop(s, -43, -25, 12, 4, chalk, slate);
    shop(s, -26, -25, 13, 3, concrete, steel);
    shop(s, -10, -25, 12, 2, sand, tile);
    shop(s, 8, -25, 9, 2, chalk, ochre);
    shop(s, 23, -25, 12, 3, blue, steel);
    shop(s, 44, -25, 16, 5, chalk, tile);
    shop(s, 61, -25, 13, 3, mist, slate);
    shop(s, 81, -25, 16, 6, sand, steel);
    shop(s, -80, -58, 17, 7, blue, ochre);
    shop(s, -59, -58, 20, 5, concrete, tile);
    shop(s, -39, -58, 15, 3, sand, steel);
    shop(s, -20, -58, 14, 6, chalk, slate);
    shop(s, -3, -58, 15, 2, mist, ochre);
    shop(s, 15, -58, 17, 4, sand, tile);
    shop(s, 37, -58, 16, 7, blue, steel);
    shop(s, 54, -58, 13, 5, concrete, ochre);
    shop(s, 78, -58, 22, 8, chalk, slate);
    // A covered link spans the service road, not the tram clearance envelope.
    s.box(38, 7, -69, 4, 0.55f, 10, steel);
    s.box(38, 7.55f, -69, 3.6f, 2.6f, 10, glass);
    s.box(38, 10.15f, -69, 4.2f, 0.25f, 10, trim);
    for (float x : {-76.0f, -46.0f, -15.0f, 14.0f, 39.0f, 73.0f}) {
        const float h = x < 0 ? 18.5f : 25;
        s.box(x, 0, -82, 22, h, 16, concrete);
        s.box(x + 3, h, -82, 7, 2.8f, 6, slate);
    }
}

void skyline(Site& s) {
    // Broken groups, a stepped crown in the street axis and a slender broadcast mast.
    s.box(-7, 0, -217, 26, 82, 27, blue);
    s.box(-5, 82, -217, 20, 14, 21, blue);
    s.box(-2, 96, -217, 12, 7, 16, slate);
    s.box(21, 0, -245, 20, 66, 34, mist);
    s.box(-37, 0, -205, 16, 54, 24, concrete);
    s.box(-53, 0, -238, 14, 72, 16, slate);
    s.box(-108, 0, -176, 28, 44, 32, blue);
    s.box(-146, 0, -210, 32, 56, 19, slate);
    s.box(-172, 0, -189, 17, 83, 24, mist);
    s.box(86, 0, -209, 25, 48, 30, blue);
    s.box(122, 0, -252, 22, 75, 21, concrete);
    s.box(128, 75, -252, 1.2f, 42, 1.2f, steel);
    s.box(128, 92, -252, 8, 5, 8, slate);
    s.box(159, 0, -246, 24, 66, 20, blue);
    s.box(194, 0, -210, 14, 45, 29, mist);
    for (float x : {-122.0f, 122.0f}) {
        for (float z : {-84.0f, -60.0f, -22.0f, 3.0f, 29.0f, 60.0f, 88.0f})
            s.box(x, -1, z, 42, height(z) + 17, 22, paving);
        s.box(x, 0, -152, 42, 33, 27, concrete);
    }
    for (float x : {-85.0f, -46.0f, 3.0f, 53.0f, 92.0f})
        s.box(x, 0, -125, 32, 28, 26, mist);
    // Keep the crest street framed when looking back uphill.
    for (float x : {-71.0f, -42.0f, -19.0f, 6.0f, 30.0f, 56.0f, 87.0f}) {
        s.box(x, 18, 104, 19, 9, 16, mist);
        s.box(x, 27, 104, 20, 0.4f, 17, slate);
    }
}
} // namespace

District build() {
    Site site;
    streets(site);
    hillside(site);
    power(site, -2.57f);
    power(site, 34.65f);
    tram(site);
    commercial(site);
    skyline(site);
    return site;
}
} // namespace district
