/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <cli.h>
#include <si0_mmap.h>

#include <mod_einj.h>
#include <mod_einj_ras_720ae_gic.h>

#include <fwk_macros.h>
#include <fwk_status.h>

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

/*
 * Records 1 - 8 are supported by the injection tool and by FVP
 * Records 9 - 10 are not supported by FVP (Current value in reg GICD_TYPER:bit
 *17 - LPIS = 0) Records 13 - 24 are not supported by FVP (Current value in reg
 *GICR_TYPER:bit 0 & bit 1 - PLPIS and VLPIS = 0)
 *
 * Component  Subcomponent  Type  Injected path     Record
 * 0          1             0     GICD SPI CE       ERR1
 * 0          1             1     GICD SPI UE       ERR2
 * 0          0             0     GICD SGI CE       ERR3
 * 0          0             1     GICD SGI UE       ERR4
 * 0          3             0     GICD TGT_SPI CE   ERR5
 * 0          3             1     GICD TGT_SPI UE   ERR6
 * 0          2             0     GICR PPI CE       ERR7
 * 0          2             1     GICR PPI UE       ERR8
 */

/*
 * Register mapping is based on
 * https://developer.arm.com/documentation/102666/0201/Programmers-model-for-GIC-720AE/Register-map-pages?lang=en
 */
struct gict_err_record_regs {
    FWK_R uint64_t ERRXFR;
    FWK_RW uint64_t ERRXCTLR;
    FWK_RW uint64_t ERRXSTATUS;
    FWK_RW uint64_t ERRXADDR;
    FWK_RW uint64_t ERRXMISC0;
    FWK_RW uint64_t ERRXMISC1;
    FWK_R uint8_t reserved[0x10];
};

struct gict_injection_regs {
    struct gict_err_record_regs ERR[64];
    FWK_R uint8_t
        RESERVED0[0xE000 - (64 * sizeof(struct gict_err_record_regs))];
    FWK_R uint64_t ERRGSR;
    FWK_R uint8_t RESERVED1[0x7F8];
    FWK_RW uint64_t ERRIRQCR0;
    FWK_RW uint64_t ERRIRQCR1;
};

struct gicd_injection_regs {
    FWK_R uint8_t RESERVED0[0x124];
    FWK_R uint32_t ISENABLER9;
    FWK_R uint8_t RESERVED1[0xFC];
    FWK_R uint32_t ISPENDR9;
    FWK_R uint8_t RESERVED2[0xE7D8];
    FWK_RW uint64_t ERRINSR[16];
};

struct gicr_errinsr_regs {
    FWK_R uint8_t RESERVED0[0x1F010];
    FWK_RW uint64_t ERRINSR;
};

struct gits_errinsr_regs {
    FWK_R uint8_t RESERVED0[0xC000];
    FWK_RW uint64_t C_ERRINSR;
    FWK_RW uint64_t D_ERRINSR;
    FWK_RW uint64_t V_ERRINSR;
};

struct einj_gic_cli_params {
    int32_t component;
    int32_t subcomponent;
    int32_t error_type;
    int32_t iterations;
    bool scope_ap;
};

enum einj_gic_component {
    EINJ_GIC_COMPONENT_GICD = 0,
    EINJ_GIC_COMPONENT_GICR = 1,
    EINJ_GIC_COMPONENT_GITS_C = 2,
    EINJ_GIC_COMPONENT_GITS_D = 3,
    EINJ_GIC_COMPONENT_GITS_V = 4,
};

enum einj_gic_subcomponent {
    EINJ_GIC_SUBCOMPONENT_SGI = 0,
    EINJ_GIC_SUBCOMPONENT_SPI = 1,
    EINJ_GIC_SUBCOMPONENT_PPI = 2,
    EINJ_GIC_SUBCOMPONENT_TGT_SPI = 3,
};

/*
 * Injection payload fields:
 * CE sets Valid and ERRINS1VALID with ERRINS1LOC = 0.
 * UE also sets ERRINS2VALID with ERRINS2LOC = 2 to flip both bits.
 */
