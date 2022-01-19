SRCS := \
	md_exchange_t.cpp \
	td_exchange_t.cpp

TARGET := libxtp.a
XTPVER := v1.1.12.7

DEPS := ../ploutus
INCS := $(XTPVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,libxtpquoteapiD.so libxtptraderapiD.so)

$(BUILD)/%.so: $(XTPVER)/lib/%.so
	@echo copying $@
	@cp $< $@
