.SUFFIXES:

ifeq ($(strip $(PSL1GHT)),)
$(error "Configure PSL1GHT no seu ambiente. export PSL1GHT=<caminho>")
endif

include $(PSL1GHT)/ppu_rules

TARGET      := eco_do_abismo_ps3
BUILD       := build
SOURCE      := source
TITLE       := ECO DO ABISMO
APPID       := ECOD00001
CONTENTID   := UP0001-ECOD00001_00-0000000000000001

CFLAGS      := -O2 -Wall $(MACHDEP) $(INCLUDE)
LDFLAGS     := $(MACHDEP) -Wl,-Map,$(notdir $@).map
LIBS        := -lrsx -lgcm_sys -lio -lsysutil -lm

CFILES      := $(foreach dir,$(SOURCE),$(wildcard $(dir)/*.c))
OFILES      := $(addprefix $(BUILD)/,$(notdir $(CFILES:.c=.o)))

$(TARGET).pkg: $(TARGET).self
	$(MAKE_PACKAGE) -n $(CONTENTID) $(BUILD)/pkg $@

$(TARGET).self: $(TARGET).elf
	$(FSELF) $< $@

$(TARGET).elf: $(OFILES)
	$(CC) $(LDFLAGS) $(OFILES) $(LIBPATHS) $(LIBS) -o $@

$(BUILD)/%.o: $(SOURCE)/%.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD) $(TARGET).elf $(TARGET).self $(TARGET).pkg