#define GIC_CE_INJECT_VALUE 0x8000000000008000ULL
#define GIC_UE_INJECT_VALUE 0x8000000080028000ULL

#define EINJ_DELAY_LOOP_COUNT  12000000U
#define GIC_PAGE_GICT_OFFSET   0x20000U
#define GIC_PAGE_GITS_OFFSET   0x40000U
#define GICT_MISC0_COUNT_SHIFT 32U
#define GICT_MISC0_COUNT_MASK  0xFFULL
#define GICT_MISC0_OVERFLOW    FWK_BIT_64(40)

static int32_t inject_gicd_errinsr(
    const struct einj_gic_cli_params params,
    uint32_t errinsr_idx,
    bool uncorrectable);

static int32_t inject_gicr_errinsr(
    const struct einj_gic_cli_params params,
    bool uncorrectable);

static int32_t inject_gits_errinsr(
    const struct einj_gic_cli_params params,
    bool uncorrectable);

static int32_t dispatch_gicd_injection(
    const struct einj_gic_cli_params params,
    bool uncorrectable);

static int parse_int(const char *str);

static int32_t validate_cli_params(const struct einj_gic_cli_params *params);

static void mod_einj_gic_delay(void);

static const char gic_help[] =
    "\nGIC-specific arguments:\n"
    "    -comp <n>         GICD family (0), GICR (1), GITS Collection (2),\n"
    "                      GITS Device (3), GITS Event (4)\n"
    "    -subcomp <n>      For -comp 0 only: SGI (0), SPI (1), PPI (2),\n"
    "                      TGT_SPI (3)\n"
    "    -scope <si|ap>    si (default), ap\n"
    "    -type <n>         correctable (0), uncorrectable (1)\n"
    "    -iterations <n>   number of times to inject the same error,\n"
    "                      default 1\n"
    "\n"
    "GIC examples:\n"
    "    einj -ip gic -comp 0 -subcomp 1 -type 0\n"
    "    einj -ip gic -comp 0 -subcomp 2 -type 1\n"
    "    einj -ip gic -scope ap -comp 0 -subcomp 3 -type 1\n"
    "    einj -ip gic -scope ap -comp 3 -type 1\n";

const struct einj_ip_ctx gic_einj_ip_ctx = {
    .name = "gic",
    .help = gic_help,
    .parse_cli = mod_einj_gic_parse_cli,
    .inject = mod_einj_gic_inject,
};

static struct einj_gic_cli_params params;

int32_t mod_einj_gic_parse_cli(int32_t argc, char **argv)
{
    memset(&params, -1, sizeof(params));

    params.iterations = 1;
    params.scope_ap = false;

    for (int32_t idx = 0; idx < argc; idx++) {
        if ((idx + 1) >= argc) {
            cli_printf(NONE, "Missing value for %s\n", argv[idx]);
            return FWK_E_PARAM;
        }

        if (strcmp(argv[idx], "-comp") == 0) {
            params.component = parse_int(argv[++idx]);
            if (params.component == -1) {
                cli_printf(NONE, "Failed to parse comp param");
                return FWK_E_PARAM;
            }
        } else if (strcmp(argv[idx], "-scope") == 0) {
            ++idx;
            if (strncmp(argv[idx], "ap", strlen("ap")) == 0)
                params.scope_ap = true;
            else if (strncmp(argv[idx], "si", strlen("si")) == 0)
                params.scope_ap = false;
            else {
                cli_printf(NONE, "Failed to parse scope param");
                return FWK_E_PARAM;
            }
        } else if (strcmp(argv[idx], "-subcomp") == 0) {
            params.subcomponent = parse_int(argv[++idx]);
            if (params.subcomponent == -1) {
                cli_printf(NONE, "Failed to parse subcomponent param");
                return FWK_E_PARAM;
            }
        } else if (strcmp(argv[idx], "-type") == 0) {
            params.error_type = parse_int(argv[++idx]);
            if (params.error_type == -1) {
                cli_printf(NONE, "Failed to parse error_type param");
                return FWK_E_PARAM;
            }
        } else if (strcmp(argv[idx], "-iterations") == 0) {
            params.iterations = parse_int(argv[++idx]);
            if (params.iterations == -1) {
                cli_printf(NONE, "Failed to parse iterations param");
                return FWK_E_PARAM;
            }

            if (params.iterations == 0) {
                cli_printf(NONE, "provided 0 iterations");
                return FWK_E_PARAM;
            }
        } else {
            cli_printf(NONE, "Unknown argument: %s\n", argv[idx]);
            return FWK_E_PARAM;
        }
    }

    return validate_cli_params(&params);
}

