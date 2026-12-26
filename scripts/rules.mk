# What to build and from what. Run through build.sh, which sets BIN (the compiler's folder) and HOOK (MinHook's folder).
SHELL := sh
OBJ := out/obj
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Werror -Imod/src -isystem $(HOOK)/include
LINK = $(BIN)/x86_64-w64-mingw32-clang++.exe -static
LIBS := -lversion

# These need the running game. Everything else in mod/src is pure: it goes into rg.a, and a program takes from it only what it uses.
game := mod/src/main.cpp mod/src/dev_payload.cpp mod/src/plugin.cpp mod/src/game/game_ui.cpp
all := $(wildcard mod/src/*.cpp mod/src/*/*.cpp)
pure := $(filter-out $(game),$(all))
testing := $(wildcard tests/*.cpp)
tooling := $(wildcard tools/*.cpp)
objects = $(patsubst %,$(OBJ)/%.o,$(1))
minhook := $(patsubst %,$(OBJ)/minhook/%.o,buffer hook trampoline hde/hde64)
inside := $(call objects,$(filter mod/src/plugin.cpp mod/src/game/game_ui.cpp,$(all))) $(minhook)

.PHONY: tests mod tools FORCE
tests: out/tests.exe
mod: $(if $(wildcard mod/src/main.cpp),out/RestlessGambler.asi) $(if $(wildcard mod/src/dev_payload.cpp),out/RestlessGambler-dev.dll)
tools: $(patsubst tools/%.cpp,out/%.exe,$(tooling))

out/tests.exe: $(call objects,$(testing)) $(minhook) $(OBJ)/rg.a $(OBJ)/sources
	echo "link $@"
	$(LINK) $(filter %.o %.a,$^) $(LIBS) -o $@

# Without --exclude-all-symbols a library with no dllexport exports every function in it. Those marked dllexport stay.
out/RestlessGambler.asi: $(OBJ)/mod/src/main.cpp.o
out/RestlessGambler-dev.dll: $(OBJ)/mod/src/dev_payload.cpp.o
out/RestlessGambler.asi out/RestlessGambler-dev.dll: $(inside) $(OBJ)/rg.a $(OBJ)/sources
	echo "link $@"
	$(LINK) -shared -s -Wl,--exclude-all-symbols $(filter %.o,$^) $(OBJ)/rg.a $(LIBS) -o $@

# A tool may have main or wmain.
$(patsubst tools/%.cpp,out/%.exe,$(tooling)): out/%.exe: $(OBJ)/tools/%.cpp.o $(OBJ)/rg.a
	echo "link $@"
	$(LINK) $(if $(shell grep -lw wmain tools/$*.cpp),-municode) $^ $(LIBS) -o $@

$(OBJ)/rg.a: $(call objects,$(pure)) $(OBJ)/sources
	rm -f $@
	$(BIN)/llvm-ar.exe rcs $@ $(filter %.o,$^)

# Changes only when a source file is added or removed, so that nothing stays linked after its source is gone.
$(OBJ)/sources: FORCE
	mkdir -p $(OBJ)
	echo '$(sort $(all) $(testing))' | cmp -s - $@ || echo '$(sort $(all) $(testing))' > $@

$(OBJ)/%.cpp.o: %.cpp scripts/rules.mk
	echo "$<"
	mkdir -p $(@D)
	$(BIN)/x86_64-w64-mingw32-clang++.exe $(CXXFLAGS) -MMD -MP -c $< -o $@

# Here the optimizer must not make a jump of an ordinary call: the test is that takeOrPass leaves by a jump without its help.
$(OBJ)/tests/hook_test.cpp.o: CXXFLAGS += -fno-optimize-sibling-calls

$(OBJ)/minhook/%.o: $(HOOK)/src/%.c
	mkdir -p $(@D)
	$(BIN)/x86_64-w64-mingw32-clang.exe -O2 -I$(HOOK)/include -c $< -o $@

.SECONDARY:
-include $(patsubst %,$(OBJ)/%.d,$(all) $(testing) $(tooling))
