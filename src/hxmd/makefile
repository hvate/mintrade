
SRCS := md_exchange_t.cpp

TARGET := libhxmd.a

REMDVER := v0.2

DEPS := ../ploutus
INCS := $(REMDVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,libhxmd_api.so)

$(BUILD)/%.so: $(REMDVER)/lib/%.so
	@echo copying $@
	@cp $< $@