int32_t mod_einj_gic_inject(void)
{
    int32_t iteration;
    int32_t status;

    bool uncorrectable = (params.error_type != 0);

    for (iteration = 0; iteration < params.iterations; ++iteration) {
        switch (params.component) {
        case EINJ_GIC_COMPONENT_GICD:
            status = dispatch_gicd_injection(params, uncorrectable);
            break;
        case EINJ_GIC_COMPONENT_GICR:
            status = inject_gicr_errinsr(params, uncorrectable);
            break;
        case EINJ_GIC_COMPONENT_GITS_C:
        case EINJ_GIC_COMPONENT_GITS_D:
        case EINJ_GIC_COMPONENT_GITS_V:
            status = inject_gits_errinsr(params, uncorrectable);
            break;
        default:
            return FWK_E_PARAM;
        }

        if (status != FWK_SUCCESS) {
            cli_printf(
                NONE,
                "Injection failed at iteration %d: %d\n",
                iteration + 1,
                status);
            return status;
        }

        if (params.iterations > 1) {
            cli_printf(NONE, "%sIteration %d\n", MOD_NAME_EINJ, iteration + 1);
        }

        if ((iteration + 1) < params.iterations) {
            mod_einj_gic_delay();
        }
    }

    return FWK_SUCCESS;
}

static void mod_einj_gic_delay(void)
{
    volatile uint32_t count;

    for (count = 0U; count < EINJ_DELAY_LOOP_COUNT; ++count) {
        __asm__ volatile("nop");
    }
}

