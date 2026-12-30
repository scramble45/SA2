CXX ?= g++
WIN ?= x86_64-w64-mingw32
FLAGS = -std=c++17 -O2 -Wall -Wextra -Iserver
SHARED = server/bomb_sites.hpp server/awards.hpp server/catalog.hpp server/shared.hpp server/net.hpp
PHYSICS_BUILD = tools/physics/build.sh tools/physics/CMakeLists.txt tools/linux_glibc.hpp
PHYSICS_LIBS = -lBulletDynamics -lBulletCollision -lLinearMath
BULLET = -isystem build/bullet/source/src -Lbuild/bullet $(PHYSICS_LIBS)
CLIENT = client/main.cpp client/articulation.hpp client/combat_hud.hpp client/footsteps.hpp server/hit_nodes.hpp client/grenades.hpp client/presentation.hpp client/connection.hpp client/master.hpp client/menu.hpp client/lobby_chat.hpp client/loadout.hpp client/match_menu.hpp client/preview.hpp client/pose.hpp client/locomotion.hpp client/particles.hpp client/water.hpp client/weapon_fx.hpp client/laser.hpp client/fractures.hpp client/blast_mesh.hpp client/metal_trails.hpp client/light_volume.hpp client/actor_lights.hpp client/optics.hpp client/materials.hpp client/dynamics.hpp client/view.hpp client/blood.hpp client/impact.hpp client/blast_decals.hpp client/bullet_decals.hpp client/sprite.hpp client/ragdoll.hpp client/render.hpp client/options.hpp client/hud.hpp client/sound.hpp
SERVER = server/main.cpp server/bomb_round.hpp server/hit_nodes.hpp client/locomotion.hpp client/pose.hpp client/dynamics.hpp client/ragdoll.hpp server/grenade.hpp server/match.hpp server/lobby.hpp
.PHONY: all native windows data check
all: native windows
native: build/master.cfg build/sa2-server build/sa2-client
windows: build/master.cfg build/sa2-server.exe build/sa2-client.exe build/SDL2.dll build/libwinpthread-1.dll
build:
	mkdir -p build
build/master.cfg: | build
	cp -n master.example.cfg $@
build/bullet/ready: $(PHYSICS_BUILD) | build
	bash tools/physics/build.sh build/bullet $(CXX)
build/bullet-win/ready: $(PHYSICS_BUILD) | build
	bash tools/physics/build.sh build/bullet-win $(WIN)-g++
build/sa2-client: $(CLIENT) $(SHARED) build/bullet/ready | build
	$(CXX) $(FLAGS) $< -o $@ $$(sdl2-config --cflags --libs) -lGL -lcurl $(BULLET)
build/sa2-server: $(SERVER) $(SHARED) | build
	$(CXX) $(FLAGS) $< -o $@
build/sa2-client.exe: $(CLIENT) $(SHARED) tools/windows_tls.sh build/bullet-win/ready | build
	WIN_CXX=$(WIN)-g++ bash tools/windows_tls.sh $(FLAGS) $< -o $@ $$( $(WIN)-sdl2-config --cflags --libs ) -isystem build/bullet-win/source/src -Lbuild/bullet-win $(PHYSICS_LIBS) -lopengl32 -static-libgcc -static-libstdc++ -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic
build/sa2-server.exe: $(SERVER) $(SHARED) | build
	$(WIN)-g++ $(FLAGS) -static $< -o $@ -lws2_32
build/SA2-Startup-Check.exe: tools/stock_check.cpp server/net.hpp | build
	$(WIN)-g++ $(FLAGS) -static -s $< -o $@ -lws2_32 -lbcrypt
build/SDL2.dll: | build
	cp /usr/$(WIN)/bin/SDL2.dll $@
