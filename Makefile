CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Isrc
CPPFLAGS += -Ithird_party/lua -Ithird_party/sol2/include
LUA_OBJECTS = $(patsubst third_party/lua/%.c,build/lua/%.o,$(wildcard third_party/lua/*.c))
GAME_SOURCES = src/main.cpp src/lua_host.cpp src/lua_world.cpp $(PLATFORM)
ifeq ($(shell uname -s),Darwin)
    CXX = clang++
    PLATFORM = src/platform_mac.mm
    CXXFLAGS += -Wno-deprecated-declarations
    LDLIBS = -framework Cocoa -framework OpenGL
else
    PLATFORM = src/platform_sdl.cpp
    CPPFLAGS += $(shell pkg-config --cflags sdl2 SDL2_ttf gl)
    LDLIBS = $(shell pkg-config --libs sdl2 SDL2_ttf gl) -ldl -lm
endif

zone-engine: $(GAME_SOURCES) $(wildcard src/*.hpp src/*.inl) $(LUA_OBJECTS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(GAME_SOURCES) $(LUA_OBJECTS) -o $@ $(LDFLAGS) $(LDLIBS)

build/lua/%.o: third_party/lua/%.c $(wildcard third_party/lua/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -O2 -c $< -o $@

clean:
	rm -f zone-engine $(LUA_OBJECTS)

.PHONY: clean
