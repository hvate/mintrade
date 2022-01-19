SRCS := td_exchange_t.cpp

TARGET := libwind.a

WINDVER := v2.5.17

DEPS := ../ploutus
INCS := $(WINDVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,libfixapi_x64.so)

$(BUILD)/%.so: $(WINDVER)/lib/%.so
	@echo copying $@
	@cp $< $@