data:
	python3 tools/level.py --collision build/assets/warehouse.txt
	python3 tools/navigation.py
	python3 tools/warehouse.py
	python3 tools/models.py
	python3 tools/sfx.py
	python3 tools/legacy_audio.py
	python3 tools/callouts.py
	python3 tools/bomb_audio.py
	python3 tools/settings_evidence.py --environment build/assets/environment.txt
	python3 tools/light_volume.py
	python3 tools/weapon_fx.py
	python3 tools/bullet_decals.py
	python3 tools/ui.py
	python3 tools/menu.py
	python3 tools/menu_details.py
	python3 tools/inventory.py
	python3 tools/blood.py
	python3 tools/characters.py
	python3 tools/character_materials.py
	python3 tools/sidearms.py
	python3 tools/ak47.py
	python3 tools/precision.py
	python3 tools/trg21.py
	python3 tools/g400.py
	python3 tools/planted_model.py
	python3 tools/hand_signals.py
	python3 tools/secondary.py
	python3 tools/fire_poses.py
	python3 tools/preview_poses.py
	python3 tools/locomotion.py
	python3 tools/primaries.py
	python3 tools/melee.py
	python3 tools/hit_nodes.py --client
	python3 tools/dynamics.py
	python3 tools/ragdoll.py
	python3 tools/articulation.py
	python3 tools/loadout_audio.py
	python3 tools/radar.py
	python3 tools/preview_cameras.py
	python3 tools/map_art.py
	python3 tools/water.py
	python3 tools/optic_glass.py
	python3 tools/optic_probes.py
	python3 tools/particles.py
	python3 tools/map_collision.py
	python3 tools/penetration.py
	python3 tools/surfaces.py
	python3 tools/impact_surfaces.py
check: native fly.toml
	python3 tools/server_contract.py
	python3 tests/test_lighting.py
	python3 tests/test_fog_source.py
	python3 tests/test_particles.py
	python3 tests/test_weapon_fx.py
	python3 tests/test_light_volume.py
	python3 tests/test_optic_glass.py
	python3 tests/test_optic_probes.py
	$(CXX) $(FLAGS) -Iclient tests/light_volume.cpp -o build/test-light-volume
	cd build && ./test-light-volume
	python3 tests/test_blood.py
	python3 tests/placements.py
	python3 tests/test_map_collision.py
	$(MAKE) check-bomb-sites
	python3 tools/map_art.py --check
	$(MAKE) build/map-routes
	build/map-routes > build/map-coverage.json
	$(MAKE) check-movement
	$(CXX) $(FLAGS) -Iclient tests/presentation.cpp -o build/test-presentation
	build/test-presentation
	$(CXX) $(FLAGS) tests/lobby.cpp -o build/test-lobby
	build/test-lobby
	$(CXX) $(FLAGS) tests/loadout.cpp -o build/test-loadout
	build/test-loadout
	$(CXX) $(FLAGS) tests/grenade.cpp -o build/test-grenade
	build/test-grenade
	$(MAKE) build/routes
	build/routes
	$(CXX) $(FLAGS) tests/simulation.cpp -o build/test-match
	build/test-match
	python3 tests/test_models.py
	python3 tests/test_legacy_audio.py
	python3 tests/test_sidearms.py
	python3 tests/test_ak47.py
	python3 tests/test_primaries.py
	python3 tests/test_melee.py
	python3 tests/test_trg21.py
	python3 tests/test_hand_signals.py
	python3 tests/test_character_materials.py
	python3 tests/test_magnum.py
	python3 tests/test_kill_feed.py
	python3 tests/test_weapon_catalog.py
	python3 tests/test_secondary.py
	python3 tests/test_preview_poses.py
	python3 tests/test_locomotion.py
	python3 tests/test_hit_nodes.py
	$(CXX) $(FLAGS) -Iclient tests/locomotion.cpp -o build/test-locomotion
	cd build && ./test-locomotion
	python3 tests/test_rig.py
	$(CXX) $(FLAGS) -Iclient tests/settings.cpp -o build/test-settings $$(sdl2-config --cflags --libs)
	build/test-settings
	$(CXX) $(FLAGS) -Iclient tests/physics.cpp -o build/test-physics
	cd build && ./test-physics
	$(CXX) $(FLAGS) -Iclient tests/articulation.cpp -o build/test-articulation $(BULLET)
	cd build && ./test-articulation
	$(CXX) $(FLAGS) -Iclient tests/fractures.cpp -o build/test-fractures $$(sdl2-config --cflags --libs) -lGL
	build/test-fractures
	python3 tools/surfaces.py --check
	$(CXX) $(FLAGS) -Iclient tests/sound.cpp -o build/test-sound $$(sdl2-config --cflags --libs)
	cd build && ./test-sound
	python3 tests/network.py
	$(CXX) $(FLAGS) -Iclient tests/master.cpp -o build/test-master
	build/test-master
	python3 tests/launcher.py
