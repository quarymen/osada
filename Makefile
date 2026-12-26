CXX = clang++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Isrc
LDFLAGS = -framework Cocoa -framework OpenGL

zone-engine: src/main.cpp src/house.hpp src/character.hpp src/tank.hpp src/launcher.hpp src/destruction.hpp src/equipment.hpp src/platform_mac.mm src/engine.hpp src/model.hpp src/math.hpp src/texture.hpp src/platform.hpp src/soldier.hpp src/soldier_ai.hpp src/soldier_motion.hpp src/soldier_nav.hpp src/soldier_model.hpp src/field_gun.hpp src/field_gun_engine.hpp
	$(CXX) $(CXXFLAGS) src/main.cpp src/platform_mac.mm -o zone-engine $(LDFLAGS)

clean:
	rm -f zone-engine

.PHONY: clean
