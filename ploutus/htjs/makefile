SRCS := md_exchange_t.cpp

TARGET := libhtjs.a
HTJSVER := v2.0

DEPS := ../ploutus
INCS := $(HTJSVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,libHTmduserSHFE.so)

$(BUILD)/%.so: $(HTJSVER)/lib/%.so
	@echo copying $@
	@cp $< $@