build/libwinpthread-1.dll: | build
	cp /usr/$(WIN)/bin/libwinpthread-1.dll $@

.PHONY: image-data
image-data: build/server-static
	python3 tools/bomb_sites.py
	python3 tools/level.py --collision build/assets/warehouse.txt
	python3 tools/navigation.py
	python3 tools/map_collision.py
	python3 tools/penetration.py
	python3 tools/locomotion.py --family m_blue01 --family f_blue01
	python3 tools/hit_nodes.py
build/server-static: $(SERVER) $(SHARED) | build
	test "$$(uname -sm)" = "Linux x86_64"
	$(CXX) $(FLAGS) -static -s $< -o $@

.PHONY: gamefiles package-server
gamefiles:
	python3 tools/gamefiles.py
fly.toml:
	cp -n fly.example.toml $@
build/walk-links: tools/walk_links.cpp $(SERVER) $(SHARED) | build
	$(CXX) $(FLAGS) $< -o $@
build/map-routes: tests/map_routes.cpp $(SERVER) $(SHARED) | build
	$(CXX) $(FLAGS) $< -o $@
build/routes: tests/routes.cpp $(SERVER) $(SHARED) | build
	$(CXX) $(FLAGS) $< -o $@
package-server: build/server-static build/walk-links fly.toml
	python3 tools/package_server.py
.PHONY: check-hosting check-hit-nodes check-movement
check-movement: | build
	$(CXX) $(FLAGS) tests/ladders.cpp -o build/ladders
	build/ladders
	$(CXX) $(FLAGS) tests/movement.cpp -o build/test-movement
	build/test-movement
	$(CXX) $(FLAGS) tests/ledge_jumps.cpp -o build/test-ledge-jumps
	build/test-ledge-jumps
	$(CXX) $(FLAGS) tests/running_jumps.cpp -o build/test-running-jumps
	build/test-running-jumps
check-hit-nodes: | build
	$(CXX) $(FLAGS) tests/hit-nodes.cpp -o build/test-hit-nodes
	build/test-hit-nodes
check-hosting: package-server build/map-routes build/routes check-hit-nodes check-movement
	$(CXX) $(FLAGS) tests/arsenal.cpp -o build/test-arsenal
	build/test-arsenal
	$(CXX) $(FLAGS) tests/lobby.cpp -o build/test-lobby
	build/test-lobby
	$(CXX) $(FLAGS) tests/bomb_match.cpp -o build/test-bomb-match
	build/test-bomb-match
	$(CXX) $(FLAGS) tests/grenade.cpp -o build/test-grenade
	build/test-grenade
	python3 tests/hosting.py

build/test-visuals: tests/render-physics.cpp $(CLIENT) $(SHARED) build/bullet/ready | build
	$(CXX) $(FLAGS) -Iclient $< -o $@ $$(sdl2-config --cflags --libs) -lGL -lcurl $(BULLET)
.PHONY: check-render
build/test-lighting: tests/lighting.cpp $(CLIENT) $(SHARED) | build
	$(CXX) $(FLAGS) -Iclient $< -o $@ $$(sdl2-config --cflags --libs) -lGL
check-render: build/test-visuals build/test-lighting
	mkdir -p build/captures
	cd build && SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ./test-lighting
	cd build && SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ./test-visuals

.PHONY: check-bomb-sites
check-bomb-sites: | build
	python3 tests/test_bomb_round.py
	python3 tools/bomb_sites.py
	$(CXX) $(FLAGS) tests/bomb_sites.cpp -o build/test-bomb-sites
	build/test-bomb-sites
	$(CXX) $(FLAGS) tests/bomb_round.cpp -o build/test-bomb-round
	build/test-bomb-round
	$(CXX) $(FLAGS) tests/bomb_match.cpp -o build/test-bomb-match
	build/test-bomb-match
	$(MAKE) build/sa2-server
	python3 tests/bomb_network.py
