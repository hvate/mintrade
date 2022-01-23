
SRCS := md_exchange_t.cpp

TARGET := libsipui.a

SIPUIVER := sipui_20190118

DEPS := ../ploutus
INCS := $(SIPUIVER)/include ..
#LIBS := boost_system boost_filesystem

include ../rules.mak

target: $(addprefix $(BUILD)/,libsipui2x64.so)

$(BUILD)/%.so: $(SIPUIVER)/lib/%.so
	@echo copying $@
	@cp $< $@
