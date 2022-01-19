SRCS := \
	md_exchange_t.cpp \
	td_exchange_t.cpp

TARGET := libctp.a
CTPVER := v6.3.15
RH := rh

DEPS := ../ploutus
INCS := $(CTPVER)/include ..

include ../rules.mak

target: $(addprefix $(BUILD)/,thostmduserapi_se.so thosttraderapi_se.so LinuxDataCollect.so)

$(BUILD)/%.so: $(CTPVER)/lib/%.so
	@echo copying $@ from $<
	@cp $< $@

target: $(addprefix $(BUILD)/,libLinuxDataCollect.so libthosttraderapi20190715.so)

$(BUILD)/libLinuxDataCollect.so: $(RH)/libLinuxDataCollect.so
	@echo copying $@ from rh $<
	@cp $< $@
$(BUILD)/libthosttraderapi20190715.so: $(RH)/libthosttraderapi20190715.so
	@echo copying $@ from rh $<
	@cp $< $@
