include ../../../bench-common/flags.mk
CC     ?= cc
BUILD   = build

# CryptoLabInc/SMAUG-T v1.2.0 (the KpqC final code) ships its sources only as
# SMAUG-T.zip in the repository. Unpack it under build/ and compile the portable
# C reference implementation (the release has no AVX2 code), one .so per mode.
ZIP     = ref/SMAUG-T.zip
SRC     = $(BUILD)/src/SMAUG-T-1.2.0/reference_implementation
UNPACKED = $(BUILD)/src/.unpacked

CFLAGS := -Wall -Wextra $(BENCH_CFLAGS) -fPIC

SETS  = smaugt1 smaugt3 smaugt5 timer
SHIM_FILES := $(addsuffix _shim.c, $(SETS))

SRC_NAMES = cbd.c ciphertext.c dg.c hash.c hwt.c indcpa.c kem.c key.c pack.c \
            packring.c poly.c toomcook.c verify.c randombytes.c fips202.c
SRCS = $(addprefix $(SRC)/src/, $(SRC_NAMES))

.PHONY: all clean
all: $(SHIM_FILES) $(addprefix $(BUILD)/, $(addsuffix .so, $(SETS)))

$(SHIM_FILES): shim_template.c params.tsv
	python3 ../../gen_shims.py shim_template.c params.tsv .

$(UNPACKED): $(ZIP)
	rm -rf $(BUILD)/src
	mkdir -p $(BUILD)/src
	unzip -q $(ZIP) -x '__MACOSX/*' -d $(BUILD)/src
	touch $@

# combo: $(1)=scheme name (smaugt1)  $(2)=upstream mode (SMAUGT_MODE1)
# The namespace prefix gives each mode's API the symbols <scheme>_keypair etc.,
# which the shim (params.tsv column ns) re-exports as crypto_kem_*.
define combo
$$(BUILD)/$(1).so: $(1)_shim.c $(UNPACKED) ../../scheme.h
	$$(CC) $$(CFLAGS) -DSMAUGT_CONFIG_MODE=$(2) \
	    -DSMAUGT_CONFIG_NAMESPACE_PREFIX_MODE=$(1)_ -I$(SRC)/include \
	    -shared -o $$@ $(1)_shim.c $(SRCS)
endef

$(eval $(call combo,smaugt1,SMAUGT_MODE1))
$(eval $(call combo,smaugt3,SMAUGT_MODE3))
$(eval $(call combo,smaugt5,SMAUGT_MODE5))
$(eval $(call combo,timer,SMAUGT_MODET))

clean:
	rm -rf $(BUILD)
	rm -f $(SHIM_FILES)
