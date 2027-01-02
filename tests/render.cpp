#include "scene.hpp"
#include "climate.hpp"
#include "life.hpp"
#include "vegetation.hpp"

#include <cstdio>
#include <string_view>

namespace {
bool check_city() {
    const CityScene city(district::build());
    if (!city.valid()) return false;
    BeginDrawing();
    city.draw({});
    Image frame = LoadImageFromScreen();
    EndDrawing();
    if (!IsImageValid(frame)) return false;
    // Sample the same sight lines on scaled framebuffers.
    const auto road = GetImageColor(frame, frame.width / 2, frame.height * 8 / 9);
    const auto left = GetImageColor(frame, frame.width * 3 / 32, frame.height / 2);
    const auto right = GetImageColor(frame, frame.width * 29 / 32, frame.height / 2);
    UnloadImage(frame);
    std::printf("District: %d triangles, road/left/right red: %d %d %d\n", city.triangles(), road.r, left.r,
                right.r);
    // The sunlit left frontage is brighter than the right. Both are darker than the sky (204).
    return road.r > 20 && road.r < 150 && right.r > 50 && left.r < 190 && left.r > right.r + 15 &&
           !ColorIsEqual(left, road) && !ColorIsEqual(right, road);
}

bool check_terrain() {
    TerrainScene scene;
    const View view{{0, 120, 0}, 0, -89, 80};
    const auto sample = [&](TerrainDisplay display) {
        BeginDrawing();
        scene.draw(view, display);
        Image frame = LoadImageFromScreen();
        EndDrawing();
        if (!IsImageValid(frame)) return Color{};
        const Color center = GetImageColor(frame, frame.width / 2, frame.height / 2);
        UnloadImage(frame);
        return center;
    };
    if (!scene.rebuild(42) || scene.sections() != 4 || scene.triangles() != 320000) return false;
    const auto shaded = sample({});
    const auto normal = sample({.mode = TerrainMode::normals});
    const auto slope = sample({.mode = TerrainMode::slope});
    const auto elevation = sample({.mode = TerrainMode::elevation});
    if (normal.g < 220 || normal.r > 190 || normal.b > 190 || shaded.g < 60 || ColorIsEqual(shaded, normal) ||
        ColorIsEqual(slope, elevation))
        return false;
    if (!scene.rebuild(43) || scene.seed() != 43) return false;
    sample({.contours = true, .features = true});
    return scene.rebuild(42) && ColorIsEqual(shaded, sample({}));
}

bool check_roads() {
    TerrainScene scene(Scene::roads);
    if (!scene.rebuild(42) || !scene.streets() || scene.streets()->unresolved() != 0 ||
        scene.triangles() != 320000 || scene.road_triangles() < 15000 || scene.sections() != 8)
        return false;
    const auto sample = [&](RoadMode mode, Lighting light = {}, float z = -172) {
        BeginDrawing();
        scene.draw({{40, 24, z}, 0, -89.9f, 60}, {.road = mode}, light);
        Image frame = LoadImageFromScreen();
        EndDrawing();
        if (!IsImageValid(frame)) return Color{};
        const Color center = GetImageColor(frame, frame.width / 2, frame.height / 2);
        UnloadImage(frame);
        return center;
    };
    // Isolate absorption on the traffic lane, away from the track bed and paint.
    const auto asphalt = [&](float wet) {
        return sample(RoadMode::final, {.sunlight = {}, .ambient = {1,1,1}, .sky_zenith = {},
                                       .sky_horizon = {}, .wetness = wet}, -167.5f).r;
    };
    const auto dry = asphalt(0), damp = asphalt(.4f), wet = asphalt(1);
    if (!(dry > damp && damp > wet && wet > 0) || asphalt(0) != dry) return false;
    const auto tram = sample(RoadMode::final);
    const auto classes = sample(RoadMode::classes);
    const auto grade = sample(RoadMode::grade);
    const auto delta = sample(RoadMode::earthwork);
    if (!scene.compare() || !scene.comparing() || scene.sections() != 4) return false;
    const auto original = sample(RoadMode::final);
    std::printf("Tram, class, grade, delta, original red: %d %d %d %d %d\n", tram.r, classes.r, grade.r,
                delta.r, original.r);
    if (tram.r < 50 || tram.r > 155 || classes.r < 235 || grade.g < 200 || grade.r > 90 || delta.r > 90 ||
        ColorIsEqual(tram, original) || !scene.rebuild(43) || !scene.comparing() || !scene.compare())
        return false;
    return scene.rebuild(42) && ColorIsEqual(tram, sample(RoadMode::final));
}

bool check_streets() {
    TerrainScene scene(Scene::streets);
    if (!scene.rebuild(42) || !scene.district() || scene.district()->stairs.empty() ||
        scene.triangles() <= 320000 || scene.sections() != 9)
        return false;
    const auto stairs = scene.district()->stairs.front();
    const auto p = stairs.at(stairs.run() / 2);
    const auto sample = [&](RoadMode mode) {
        BeginDrawing();
        scene.draw({{p.x, scene.field().ground(p.x, p.y) + 5, p.y}, 0, -89.99f, 50}, {.road = mode});
        Image frame = LoadImageFromScreen();
        EndDrawing();
        if (!IsImageValid(frame)) return Color{};
        const auto color = GetImageColor(frame, frame.width / 2, frame.height / 2);
        UnloadImage(frame);
        return color;
    };
    const auto classes = sample(RoadMode::classes);
    if (classes.r < 185 || classes.b < 245 || classes.g > 173 ||
        ColorIsEqual(classes, sample(RoadMode::final)))
        return false;
    auto observer = scene.spawn();
    const auto saved = observer.view();
    observer.update({.toggle = true}, 0.1f, true, {}, &scene.field());
    if (!scene.compare() || scene.sections() != 4 || scene.toggle_primary()) return false;
    observer.resettle(scene.field());
    if (!scene.compare() || !scene.toggle_primary() || !scene.primary_only() || scene.district() ||
        scene.sections() != 8 || scene.graph().edges.size() != 13)
        return false;
    observer.resettle(scene.field());
    if (!scene.toggle_primary() || !ColorIsEqual(classes, sample(RoadMode::classes))) return false;
    observer.resettle(scene.field());
    observer.update({.toggle = true}, 0.1f, true, {}, &scene.field());
    observer.update({}, 0.1f, true, {}, &scene.field());
    const auto restored = observer.view().position;
    return !observer.aerial() && restored.x == saved.position.x && restored.y == saved.position.y &&
           restored.z == saved.position.z;
}

bool check_parcels() {
    TerrainScene scene(Scene::parcels);
    if (!scene.rebuild(42) || !scene.field().development()) return false;
    const auto& sites = scene.field().development()->sites;
    const auto s = sites.front();
    auto q = s.at(0, s.depth / 2);
    auto sample = [&](TerrainDisplay display) {
        BeginDrawing();
        scene.draw({{q.x, s.level + 19, q.y}, 0, -89.99f, 46}, display);
        Image frame = LoadImageFromScreen();
        EndDrawing();
        if (!IsImageValid(frame)) return Color{};
        const auto color = GetImageColor(frame, frame.width / 2, frame.height / 2);
        UnloadImage(frame);
        return color;
    };
    auto plain = sample({});
    scene.toggle_preview();
    const auto preview = sample({});
    scene.toggle_preview();
    if (!plain.a || ColorIsEqual(plain, preview) ||
        ColorIsEqual(plain, sample({.parcel = ParcelMode::sites})))
        return false;
    if (!scene.compare() || scene.field().development() || scene.toggle_parcels() || !scene.compare())
        return false;
    if (!scene.toggle_parcels() || scene.field().development() || !scene.district()) return false;
    if (!scene.toggle_parcels() || !scene.field().development() || !ColorIsEqual(plain, sample({})))
        return false;
    auto observer = Observer(scene.field(), {{q.x, 0, q.y}});
    if (!scene.rebuild(67)) return false;
    // Look straight down across the residential stripe at each oblique mouth.
    const auto stripe = [&](Vector2 p, Vector2 outward) {
        const auto point = p + Vector2Normalize(outward) * 1.77f;
        BeginDrawing();
        scene.draw({{point.x, scene.field().ground(point.x, point.y) + 1, point.y},
                    std::atan2(outward.y, outward.x) * RAD2DEG, -89.99f, 45}, {});
        auto frame = LoadImageFromScreen();
        EndDrawing();
        if (!IsImageValid(frame)) return -1;
        int peak = 0;
        for (int x = -15; x <= 15; ++x)
            peak = std::max(peak, int(GetImageColor(frame, frame.width / 2 + x, frame.height / 2).r));
        UnloadImage(frame);
        return peak;
    };
    const int traffic = stripe({-91.80f, 57.03f}, {-.66f, -.75f});
    const int foot = stripe({-98.55f, 62.66f}, {.68f, .73f});
    std::printf("Residential stripe at traffic and stair mouths: %d %d\n", traffic, foot);
    if (traffic < 20 || traffic > 115 || foot < 135) return false;
    observer.resettle(scene.field());
    auto v = observer.view().position;
    return std::abs(v.y - scene.field().ground(v.x, v.z) - tuning::eye) < 0.0001f;
}

bool check_buildings() {
    TerrainScene scene(Scene::buildings);
    if (!scene.rebuild(42) || !scene.field().architecture()) return false;
    // Look up through the middle of a tram span, away from the hangers.
    auto overhead = [&] {
        BeginDrawing();
        scene.draw({{12, 3.65f, -172 + roads::track_offset}, 0, 89.99f, 35}, {});
        auto frame = LoadImageFromScreen();
        EndDrawing();
        if (!IsImageValid(frame)) return -1;
        int darkest = 255;
        for (int dy = -3; dy <= 3; ++dy)
            darkest = std::min(darkest, int(GetImageColor(frame, frame.width / 2, frame.height / 2 + dy).b));
        UnloadImage(frame);
        return darkest;
    };
    const int contact = overhead();
    scene.toggle_detail();
    if (overhead() != contact) return false;
    scene.toggle_detail();
    scene.toggle_buildings();
    const int sky = overhead();
    scene.toggle_buildings();
    std::printf("Contact wire and sky: %d %d\n", contact, sky);
    if (contact < 0 || sky - contact < 40) return false;
    const auto& lots = scene.field().architecture()->lots;
    const auto& sites = scene.field().development()->sites;
    const auto i =
        static_cast<roads::Id>(std::ranges::find(lots, false, &buildings::Building::view_gap) - lots.begin());
    if (i == lots.size()) return false;
    auto b = lots[i];
    auto s = sites[i];
    const auto p = s.at((b.upper.left + b.upper.right) / 2, (b.upper.front + b.upper.back) / 2);
    const auto gate = s.at(s.gate.x, b.base.front - 2);
    const View front{{gate.x, s.level + tuning::eye, gate.y}, std::atan2(s.inward.x, -s.inward.y) * RAD2DEG};
    const View roof{{p.x, s.level + 25, p.y}, 0, -89.99f, 46};
    const auto sample = [&](bool door = false) {
        BeginDrawing();
        scene.draw(door ? front : roof, {});
        auto frame = LoadImageFromScreen();
        EndDrawing();
        if (!IsImageValid(frame)) return Color{};
        const auto color = GetImageColor(frame, frame.width / 2, frame.height / 2);
        UnloadImage(frame);
        return color;
    };
    const auto built = sample();
    const auto count = scene.triangles();
    const auto door = sample(true);
    scene.toggle_detail();
    if (scene.detailed() || &scene.field().architecture()->lots != &lots || scene.triangles() >= count ||
        !door.a || ColorIsEqual(door, sample(true)))
        return false;
    scene.toggle_detail();
    if (!scene.detailed() || scene.triangles() != count || !ColorIsEqual(door, sample(true))) return false;
    scene.toggle_preview();
    scene.toggle_detail();
    if (!scene.detailed() || !built.a || scene.field().architecture() || !scene.preview() ||
        ColorIsEqual(built, sample()))
        return false;
    scene.toggle_preview();
    scene.toggle_buildings();
    if (scene.field().architecture() || scene.triangles() >= count || ColorIsEqual(built, sample()))
        return false;
    Observer observer(scene.field(), {{p.x, 0, p.y}});
    observer.update({.toggle = true}, 0, true, {}, &scene.field());
    scene.toggle_buildings();
    observer.resettle(scene.field());
    if (!scene.field().architecture() || !ColorIsEqual(built, sample()) ||
        observer.view().position.y < s.level + b.deck())
        return false;
    if (!scene.compare() || scene.field().architecture() || !scene.compare() || !scene.toggle_parcels() ||
        scene.field().architecture() || !scene.toggle_parcels() || !scene.field().architecture() ||
        scene.triangles() != count)
        return false;
    scene.toggle_preview();
    if (!scene.rebuild(43) || !scene.preview() || scene.field().architecture()) return false;
    scene.toggle_preview();
    return scene.field().architecture() && scene.seed() == 43 && sample().a;
}

// Feed known packed occlusion and wetness into the actual actor material.
// Isolate the meshes so a change in the background cannot pass this check.
bool check_receivers(const life::System& city, const life::Renderer& renderer) {
    Color occluded{0,0,0,255}, wet{0,0,255,0};
    const auto texture = [](Color& color) {
        return LoadTextureFromImage({&color,1,1,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
    };
    const auto shadow = texture(occluded), weather = texture(wet);
    Matrix centered{};
    centered.m15 = 1.f;
    bool ok = true;
    for (auto kind : {life::Kind::tram, life::Kind::walker}) {
        const auto actors = city.actors();
        const auto it = std::ranges::find(actors,kind,&life::Actor::kind);
        if (it == actors.end()) { ok = false; break; }
        const auto p = it->position;
        const View view{{p.x,p.y + (kind == life::Kind::tram ? 1.6f : .9f),p.z + 4},0,0,36};
        const auto measure = [&](LightingMaps maps) {
            BeginDrawing();
            ClearBackground(BLACK);
            BeginMode3D({view.position,view.position+view.direction(),{0,1,0},view.fov,CAMERA_PERSPECTIVE});
            Lighting light;
            light.sun_direction = {0,.6f,.8f};
            light.cloud_cover = 0;
            renderer.draw(city,view,light,true,maps);
            EndMode3D();
            Image frame = LoadImageFromScreen();
            EndDrawing();
            int sum = 0;
            for (int y = -24; y <= 24; ++y)
                for (int x = -6; x <= 6; ++x) {
                    const auto c = GetImageColor(frame, frame.width/2+x, frame.height/2+y);
                    sum += c.r+c.g+c.b;
                }
            UnloadImage(frame);
            return sum;
        };
        const int sun = measure({}), shade = measure({{},shadow,centered}), rain = measure({weather,{},{}});
        std::printf("Actor %d sunlight %d shade %d wet %d\n",static_cast<int>(kind),sun,shade,rain);
        ok &= sun > shade && sun != rain;
    }
    UnloadTexture(shadow);
    UnloadTexture(weather);
    return ok;
}

bool check_coast() {
    TerrainScene scene(Scene::coast);
    if (!scene.rebuild(42) || !scene.field().architecture() || !scene.field().coastal()) return false;
    const auto sample = [&](View view, TerrainDisplay display = {}) {
        BeginDrawing();
        scene.draw(view, display);
        auto frame = LoadImageFromScreen();
        EndDrawing();
        if (!IsImageValid(frame)) return Color{};
        const auto color = GetImageColor(frame, frame.width / 2, frame.height / 2);
        UnloadImage(frame);
        return color;
    };
    // Exercise actual storm particles over roofs and in the shop passage.
    climate::System climate(42);
    climate.set_day_rate(0);
    life::System life;
    life.rebuild(scene.field(), scene.graph(), 42);
    life::Renderer actors;
    if (life.actors().size()<2 || !actors.valid() || !check_receivers(life, actors)) return false;
    TerrainDisplay storm;
    storm.weather = &climate;
    storm.life = &life;
    storm.life_renderer = &actors;
    for (View view : {View{{-73.1598f,28.6625f,12.2873f},31.618f,-11,50},
                      View{{5.7f,3.65f,-185},0,0,50}}) {
        climate.set_weather_seconds(view.position.z < 0 ? 10 : 6580);
        const auto local = climate.sample({view.position.x,view.position.z});
        if (local.weather.rain < .25f) return false;
        BeginDrawing();
        scene.draw(view,storm,climate::lighting(local,climate.weather_seconds()));
        Image wet = LoadImageFromScreen();
        EndDrawing();
        if (!IsImageValid(wet)) return false;
        UnloadImage(wet);
    }
    // Aim at the pavement, away from the luminous faces themselves.
    climate.set_hour(21.2);
    climate.set_season_day(188);
    climate.set_weather_seconds(195);
    const auto pavement = [&](View v, TerrainDisplay display) {
        const auto local = climate.sample({v.position.x, v.position.z});
        BeginDrawing();
        scene.draw(v, display, climate::lighting(local, climate.weather_seconds()));
        auto image = LoadImageFromScreen();
        EndDrawing();
        const auto pixel = GetImageColor(image, image.width/2, image.height/2);
        UnloadImage(image);
        return pixel;
    };
    TerrainDisplay quiet;
    quiet.weather = &climate;
    const View track{{6.5f,3.65f,-170.38f},0,-87,40};
    const auto beam = pavement(track, storm), empty = pavement(track, quiet);
    const View shop{{3,3.65f,-180},0,-73,40};
    const auto spill = pavement(shop, quiet);
    scene.toggle_detail();
    const auto closed = pavement(shop, quiet);
    scene.toggle_detail();
    std::printf("Pavement red channel, tram %d/%d and shop %d/%d\n", beam.r, empty.r, spill.r, closed.r);
    if (beam.r < empty.r+24 || spill.r < closed.r+24 || spill.r <= spill.b) return false;
    // A receiver beyond the rear cab lies in its afternoon shadow, outside the contact patch.
    climate.set_hour(16);
    climate.set_season_day(104);
    climate.set_weather_seconds(1470);
    const auto cab = life.actors()[1].position;
    const auto sun = climate.sample({cab.x,cab.z}).solar.direction;
    const View shadow{{cab.x-4.5f-2.5f*sun.x/sun.y,cab.y+2,cab.z-2.5f*sun.z/sun.y},0,-89,40};
    const auto dark = pavement(shadow, storm), clear = pavement(shadow, quiet);
    for (int i=0;i<20;++i) life.update(.1f,true);
    const auto departed = pavement(shadow, storm);
    std::printf("Tram shadow red channel %d/%d, after departure %d\n",dark.r,clear.r,departed.r);
    if (dark.r+20 > clear.r || std::abs(departed.r-clear.r)>2) return false;
    const auto* planting = scene.field().plants();
    if (!planting || planting->plants.empty()) return false;
    const auto& tree = *std::ranges::max_element(planting->plants, {}, &vegetation::Plant::height);
    const View bark{{tree.base.x, tree.ground + .6f, tree.base.y + 1}, 0, 0, 25};
    const auto trunk = sample(bark);
    const int full = scene.triangles();
    scene.toggle_plants();
    if (scene.field().plants() || scene.triangles() >= full || ColorIsEqual(trunk, sample(bark))) return false;
    scene.toggle_detail();
    scene.toggle_plants();
    if (!scene.field().plants() || !ColorIsEqual(trunk, sample(bark))) return false;
    scene.toggle_detail();
    scene.toggle_coast();
    if (scene.field().plants() != planting || scene.triangles() >= full) return false;
    scene.toggle_coast();
    if (scene.triangles() != full) return false;
    const View channel{{0, 22, -360}, 0, -65};
    const View island{{-530, 660, -1000}, 0, -89, 28};
    const View sky{{0, 10, -350}, 0, 40};
    const auto water = sample(channel), land = sample(island), blue = sample(sky);
    std::printf("Water %d %d %d, island %d %d %d, sky %d %d %d\n", water.r, water.g, water.b, land.r, land.g,
                land.b, blue.r, blue.g, blue.b);
    if (water.b < water.r + 35 || water.g < water.r + 30 || land.g <= land.r || land.b >= blue.b ||
        !water.a || !land.a || !blue.a)
        return false;
    if (ColorIsEqual(water, sample(channel, {.water_seconds = 2.3f}))) return false;
    Observer visitor(scene.field(), {{-25, 0, -214}, 10, -5, 32});
    const auto walk = visitor.view();
    scene.toggle_coast();
    visitor.resettle(scene.field());
    if (scene.field().coastal() || visitor.view().position.z < -200) return false;
    scene.toggle_coast();
    visitor.resettle(scene.field());
    if (visitor.view().position != walk.position) return false;
    visitor.update({.toggle = true}, 0, true, {}, &scene.field());
    for (int i = 0; i < 80; i++)
        visitor.update({.forward = true, .fast = true}, .1f, true, {}, &scene.field());
    const auto flight = visitor.view().position;
    if (flight.z >= -300 || !scene.compare() || scene.field().coastal()) return false;
    visitor.resettle(scene.field());
    if (!scene.rebuild(43) || !scene.compare()) return false;
    visitor.resettle(scene.field());
    if (visitor.view().position != flight) return false;
    visitor.update({.toggle = true}, .1f, true, {}, &scene.field());
    visitor.update({}, .1f, true, {}, &scene.field());
    if (visitor.aerial() || visitor.view().position != walk.position || visitor.view().fov != walk.fov)
        return false;
    return scene.field().coastal() && scene.rebuild(42) && ColorIsEqual(water, sample(channel)) &&
           ColorIsEqual(land, sample(island));
}

bool check_scene() {
    const ReferenceScene scene;
    if (!scene.valid()) return false;

    BeginDrawing();
    scene.draw({});
    // Read the back buffer after EndMode3D flushes the geometry, before swapping.
    Image frame = LoadImageFromScreen();
    EndDrawing();
    if (!IsImageValid(frame)) return false;
    const Color center = GetImageColor(frame, frame.width / 2, frame.height / 2);
    UnloadImage(frame);

    // The camera points at a coral cube. Its unshaded red channel is 255.
    std::printf("Center RGB: %d %d %d\n", center.r, center.g, center.b);
    return center.r > 130 && center.r < 250 && center.r > 1.5f * center.g && center.g > center.b;
}
} // namespace

int main(int argc, char** argv) {
    const bool baseline = argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--baseline");
    const bool parcels = argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--parcels");
    const bool buildings = argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--buildings");
    const bool coast = argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--coast");
    if (!baseline && !parcels && !buildings && !coast) return 2;
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(320, 180, "Long Exposure render test");
    if (!IsWindowReady()) return 1;
    bool success = true;
    if (baseline)
        success = check_scene() && check_city() && check_terrain() && check_roads() && check_streets();
    if (parcels) success = check_parcels() && success;
    if (buildings) success = check_buildings() && success;
    if (coast) success = check_coast() && success;
    CloseWindow();
    return success ? 0 : 1;
}
