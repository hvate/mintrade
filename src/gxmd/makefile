SRCS := md_exchange_t.cpp

TARGET := libgxmd.a

REMDVER := v0.1

DEPS := ../ploutus
INCS := $(REMDVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,libgxmd_api.so)

$(BUILD)/%.so: $(REMDVER)/lib/%.so
	@echo copying $@
	@cp $< $@
