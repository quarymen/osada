CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Isrc
ifeq ($(shell uname -s),Darwin)
    CXX = clang++
    PLATFORM = src/platform_mac.mm
    CXXFLAGS += -Wno-deprecated-declarations
    LDLIBS = -framework Cocoa -framework OpenGL
else
    PLATFORM = src/platform_sdl.cpp
    CPPFLAGS += $(shell pkg-config --cflags sdl2 SDL2_ttf gl)
    LDLIBS = $(shell pkg-config --libs sdl2 SDL2_ttf gl)
endif

zone-engine: src/main.cpp $(PLATFORM) $(wildcard src/*.hpp)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) src/main.cpp $(PLATFORM) -o $@ $(LDFLAGS) $(LDLIBS)

clean:
	rm -f zone-engine

.PHONY: clean
