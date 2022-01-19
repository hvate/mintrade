
TARGET := ploutus.done
include targets.mak
VERSION = 3.7.0a0
TARGET_PATH := $(BUILD)/ploutus
PY_PATH := python/scripts/

_PRTPY := $(addsuffix _pb2.py,$(basename $(notdir ($(wildcard ploutus/protobuf/*.proto)))))
SRC_PRTPY := $(addprefix ploutus/$(BUILD)/scripts/protobuf,$(_PRTPY))

CMODLIB := $(TARGET_PATH)/libc_mod.so
MALIBS := $(addprefix $(TARGET_PATH)/,libmaCliApi.so libmaMktData.so libxsdk.so libObjects.so libencrypt.so)
CTPLIBS := $(addprefix $(TARGET_PATH)/,thostmduserapi_se.so thosttraderapi_se.so LinuxDataCollect.so libLinuxDataCollect.so libthosttraderapi20190715.so)
XTPLIBS := $(addprefix $(TARGET_PATH)/,libxtpquoteapiD.so libxtptraderapiD.so)
WINDLIBS := $(addprefix $(TARGET_PATH)/,libfixapi_x64.so)
WIND_HIGHLIBS :=$(addprefix $(TARGET_PATH)/,libTDFAPI_v2.7.so)
OESLIBS :=$(addprefix $(TARGET_PATH)/,liboes_api.so)
SIPUILIBS :=$(addprefix $(TARGET_PATH)/,libsipui2x64.so)
REMDLIBS :=$(addprefix $(TARGET_PATH)/,libremd_api.so)
HXMDLIBS :=$(addprefix $(TARGET_PATH)/,libhxmd_api.so)
GXMDLIBS :=$(addprefix $(TARGET_PATH)/,libgxmd_api.so)
GXL2PLIBS :=$(addprefix $(TARGET_PATH)/,libcffexl2_api.so)
USTPL2PLIBS :=$(addprefix $(TARGET_PATH)/,libustpl2_api.so)
DCEL2LIBS :=$(addprefix $(TARGET_PATH)/,libdcel2_api.so)
OESCAPLIBS :=$(addprefix $(TARGET_PATH)/,liboescap_api.so)
DFITCLIBS := $(addprefix $(TARGET_PATH)/,libDFITCMdApi_EN.so libDFITCTraderApi_EN.so libx1_dfitc_api.so liblevel2Api.so)
REMLIBS := $(addprefix $(TARGET_PATH)/,libEESQuoteApi.so libEESTraderApi.so)
USTPLIBS := $(addprefix $(TARGET_PATH)/,libUSTPmduserapi.so libUSTPtraderapi.so)
HTJSLIBS := $(addprefix $(TARGET_PATH)/,libHTmduserSHFE.so)
_rwildcard = $(foreach d,$(wildcard $1*),$(call _rwildcard,$d/,$2) $(filter $(subst *,%,$2),$d))

PYS := $(addprefix $(TARGET_PATH)/,$(patsubst $(PY_PATH)%,%,$(call _rwildcard,python/scripts/,*.py)))
PRTPY := $(addprefix $(TARGET_PATH)/protobuf/,$(_PRTPY))

$(BUILD)/$(TARGET): $(DFITCLIBS) $(HTJSLIBS) $(USTPLIBS) $(REMLIBS) $(OESLIBS) $(SIPUILIBS) $(REMDLIBS) $(HXMDLIBS) $(GXMDLIBS) $(GXL2PLIBS) $(USTPL2LIBS) $(OESCAPLIBS) $(DCEL2LIBS) $(WIND_HIGHLIBS) $(WINDLIBS) $(XTPLIBS) $(MALIBS) $(CTPLIBS) $(CMODLIB) $(PYS) $(PRTPY) $(TARGET_PATH)/ver.py
	@echo complete $(dir $@)
	@touch $@

htjs/$(BUILD)/%.so:| htjs;
ustp/$(BUILD)/%.so:| ustp;
wind/$(BUILD)/%.so:| wind;
wind_high/$(BUILD)/%.so:| wind_high;
oes/$(BUILD)/%.so:| oes;
sipui/$(BUILD)/%.so:| sipui;
remd/$(BUILD)/%.so:| remd;
hxmd/$(BUILD)/%.so:| hxmd;
gxmd/$(BUILD)/%.so:| gxmd;
gxl2p/$(BUILD)/%.so:| gxl2p;
ustpl2p/$(BUILD)/%.so:| gxl2p;
dcel2/$(BUILD)/%.so:| dcel2;
oescap/$(BUILD)/%.so:| oescap;
rem/$(BUILD)/%.so:| rem;
xtp/$(BUILD)/%.so:| xtp;
ctp/$(BUILD)/%.so:| ctp;
ma/$(BUILD)/%.so:| ma;
dfitc/$(BUILD)/%.so:| dfitc;
python/$(BUILD)/%.so:| cmod;

$(SRC_PRTPY):| ploutus;

$(HTJSLIBS): $(TARGET_PATH)/%.so : htjs/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(USTPLIBS): $(TARGET_PATH)/%.so : ustp/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(DFITCLIBS): $(TARGET_PATH)/%.so : dfitc/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(WINDLIBS): $(TARGET_PATH)/%.so : wind/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(OESLIBS): $(TARGET_PATH)/%.so : oes/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(SIPUILIBS): $(TARGET_PATH)/%.so : sipui/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(REMDLIBS): $(TARGET_PATH)/%.so : remd/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(HXMDLIBS): $(TARGET_PATH)/%.so : hxmd/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(GXMDLIBS): $(TARGET_PATH)/%.so : gxmd/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(DCEL2LIBS): $(TARGET_PATH)/%.so : dcel2/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(GXL2PLIBS): $(TARGET_PATH)/%.so : gxl2p/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(USTPL2PLIBS): $(TARGET_PATH)/%.so : ustpl2p/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(OESCAPLIBS): $(TARGET_PATH)/%.so : oescap/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(WIND_HIGHLIBS): $(TARGET_PATH)/%.so : wind_high/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(REMLIBS): $(TARGET_PATH)/%.so : rem/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(XTPLIBS): $(TARGET_PATH)/%.so : xtp/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(CTPLIBS): $(TARGET_PATH)/%.so : ctp/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(MALIBS): $(TARGET_PATH)/%.so : ma/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(CMODLIB): $(TARGET_PATH)/%.so : python/$(BUILD)/%.so | $(TARGET_PATH)
	@echo copying $@
	@cp $< $@
$(PYS) : $(TARGET_PATH)/%.py: $(PY_PATH)/%.py | $(TARGET_PATH)
	@echo copying $@
	@mkdir -p $(dir $@)
	@cp $< $@
$(TARGET_PATH)/ver.py:
	@echo generating $@
	@echo "VERSION = '$(VERSION).`git show-ref --head --hash=7 | head -n 1`'" > $@

$(PRTPY): $(TARGET_PATH)/protobuf/%: ploutus/$(BUILD)/scripts/protobuf/% | $(TARGET_PATH)
	@echo copying $@
	@mkdir -p $(dir $@)
	@cp $< $@
	@touch $(dir $@)/__init__.py

$(TARGET_PATH):
	@echo doing mkdir $@
	@mkdir -p $@

$(BUILD)/setup.py: python/setup.py | $(TARGET_PATH)
	@cp $< $(BUILD)

$(BUILD)/dist : $(BUILD)/setup.py
	@echo setting up bdist to $@
	@rm -rf $@
	@cd $(BUILD); python setup.py bdist_rpm --force-arch x86_64

cleanall: clean
	@make -C ploutus clean
	@make -C dfitc clean
	@make -C ustp clean
	@make -C rem clean
	@make -C xtp clean
	@make -C ctp clean
	@make -C ma clean
	@make -C python clean
	@make -C zmq clean
	@make -C amqp clean
	@make -C htjs clean
	@make -C gva clean
	@make -C wind clean
	@make -C wind_high clean
	@make -C oes clean
	@make -C sipui clean
	@make -C remd clean
	@make -C hxmd clean
	@make -C gxmd clean
	@make -C gxl2p clean
	@make -C ustpl2p clean
	@make -C dcel2 clean
	@make -C oescap clean

cmod: gva htjs ustp dfitc rem wind oes sipui remd hxmd gxmd gxl2p ustpl2 dcel2 oescap wind_high xtp ma ctp zmq amqp ploutus
	@make -C python DEBUG=$(DEBUG)

rem: ploutus
	@make -C $@ DEBUG=$(DEBUG)

xtp: ploutus
	@make -C $@ DEBUG=$(DEBUG)

ma: ploutus
	@make -C $@ DEBUG=$(DEBUG)

ctp: ploutus
	@make -C $@ DEBUG=$(DEBUG)

ustp: ploutus
	@make -C $@ DEBUG=$(DEBUG)

htjs: ploutus
	@make -C $@ DEBUG=$(DEBUG)

wind: ploutus
	@make -C $@ DEBUG=$(DEBUG)

wind_high: ploutus
	@make -C $@ DEBUG=$(DEBUG)

oes: ploutus
	@make -C $@ DEBUG=$(DEBUG)

sipui: ploutus
	@make -C $@ DEBUG=$(DEBUG)

remd: ploutus
	@make -C $@ DEBUG=$(DEBUG)

hxmd: ploutus
	@make -C $@ DEBUG=$(DEBUG)

gxmd: ploutus
	@make -C $@ DEBUG=$(DEBUG)

gxl2p: ploutus
	@make -C $@ DEBUG=$(DEBUG)

ustpl2p: ploutus
	@make -C $@ DEBUG=$(DEBUG)

dce12: ploutus
	@make -C $@ DEBUG=$(DEBUG)

oescap: ploutus
	@make -C $@ DEBUG=$(DEBUG)

gva: ploutus
	@make -C $@ DEBUG=$(DEBUG)

zmq: ploutus
	@make -C $@ DEBUG=$(DEBUG)

amqp: ploutus
	@make -C $@ DEBUG=$(DEBUG)

dfitc: ploutus
	@make -C $@ DEBUG=$(DEBUG)


ploutus:
	@make -C $@ DEBUG=$(DEBUG)

.PHONY: cleanall cmod dfitc wind oes wind_high rem xtp ma remd hxmd gxmd gxl2p ustpl2 dcel2 oescap ctp ustp ploutus zmq amqp gva htjs $(TARGET_PATH)/ver.py

