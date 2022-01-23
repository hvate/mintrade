
SRCS := md_exchange_t.cpp

TARGET := liboes.a

MDSVER := v0.15.5.4-20180222

DEPS := ../ploutus
INCS := $(MDSVER)/include ..
#LIBS := boost_system boost_filesystem

include ../rules.mak

target: $(addprefix $(BUILD)/,liboes_api.so)

$(BUILD)/%.so: $(MDSVER)/lib/%.so
	@echo copying $@
	@cp $< $@
