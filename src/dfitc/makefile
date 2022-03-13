SRCS := \
	md_exchange_t.cpp \
	l2md_exchange_t.cpp \
	x1td_exchange_t.cpp

TARGET := libdfitc.a
DFITCVER := v1.4.1.5
X1FITCVER := x1v1.5.0.11
L2FITCVER := l2v1.1.5.1

DEPS := ../ploutus
INCS := $(L2FITCVER)/include $(DFITCVER)/include $(X1FITCVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,liblevel2Api.so libDFITCMdApi_EN.so libDFITCTraderApi_EN.so libx1_dfitc_api.so)

$(BUILD)/libDFITC%.so: $(DFITCVER)/lib/libDFITC%.so
	@echo copying $@
	@cp $< $@

$(BUILD)/libx1%.so: $(X1FITCVER)/lib/libx1%.so
	@echo copying $@
	@cp $< $@

$(BUILD)/liblevel2%.so: $(L2FITCVER)/lib/liblevel2%.so
	@echo copying $@
	@cp $< $@
