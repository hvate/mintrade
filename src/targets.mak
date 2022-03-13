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
	$(warning 'target of installers 2')

dist: $(BUILD)/$(DIST)
	$(warning 'target of dist 4')

$(BUILD)/$(DIST): $(BUILD)/$(TARGET)
	$(warning 'target of $(BUILD)/$(DIST)')

release_dist:
	$(warning 'target of release_dist 3')
	@echo building release installer of $(TARGET)
	@make -j $(JOBS) dist

debug_dist:
	$(warning 'target of debug_dist 3')
	@echo building debug installer of $(TARGET)
	@make -j $(JOBS) dist DEBUG=1
	
clean:
	$(warning 'target of clean 1')
	@echo cleaning build of $(TARGET)
	@rm -rf build

ut: debug
	@make -C ut debug
	@./ut/build/debug/ut

.PHONY: all clean release debug target installers release_dist debug_dist dist ut
