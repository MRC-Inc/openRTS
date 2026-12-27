// A car's weight limit from its loaded pair (docs/cargo.md, "A car's weight
// limit"): the pair's name and load, read from the cars' files; a tank filled
// at a rack up to it; MaximumWeight before it; no pair and a pair that is not
// the car full; a crane's cars; loads over the limit (an old save's, a
// consist's). With an installation: its cars that get such a limit, listed.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include <openrts/core/core.hpp>
#include <openrts/core/installation.hpp>
#include <openrts/core/vfs.hpp>
#include <openrts/formats/cargo.hpp>
#include <openrts/formats/rolling_stock.hpp>
#include <openrts/industry/destination.hpp>
#include <openrts/net/world.hpp>
#include <openrts/simulation/cargo.hpp>

#include "test_temp.hpp"

namespace {

using namespace openrts;
using industry::Action;
using simulation::PickupState;

int failures = 0;

void check(const bool condition, const std::string& what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

bool near(const float a, const float b, const float tolerance = 1e-2f) { return std::abs(a - b) <= tolerance; }

// rzFr_Tanker-0007's: 181.8 m³ of Size, 112.4 m³ of it for the load.
constexpr std::array<float, 3> tank_size{3.26f, 4.64f, 12.02f};
constexpr float tank_room = 3.26f * 4.64f * 12.02f * 0.618f;

formats::WagonCargoDescription tank() {
    formats::WagonCargoDescription d;
    d.name = "Tanker";
    d.loading = formats::cargo_liquid | formats::cargo_gas;
    d.capacity = 0.618f;
    return d;
}

const formats::CargoKinds kinds;
const formats::CargoKind& kind(const std::string_view id) { return *kinds.find(id); }

// A rack of 1 m³/s switched on.
simulation::Pickup rack(const std::string& cargo) {
    formats::PickupDescription d;
    d.type = 16;
    d.cargo = cargo;
    d.speed = 100.0f;
    simulation::Pickup pickup(d, kinds);
    (void)pickup.toggle(false);
    (void)pickup.toggle(false);
    return pickup;
}

// Until the rack stops, ten minutes at most; the seconds it took.
int fill(simulation::Pickup& pickup, simulation::CarCargo& car) {
    std::vector<simulation::PickupCar> at{{.cargo = &car, .area = 0, .in_reach = true}};
    int seconds = 0;
    while (seconds < 600 && pickup.state() == PickupState::active) {
        (void)pickup.step(1.0f, at);
        ++seconds;
    }
    return seconds;
}

void names_and_loads() {
    using formats::loaded_pair_load;
    using formats::loaded_pair_name;
    check(loaded_pair_name("rzFr_Tanker-0007e") == "rzFr_Tanker-0007f" && loaded_pair_name("mdd_750_tanker_1_E") == "mdd_750_tanker_1_F", "an empty car's pair");
    check(loaded_pair_name("rzFr_Tanker-0007f").empty() && loaded_pair_name("vl10-1").empty() && loaded_pair_name("e").empty() && loaded_pair_name("").empty(),
          "a loaded car, another, a letter alone: none");
    check(formats::empty_pair_name("rzFr_Tanker-0007f") == "rzFr_Tanker-0007e" && formats::empty_pair_name("rzFr_Tanker-0007e").empty() && formats::empty_pair_name("f").empty(),
          "a loaded car's pair");
    check(near(loaded_pair_load(24000.0f, 92000.0f), 68000.0f) && near(loaded_pair_load(8500.0f, 39000.0f), 30500.0f), "24 t and 92 t: 68 t; a narrow gauge one");
    check(near(loaded_pair_load(32300.0f, 55000.0f), 22700.0f), "a tank for gas, 0.7 of its mass");
    check(loaded_pair_load(62000.0f, 62000.0f) == 0.0f && loaded_pair_load(30000.0f, 24000.0f) == 0.0f, "no heavier: none");
    check(loaded_pair_load(52500.0f, 62500.0f) == 0.0f && loaded_pair_load(21000.0f, 27440.0f) == 0.0f, "a little on it: none");
    check(loaded_pair_load(24000.0f, 92000000.0f) == 0.0f && loaded_pair_load(0.0f, 60000.0f) == 0.0f, "a mass written in kilograms, one not written: none");
}

void files() {
    const auto root = tests::test_temp_folder("openrts_loaded_pair_test");
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    const auto set = root / "TRAINS" / "TRAINSET" / "Tank";
    const auto write = [&](const std::string& file, const std::string& text) {
        std::filesystem::create_directories(set);
        std::ofstream out(set / file, std::ios::binary);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
    };
    const auto wagon = [](const std::string& mass) {
        return "Wagon ( tank\n\tType ( Freight )\n\tSize ( 3.26m 4.64m 12.02m )\n\tMass ( " + mass + " )\n\tTripleValveRatio ( 2.5 )\n)\n";
    };
    write("one-1e.wag", wagon("24t"));
    write("one-1f.wag", wagon("92t"));
    write("lone-1e.wag", wagon("24t"));
    write("same-1e.wag", wagon("62t"));
    write("same-1f.wag", wagon("62t"));
    write("little-1e.wag", wagon("52.5t"));
    write("little-1f.wag", wagon("62.5t"));
    // RTS's companion of the loaded one and openRTS's of the empty one say
    // other masses.
    write("told-1e.wag", wagon("24t"));
    write("told-1e.wag.openrts", "Wagon (\n\tMass ( 25t )\n)\n");
    write("told-1f.wag", wagon("24t"));
    write("told-1f.rtswag", "Wagon (\n\tMass ( 85t )\n)\n");
    // A section lettered "e": the .wag beside it is no pair of its.
    write("loco-1e.eng", wagon("92t") + "Engine ( loco Type ( Electric ) )\n");
    write("loco-1f.wag", wagon("184t"));
    core::Vfs vfs;
    vfs.mount_directory(root);
    vfs.build_index();
    const auto car = [&](const std::string& name, const bool engine = false) {
        auto read = formats::load_wagon(vfs, "Tank", name, engine);
        check(read.ok(), name + ": " + read.error);
        return read;
    };
    check(near(car("one-1e").pair_load, 68000.0f, 1.0f) && near(car("one-1e").mass, 24000.0f, 1.0f), "the pair's load, the car's own mass as it is");
    check(car("one-1f").pair_load == 0.0f, "the loaded one has none");
    check(near(car("one-1f").empty_pair_mass, 24000.0f, 1.0f) && car("one-1e").empty_pair_mass == 0.0f, "and knows what it weighs empty");
    check(car("same-1f").empty_pair_mass == 0.0f && near(car("little-1f").empty_pair_mass, 52500.0f, 1.0f), "a pair no lighter: none; one with a little on it has its tare");
    check(near(car("told-1f").empty_pair_mass, 25000.0f, 1.0f), "the empty one's by its companion");
    check(car("lone-1e").pair_load == 0.0f, "no pair: none");
    check(car("same-1e").pair_load == 0.0f && car("little-1e").pair_load == 0.0f, "a pair that is not the car full: none");
    check(near(car("told-1e").pair_load, 60000.0f, 1.0f), "both masses with their companions': " + std::to_string(car("told-1e").pair_load));
    check(car("loco-1e", true).pair_load == 0.0f, "an engine: none");
    std::filesystem::remove_all(root, ignored);
}

void tank_at_a_rack() {
    const auto description = tank();
    simulation::CarCargo car(&description, tank_size, 68000.0f);
    check(near(car.mass_limit(), 68000.0f) && near(car.room(), tank_room, 0.01f), "68 t in 112 m³");
    check(industry::next_action(car, kinds, Action::load) == Action::load, "empty: to be loaded");
    auto water = rack("water");
    std::vector<simulation::PickupCar> at{{.cargo = &car, .area = 0, .in_reach = true}};
    for (int i = 0; i < 40; ++i) (void)water.step(1.0f, at);
    check(near(car.load_mass(), 40000.0f, 5.0f) && near(car.fill_percent(), 40.0f / 68.0f * 100.0f, 0.1f), "40 t: 59 %, by the weight");
    check(industry::next_action(car, kinds, Action::load) == Action::load, "still to be loaded");
    const int more = fill(water, car);
    check(water.state() == PickupState::done && more < 35, "the rack finishes by itself: " + std::to_string(more) + " s more");
    check(near(car.load_mass(), 68000.0f, 1.0f) && near(car.bulk_volume(), 68.0f) && near(car.room(), tank_room, 0.01f), "68 t, the volume as RTS counts it");
    check(near(car.fill_percent(), 100.0f, 0.01f) && car.space_for(kind("water")) < 1e-3f, "100 %, no room");
    check(industry::next_action(car, kinds, Action::load) == Action::unload, "loaded: to be unloaded");

    // A light liquid in a small tank: its volume first, as before.
    auto small = tank();
    small.capacity = 0.412f;
    simulation::CarCargo light(&small, {3.0f, 3.78f, 11.8f}, 67000.0f);
    auto gasoline = rack("gasoline");
    (void)fill(gasoline, light);
    check(gasoline.state() == PickupState::done && near(light.bulk_volume(), light.room(), 0.01f) && light.load_mass() < 40000.0f && near(light.fill_percent(), 100.0f, 0.1f),
          "gasoline: full by the volume");
}

void which_limit() {
    auto description = tank();
    {
        simulation::CarCargo car(&description, tank_size);
        auto water = rack("water");
        (void)fill(water, car);
        check(car.mass_limit() == 0.0f && water.state() == PickupState::done && near(car.load_mass(), tank_room * 1000.0f, 20.0f), "no pair: by the volume, as RTS");
    }
    description.maximum_weight = 300.0f;
    {
        simulation::CarCargo car(&description, tank_size, 68000.0f);
        check(near(car.mass_limit(), 300.0f * 3.26f * 4.64f * 12.02f, 10.0f), "RTSCargo.dat's MaximumWeight before the pair's");
    }
    // A flat car: its pair's load is one cargo of many.
    formats::WagonCargoDescription flat;
    flat.name = "Flatcar";
    flat.loading = formats::cargo_container | formats::cargo_stack;
    formats::CargoLoadingArea area;
    area.box = {.low = {-1.5f, 1.3f, -9.0f}, .high = {1.5f, 6.0f, 9.0f}};
    flat.areas.push_back(area);
    simulation::CarCargo car(&flat, {3.29f, 2.0f, 14.36f}, 12000.0f);
    formats::CargoObject container;
    container.id = "Container20_6";
    container.loading = formats::cargo_container;
    container.size = formats::CargoBox{.low = {-1.3f, 1.3f, -6.05f}, .high = {1.3f, 3.9f, 6.05f}};
    container.mass = 24000.0f;
    std::string why;
    check(car.mass_limit() == 0.0f && car.place_objects(container, 304, 24000.0f, 1, 0, simulation::CargoPlacement::center, true, &why) == 1,
          "a crane's car: no limit by its pair: " + why);
    check(simulation::CarCargo(nullptr, tank_size, 68000.0f).mass_limit() == 0.0f, "a car with no loading: none");
    // A crane's object for tank cars, as the installation's ammonia.
    formats::CargoObject ammonia;
    ammonia.id = "ammiak";
    ammonia.loading = formats::cargo_liquid;
    ammonia.size = formats::CargoBox{.low = {-0.1f, -0.1f, -0.1f}, .high = {0.1f, 0.1f, 0.1f}};
    ammonia.mass = 57500.0f;
    const auto liquids = tank();
    simulation::CarCargo large(&liquids, tank_size, 68000.0f), little(&liquids, tank_size, 40700.0f);
    check(large.place_objects(ammonia, 0, 57500.0f, 1, 0, simulation::CargoPlacement::center, true, &why) == 1, "57.5 t into a tank of 68: " + why);
    check(little.place_objects(ammonia, 0, 57500.0f, 1, 0, simulation::CargoPlacement::center, true, &why) == 0 && little.empty(), "not into one of 40.7");
}

// Water poured before the limit was known: a save's, a placement's, what an
// older openRTS sends.
void loaded_over_it() {
    const auto description = tank();
    simulation::CarCargo before(&description, tank_size);
    check(near(before.move_bulk(kind("water"), 90.71f), 90.71f), "90.7 t of water poured without the limit");
    auto kept = net::placement_loads(net::placement_cargo(before.loads()));
    check(kept && kept->size() == 1, "kept as a placement keeps it");
    if (!kept) return;
    simulation::CarCargo car(&description, tank_size, 68000.0f);
    car.restore(std::move(*kept));
    check(near(car.load_mass(), 90710.0f, 1.0f) && near(car.bulk_volume(), 90.71f), "nothing of it lost");
    check(near(car.fill_percent(), 90.71f / 68.0f * 100.0f, 0.1f), "133 %: over its limit");
    check(car.space_for(kind("water")) == 0.0f && car.move_bulk(kind("water"), 5.0f) == 0.0f, "nothing more goes in");
    check(industry::next_action(car, kinds, Action::load) == Action::unload, "it is loaded");
    auto water = rack("water");
    check(fill(water, car) < 5 && water.state() == PickupState::done && near(car.load_mass(), 90710.0f, 1.0f), "a rack leaves it as it is");
    // Drained under the limit, it is filled to it.
    (void)water.toggle(true);
    std::vector<simulation::PickupCar> at{{.cargo = &car, .area = 0, .in_reach = true}};
    for (int i = 0; i < 30; ++i) (void)water.step(1.0f, at);
    check(near(car.load_mass(), 60710.0f, 10.0f), "drained: " + std::to_string(car.load_mass()));
    auto again = rack("water");
    (void)fill(again, car);
    check(again.state() == PickupState::done && near(car.load_mass(), 68000.0f, 1.0f), "and filled to 68 t");

    simulation::CarCargo made(&description, tank_size, 68000.0f);
    const auto load = made.take_consist_load({.mass = 90000.0f, .volume = 90.0f, .cargo_type = "water"}, kinds, {});
    check(load && near(made.load_mass(), 90000.0f, 1.0f), "a consist's own load over it: kept, as RTS weighs it");
}

// The installation's cars whose limit is their pair's.
void content(const std::string& root_text) {
    core::Vfs vfs;
    const auto root = core::utf8_path(root_text);
    core::mount_installation(vfs, root, core::load_installation_config(root));
    const auto descriptions = formats::load_cargo_descriptions(vfs);
    std::size_t listed = 0;
    for (const auto& folder : vfs.list(*core::VirtualPath::parse("TRAINS/TRAINSET"))) {
        if (!folder.directory) continue;
        const std::string folder_name(folder.path.filename());
        for (const auto& entry : vfs.list(folder.path)) {
            const std::string file(entry.path.filename());
            if (entry.directory || file.size() < 6 || core::fold_case(file.substr(file.size() - 5)) != core::fold_case("e.wag")) continue;
            const auto* description = descriptions.find(file);
            if (!description || description->maximum_weight > 0.0f) continue;
            const auto name = file.substr(0, file.size() - 4);
            const auto car = formats::load_wagon(vfs, folder_name, name, false);
            if (!car.ok()) continue;
            const simulation::CarCargo cargo(description, {car.width, car.height, car.length}, car.pair_load);
            const float limit = cargo.mass_limit();
            if (limit <= 0.0f) continue;
            ++listed;
            std::printf("  %s/%s: %.1f t, %.1f t in %.1f m3\n", folder_name.c_str(), name.c_str(), car.mass / 1000.0f, limit / 1000.0f, cargo.room());
            check(limit >= car.mass * 0.5f && limit <= car.mass * 5.0f, name + ": a load of a full car");
        }
    }
    std::printf("%zu cars limited by their loaded pair\n", listed);
    const std::vector<std::pair<std::string, float>> known{{"RTSFr_Tanker/rzFr_Tanker-0007e", 68000.0f}, {"zdsFr_Tanker/zdsFr_Tanker-0003e", 40700.0f}, {"zdsFr_Tanker/zdsFr_Tanker-0006e", 22700.0f}};
    for (const auto& [car, limit] : known) {
        const auto slash = car.find('/');
        const auto folder = car.substr(0, slash), name = car.substr(slash + 1);
        if (!vfs.exists(formats::wagon_path(folder, name, false))) continue;
        const auto read = formats::load_wagon(vfs, folder, name, false);
        check(near(read.pair_load, limit, 1.0f), car + ": " + std::to_string(read.pair_load));
    }
}

} // namespace

int main(int argc, char* argv[]) {
    core::Utf8CommandLine command_line(argc, argv);
    if (argc > 1) {
        content(argv[1]);
    } else {
        names_and_loads();
        files();
        tank_at_a_rack();
        which_limit();
        loaded_over_it();
    }
    if (failures == 0) std::cout << "loaded pair: ok\n";
    return failures == 0 ? 0 : 1;
}
