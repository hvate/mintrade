
SRCS := md_exchange_t.cpp

TARGET := libremd.a

REMDVER := v1.0

DEPS := ../ploutus
INCS := $(REMDVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,libremd_api.so)

$(BUILD)/%.so: $(REMDVER)/lib/%.so
	@echo copying $@
	@cp $< $@
