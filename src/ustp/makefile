SRCS := \
	md_exchange_t.cpp \
	td_exchange_t.cpp

TARGET := libustp.a
USTPVER := v2.00-P01

DEPS := ../ploutus
INCS := $(USTPVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,libUSTPmduserapi.so libUSTPtraderapi.so)

$(BUILD)/%.so: $(USTPVER)/lib/%.so
	@echo copying $@
	@cp $< $@