static int32_t validate_cli_params(const struct einj_gic_cli_params *params)
{
    if (params == NULL) {
        return FWK_E_PARAM;
    }

    if (params->scope_ap == false) {
        if ((params->component == EINJ_GIC_COMPONENT_GITS_C) ||
            (params->component == EINJ_GIC_COMPONENT_GITS_D) ||
            (params->component == EINJ_GIC_COMPONENT_GITS_V)) {
            cli_printf(NONE, "GITS is not supported for SI GIC\n");
            return FWK_E_PARAM;
        }

        if (params->iterations > 1) {
            cli_printf(NONE, "iterations param is not supported for SI GIC\n");
            return FWK_E_PARAM;
        }
    }

    if ((params->component < EINJ_GIC_COMPONENT_GICD) ||
        (params->component > EINJ_GIC_COMPONENT_GITS_V)) {
        cli_printf(NONE, "Invalid -comp value: %d\n", params->component);
        return FWK_E_PARAM;
    }

    if ((params->error_type != 0) && (params->error_type != 1)) {
        cli_printf(NONE, "Invalid -type value: %d\n", params->error_type);
        return FWK_E_PARAM;
    }

    if (params->iterations <= 0) {
        cli_printf(NONE, "Invalid -iterations value: %d\n", params->iterations);
        return FWK_E_PARAM;
    }

    if (params->component == EINJ_GIC_COMPONENT_GICD) {
        if ((params->subcomponent < EINJ_GIC_SUBCOMPONENT_SGI) ||
            (params->subcomponent > EINJ_GIC_SUBCOMPONENT_TGT_SPI)) {
            cli_printf(
                NONE,
                "Invalid -subcomp value %d for comp %d\n",
                params->subcomponent,
                params->component);
            return FWK_E_PARAM;
        }
    } else if (params->subcomponent != -1) {
        cli_printf(
            NONE,
            "Argument -subcomp is only valid with comp %d\n",
            EINJ_GIC_COMPONENT_GICD);
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

static int32_t dispatch_gicd_injection(
    const struct einj_gic_cli_params params,
    bool uncorrectable)
{
    switch (params.subcomponent) {
    case EINJ_GIC_SUBCOMPONENT_SGI:
        return inject_gicd_errinsr(
            params, EINJ_GIC_SUBCOMPONENT_SGI, uncorrectable);
    case EINJ_GIC_SUBCOMPONENT_SPI:
        return inject_gicd_errinsr(
            params, EINJ_GIC_SUBCOMPONENT_SPI, uncorrectable);
    case EINJ_GIC_SUBCOMPONENT_PPI:
        return inject_gicr_errinsr(params, uncorrectable);
    case EINJ_GIC_SUBCOMPONENT_TGT_SPI:
        return inject_gicd_errinsr(
            params, EINJ_GIC_SUBCOMPONENT_TGT_SPI, uncorrectable);
    default:
        return FWK_E_PARAM;
    }
}

static int32_t inject_gicd_errinsr(
    const struct einj_gic_cli_params params,
    uint32_t errinsr_idx,
    bool uncorrectable)
{
    struct gicd_injection_regs *gicd_regs =
        (struct gicd_injection_regs
             *)(params.scope_ap ? AP_GICD_BASE_VIEW0 : SI0_GICD_BASE);

    if (errinsr_idx >= FWK_ARRAY_SIZE(gicd_regs->ERRINSR)) {
        return FWK_E_RANGE;
    }

    /* set to 0 before injection - this is mostly needed when injecting more
     * then once */
    gicd_regs->ERRINSR[errinsr_idx] = 0x00;

    mod_einj_gic_delay();

    gicd_regs->ERRINSR[errinsr_idx] =
        (uncorrectable == true) ? GIC_UE_INJECT_VALUE : GIC_CE_INJECT_VALUE;

    return FWK_SUCCESS;
}

static int32_t inject_gicr_errinsr(
    const struct einj_gic_cli_params params,
    bool uncorrectable)
{
    struct gicr_errinsr_regs *gicr_regs =
        (struct gicr_errinsr_regs
             *)(params.scope_ap ? AP_GICR_BASE_VIEW0_0_0 : SI0_GICR_BASE);

    gicr_regs->ERRINSR = 0x00;

    mod_einj_gic_delay();

    gicr_regs->ERRINSR =
        (uncorrectable == true) ? GIC_UE_INJECT_VALUE : GIC_CE_INJECT_VALUE;

    return FWK_SUCCESS;
}

static int32_t inject_gits_errinsr(
    const struct einj_gic_cli_params params,
    bool uncorrectable)
{
    uint64_t inject_value;
    volatile uint64_t *errinsr;
    struct gits_errinsr_regs *gits_regs =
        (struct gits_errinsr_regs *)(AP_GICD_BASE_VIEW0 + GIC_PAGE_GITS_OFFSET);

    inject_value =
        (uncorrectable == true) ? GIC_UE_INJECT_VALUE : GIC_CE_INJECT_VALUE;
    switch (params.component) {
    case EINJ_GIC_COMPONENT_GITS_C:
        errinsr = &gits_regs->C_ERRINSR;
        break;
    case EINJ_GIC_COMPONENT_GITS_D:
        errinsr = &gits_regs->D_ERRINSR;
        break;
    case EINJ_GIC_COMPONENT_GITS_V:
        errinsr = &gits_regs->V_ERRINSR;
        break;
    default:
        return FWK_E_PARAM;
    }

    *errinsr = 0x00;

    mod_einj_gic_delay();

    *errinsr = inject_value;

    return FWK_SUCCESS;
}

static int parse_int(const char *str)
{
    char *endptr;
    long value;

    errno = 0;
    value = strtol(str, &endptr, 10);

    if (str == endptr) {
        return -1; /* no digits found */
    }

    if (*endptr != '\0') {
        return -1; /* extra trailing characters */
    }

    if ((errno == ERANGE) || (value < INT_MIN) || (value > INT_MAX)) {
        return -1; /* out of range */
    }

    return value;
}
