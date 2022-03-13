SRCS := \
	md_exchange_t.cpp

TARGET := libma.a
MAVER := v2.6

DEPS := ../ploutus
INCS := $(MAVER)/include $(MAVER)/include/c++ ..

DEFS += OS_IS_LINUX

include ../rules.mak

target: $(addprefix $(BUILD)/,libmaCliApi.so libmaMktData.so libmaTradeApi.so libxsdk.so libObjects.so libencrypt.so)

$(BUILD)/libma%.so: $(MAVER)/lib/libma%.so
	@echo copying $@
	@cp $< $@

$(BUILD)/libxsdk.so: $(MAVER)/lib/libxsdk.so
	@echo copying $@
	@cp $< $@

$(BUILD)/libObjects.so: $(MAVER)/lib/libObjects.so
	@echo copying $@
	@cp $< $@

$(BUILD)/libencrypt.so: $(MAVER)/lib/libencrypt.so
	@echo copying $@
	@cp $< $@