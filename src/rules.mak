_CPUS := $(shell cat /proc/cpuinfo | grep processor | wc -l)
_FREEMEM := $(shell free -m | awk 'NR == 2 {printf "%s", $$4*1000 }')
_GCCS := $(shell echo $$(( $(_FREEMEM) / 300000 ))) # 300M memory for one gcc compiler process
JOBS := $(shell if [ $(_CPUS) -lt $(_GCCS) ]; then echo $(_CPUS); else echo $(_GCCS); fi)

ifeq ($(JOBS),0)
	JOBS := 1
endif
NODEPS ?= true

_MAKEPATH :=$(dir $(lastword $(MAKEFILE_LIST)))
include $(_MAKEPATH)targets.mak

ifeq ($(suffix $(TARGET)),.a)
	_STATICLIB := 1
else ifeq ($(suffix $(TARGET)),.so)
	_DYNAMICLIB := 1
else
	_PROGRAM := 1
endif

INCS ?=
DEFS += BOOST_NO_AUTO_PTR BOOST_DATE_TIME_POSIX_TIME_STD_CONFIG

_DEFOPTS := $(addprefix -D,$(DEFS))
_INCOPTS := $(addprefix -I,$(INCS) $(BUILD) $(addsuffix /$(BUILD),$(DEPS)))

_CCOPTS := -pthread $(if $(DEBUG),-g --coverage,-O3) \
	$(if $(_PROGRAM),,-fPIC) -pedantic -Wall -Wno-unused-local-typedefs -Wno-long-long -Wno-unused-variable \
	-std=c++14 $(_INCOPTS) $(_DEFOPTS)

_LIBOPTS := \
	-pthread \
	$(if $(DEBUG),--coverage,) \
	$(addprefix -L,$(LIBPATHS)) \
	$(addsuffix /$(BUILD),$(addprefix -L,$(DEPS))) \
	$(foreach lib,$(LIBS),$(addprefix -l$(if $(suffix $(lib)),:,),$(lib)))

_DEP_BUILDS := $(foreach dep,$(DEPS),$(wildcard $(dep)/$(BUILD)/*))

_OBJS := $(SRCS:.cpp=.o)
_OBJS := $(_OBJS:.proto=.pb.o)
_OBJS := $(addprefix $(BUILD)/,$(_OBJS:.cpp=.o))
_DEPS := $(filter-out %.pb.d,$(_OBJS:.o=.d))
_GENS := $(filter %.h,$(_OBJS:.pb.o=.pb.h)) $(filter %.cc,$(_OBJS:.pb.o=.pb.cc))

.SECONDARY: $(_GENS)
.PHONY: codegen

codegen: $(_GENS)

%.pb.h: %.pb.cc
	@echo protobufing $@ $<
	@touch $@

%.pb.o: %.pb.cc
	@echo compiling $@
	@g++ $(_CCOPTS) -c $< -o $@

$(BUILD)/%.pb.cc: %.proto
	@mkdir -p $(dir $@)
	@protoc --cpp_out=$(BUILD) $<

$(BUILD)/%.o: %.cpp $(BUILD)/%.d
	@echo compiling $@
	@mkdir -p $(dir $@)
	@g++ $(_CCOPTS) -c $< -o $@

$(BUILD)/%.d: %.cpp | codegen
	@echo generating $@
	@mkdir -p $(dir $@)
	@g++ $(_CCOPTS) -MF"$@" -MG -MM -MP -MT"$@" -MT"$(@:.d=.o)" "$<"

$(BUILD)/$(TARGET): $(_OBJS) $(_DEP_BUILDS)
	@echo linking $@

ifdef _STATICLIB
	@ar rcs $@ $(_OBJS)
else ifdef _DYNAMICLIB
	@g++ -Wl,-rpath=./ -shared -o $@ $(_OBJS) $(_LIBOPTS)
else
	@g++ -o $@ $(_OBJS) $(_LIBOPTS)
endif

ifeq ($(NODEPS),false)
-include $(_DEPS)
endif
