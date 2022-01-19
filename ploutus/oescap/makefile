SRCS := md_exchange_t.cpp

TARGET := liboescap.a

OESVER := v0.1

DEPS := ../ploutus
INCS := $(OESVER)/include ..
#LIBS := boost_system boost_filesystem

include ../rules.mak

target: $(addprefix $(BUILD)/,liboescap_api.so)

$(BUILD)/%.so: $(OESVER)/lib/%.so
	@echo copying $@
	@cp $< $@
