
SRCS := md_exchange_t.cpp

TARGET := libwindHigh.a

WIND_HIGHVER := v2654-20140211.1

DEPS := ../ploutus
INCS := $(WIND_HIGHVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,libTDFAPI_v2.7.so)

$(BUILD)/%.so: $(WIND_HIGHVER)/lib/%.so
	@echo copying $@
	@cp $< $@
