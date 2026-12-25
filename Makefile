# Super Cat Bros. for PSP. Use ./build.sh, which creates gen/ and data/ from your APK first.
GEN ?= gen
TARGET = SuperCat
GENOBJ = $(patsubst $(GEN)/%.cpp,$(OBJ)/%.o,$(wildcard $(GEN)/*.cpp))
OBJ ?= obj
OBJS = $(GENOBJ) $(OBJ)/rt_core.o $(OBJ)/rt_star.o $(OBJ)/game_glue.o $(OBJ)/input.o $(OBJ)/plat_psp.o
CXXFLAGS = -std=gnu++17 -O2 -G0 -w -ffast-math -fno-finite-math-only -fno-strict-aliasing -fsingle-precision-constant -I$(GEN) -Isrc $(EXTRA)
LIBS = -lpspgu -lpspge -lpspdisplay -lpspctrl -lpspaudio -lpspmp3 -lpsputility -lpsppower -lpsprtc -lstdc++ -lm
LDFLAGS = -Wl,--gc-sections
BUILD_PRX = 1
PSP_FW_VERSION = 660
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Super Cat Bros.
ifneq ($(wildcard ICON0.PNG),)
PSP_EBOOT_ICON = ICON0.PNG
endif
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
$(OBJ)/%.o: $(GEN)/%.cpp $(GEN)/gen.h $(GEN)/cids.h src/rt.h src/platform.h
	@mkdir -p $(OBJ); echo "  $<"; $(CXX) $(CXXFLAGS) -c $< -o $@
$(OBJ)/%.o: src/%.cpp src/rt.h src/platform.h src/glue.h src/input.h $(GEN)/gen.h
	@mkdir -p $(OBJ); echo "  $<"; $(CXX) $(CXXFLAGS) -c $< -o $@
