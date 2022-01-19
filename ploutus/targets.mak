JOBS ?= 1

BUILD := build/$(if $(DEBUG),debug,release)
DIST ?= dist

all: release debug

target: $(BUILD)/$(TARGET)

release:
	@echo building $@ $(TARGET)
	@make -j $(JOBS) target NODEPS:=false

debug:
	@echo building $@ $(TARGET)
	@make -j $(JOBS) target DEBUG:=1 NODEPS:=false

installers: release_dist debug_dist

dist: $(BUILD)/$(DIST)

$(BUILD)/$(DIST): $(BUILD)/$(TARGET)

release_dist:
	@echo building release installer of $(TARGET)
	@make -j $(JOBS) dist

debug_dist:
	@echo building debug installer of $(TARGET)
	@make -j $(JOBS) dist DEBUG=1
	
clean:
	@echo cleaning build of $(TARGET)
	@rm -rf build

ut: debug
	@make -C ut debug
	@./ut/build/debug/ut

.PHONY: all clean release debug target installers release_dist debug_dist dist ut
