# SNOVA v3.1 recommended parameter sets at PQCLAB-SNOVA/SNOVA bad3360 (2026-12-13).
include ../../../bench-common/flags.mk
CC      ?= cc
BUILD    = build
SRC      = ref/src

# Upstream's default build (ref/src/Makefile without OPT): the fastest of GFNI
# (SNOVA_OPT=21, snova_gfni.c), AVX2 (SNOVA_OPT=20, snova_avx2.c) and portable OPT
# (SNOVA_OPT=10, snova_opt.c) that -march=native enables, decided the same way upstream
# does: from the compiler's predefined macros. GFNI and AVX2 use symmetric_avx2.c.
# The optimised code has precomputed tables (ref/src/abq/) for the nine recommended sets
# only; the alternative sets of spec Table 6 are timed in bench/schemes/snova_alt.
CPU_MACROS := $(shell $(CC) $(BENCH_CFLAGS) -dM -E -x c /dev/null 2>/dev/null)
ifneq ($(and $(findstring __GFNI__,$(CPU_MACROS)),$(findstring __AVX2__,$(CPU_MACROS))),)
SNOVA_IMPL := 21
SRCS := $(SRC)/snova_gfni.c $(SRC)/symmetric_avx2.c
else ifneq ($(findstring __AVX2__,$(CPU_MACROS)),)
SNOVA_IMPL := 20
SRCS := $(SRC)/snova_avx2.c $(SRC)/symmetric_avx2.c
else
SNOVA_IMPL := 10
SRCS := $(SRC)/snova_opt.c $(SRC)/symmetric.c
endif
SRCS += $(SRC)/sign.c $(SRC)/aes.c
# rng.c excluded — shim provides randombytes via getrandom().

BASE_CFLAGS := -std=c11 -Wall -Wextra -Wno-unused-parameter \
               -Wno-sign-compare -DSNOVA_OPT=$(SNOVA_IMPL) $(BENCH_CFLAGS) -fPIC

PARAMS := \
    snova_i_k   snova_i_b   snova_i_s   \
    snova_iii_k snova_iii_b snova_iii_s \
    snova_v_k   snova_v_b   snova_v_s

SOS        := $(addprefix $(BUILD)/, $(addsuffix .so, $(PARAMS)))
SHIM_FILES := $(addsuffix _shim.c, $(PARAMS))

# Per-variant SNOVA parameter flags (v, o, q, l, r, m1); m2 is derived as o*l*r.
pf_snova_i_k   := -DSNOVA_v=29 -DSNOVA_o=3 -DSNOVA_q=16 -DSNOVA_l=4 -DSNOVA_r=8 -DSNOVA_m1=5 -DSNOVA_NAME=SNOVA_I_K
pf_snova_i_b   := -DSNOVA_v=27 -DSNOVA_o=4 -DSNOVA_q=16 -DSNOVA_l=4 -DSNOVA_r=6 -DSNOVA_m1=5 -DSNOVA_NAME=SNOVA_I_B
pf_snova_i_s   := -DSNOVA_v=27 -DSNOVA_o=5 -DSNOVA_q=16 -DSNOVA_l=4 -DSNOVA_r=4 -DSNOVA_m1=5 -DSNOVA_NAME=SNOVA_I_S
pf_snova_iii_k := -DSNOVA_v=38 -DSNOVA_o=4 -DSNOVA_q=16 -DSNOVA_l=4 -DSNOVA_r=8 -DSNOVA_m1=7 -DSNOVA_NAME=SNOVA_III_K
pf_snova_iii_b := -DSNOVA_v=38 -DSNOVA_o=5 -DSNOVA_q=16 -DSNOVA_l=4 -DSNOVA_r=6 -DSNOVA_m1=7 -DSNOVA_NAME=SNOVA_III_B
pf_snova_iii_s := -DSNOVA_v=38 -DSNOVA_o=6 -DSNOVA_q=16 -DSNOVA_l=4 -DSNOVA_r=5 -DSNOVA_m1=7 -DSNOVA_NAME=SNOVA_III_S
pf_snova_v_k   := -DSNOVA_v=40 -DSNOVA_o=4 -DSNOVA_q=16 -DSNOVA_l=5 -DSNOVA_r=8 -DSNOVA_m1=6 -DSNOVA_NAME=SNOVA_V_K
pf_snova_v_b   := -DSNOVA_v=40 -DSNOVA_o=5 -DSNOVA_q=16 -DSNOVA_l=5 -DSNOVA_r=6 -DSNOVA_m1=6 -DSNOVA_NAME=SNOVA_V_B
pf_snova_v_s   := -DSNOVA_v=40 -DSNOVA_o=6 -DSNOVA_q=16 -DSNOVA_l=5 -DSNOVA_r=5 -DSNOVA_m1=6 -DSNOVA_NAME=SNOVA_V_S

.PHONY: all clean check_ref

all: check_ref $(SHIM_FILES) $(SOS)
	@echo "SNOVA: SNOVA_OPT=$(SNOVA_IMPL) ($(firstword $(SRCS)))"

check_ref:
	@if [ ! -f $(SRC)/snova.h ]; then \
	    echo "ERROR: bench/schemes/snova/ref/ not populated." >&2; \
	    echo "Run: git submodule update --init bench/schemes/snova/ref" >&2; \
	    exit 1; \
	fi

$(SHIM_FILES): shim_template.c params.tsv
	python3 ../../gen_shims.py shim_template.c params.tsv .

$(BUILD):
	mkdir -p $@

# ---------------------------------------------------------------------------
# Rule template — instantiated once per param set via $(eval $(call ...))
# ---------------------------------------------------------------------------
# $(1) = param name

define SNOVA_RULES

srcs_$(1)   := $(SRCS)
base_$(1)   := $(BASE_CFLAGS)
cflags_$(1) := $$(base_$(1)) $(pf_$(1)) -I$(SRC) -I$(SRC)/abq
objs_$(1)   := $$(patsubst $(SRC)/%.c,$(BUILD)/$(1)/%.o,$$(srcs_$(1)))
lib_$(1)    := $(BUILD)/$(1)/libsnova.a

$(BUILD)/$(1):
	mkdir -p $$@

$$(objs_$(1)): $(BUILD)/$(1)/%.o : $(SRC)/%.c | $(BUILD)/$(1)
	$$(CC) $$(cflags_$(1)) -c $$< -o $$@

$$(lib_$(1)): $$(objs_$(1)) | $(BUILD)/$(1)
	ar rcs $$@ $$^

$(BUILD)/$(1).so: $(1)_shim.c $$(lib_$(1)) | $(BUILD)
	$$(CC) $$(cflags_$(1)) -shared $$< $$(lib_$(1)) -o $$@

endef

$(foreach P,$(PARAMS),$(eval $(call SNOVA_RULES,$(P))))

clean:
	rm -rf $(BUILD)
	rm -f $(SHIM_FILES)
