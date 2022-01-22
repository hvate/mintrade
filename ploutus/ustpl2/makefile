SRCS := md_exchange_t.cpp

TARGET := libustpl2.a

REMDVER := v0.1

DEPS := ../ploutus
INCS := $(REMDVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,libustpl2_api.so)

$(BUILD)/%.so: $(REMDVER)/lib/%.so
	@echo copying $@
	@cp $< $@
