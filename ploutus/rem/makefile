SRCS := \
	td_exchange_t.cpp \
	md_exchange_t.cpp

TARGET := librem.a
#REMVER := v1.0.1.34
REMVER := v2.0.3.51

DEPS := ../ploutus
INCS := $(REMVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,libEESQuoteApi.so libEESTraderApi.so)

$(BUILD)/%.so: $(REMVER)/lib/%.so
	@echo copying $@
	@cp $< $@
