/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MOD_RAS_HANDLER_H
#define MOD_RAS_HANDLER_H

#include <mod_fmu.h>

#include <fwk_id.h>
#include <fwk_interrupt.h>
#include <fwk_module_idx.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*!
 * \addtogroup GroupPLATFORMModule PLATFORM Product Modules
 * \{
 */

/*!
 * \defgroup GroupRASHandlerService Apollo QVP RAS Handler Service
 *
 * \details A service to initialize the Apollo QVP FFH handling.
 *
 * \{
 */

/*!
 * \brief Platform RAS IPs types.
 */
enum ras_ip_type {
    TYPE_CPU_IP = 1,
    TYPE_GIC_IP,
    TYPE_CMN_IP,
};

enum mod_ras_desc_type {
    MOD_RAS_DESC_TYPE_ISR = 0,
    MOD_RAS_DESC_TYPE_NOTIFICATION,
};

enum mod_ras_api_idx {
    MOD_RAS_API_IDX_SNAPSHOT = 0,
    MOD_RAS_API_IDX_COUNT,
};

enum mod_ras_start_mode {
    MOD_RAS_START_MODE_IMMEDIATE,
    MOD_RAS_START_MODE_ON_EVENT,
};

enum mod_ras_event_type {
    MOD_RAS_EVENT_POWER_ON,
    MOD_RAS_EVENT_FAULT,
    MOD_RAS_EVENT_COUNT,
};

/* forward type declarations */
struct ras_context;
struct mod_ras_desc;
struct mod_ras_isr_desc;
struct mod_fmu_ras_notification_desc;
struct mod_fmu_fault_notification_params;
struct mod_ssu_sys_register_api;

typedef void *mod_ras_handle;
typedef const void *event_params;

/* type definition for the ISR descriptor init function */
typedef mod_ras_handle (*init_handler_func)(
    const struct mod_ras_desc *desc,
    const struct ras_context *ras_ctx);

/* type definition for the ISR descriptor start function */
typedef int32_t (*start_handler_func)(const mod_ras_handle handle);

/* type definition for the interrupt handler function */
typedef int32_t (*intr_handler_func)(const struct mod_ras_isr_desc *desc);

/* type definition for fmu fault notification function */
typedef int32_t (*fmu_notification_handler_func)(
    mod_ras_handle handle,
    const enum mod_ras_event_type,
    const event_params params);
/* type definition for fmu fault snapshot function */
typedef int32_t (*fmu_notification_snapshot_func)(
    mod_ras_handle handle,
    bool *proc_in_progress);

struct mod_ras_config {
    fwk_id_t ssu_sys_elem_id;
};

struct mod_ras_cpu_isr_config {
    /*! PE Numbers for CPU based RAS, default should be NULL */
    const unsigned int *pe_ids;
    /*! Number of PEs */
    unsigned int pe_count;
    /*! Error record base addresses */
    const uintptr_t *err_records_base;
    /*! Number of error records */
    unsigned int err_record_count;
    /*! PPU base addresses */
    const uintptr_t *ppu_base;
    /*! Number of PPUs */
    unsigned int ppu_count;
};

struct mod_ras_gic_isr_config {
    /*! GIC base address */
    uintptr_t base;
};

/*!
 * \brief Platform interupts descriptions acts as a dictionary to classify RAS
 *  interrupts to various IPs, and assign interrupt handlers.
 */
struct mod_ras_isr_desc {
    /*! Interrupt number*/
    unsigned int interrupt_no;
    /*! Interrupt Trigger Type */
    unsigned int interrupt_trigger_type;
    /*! Interrupt Priority */
    unsigned int interrupt_priority;
    /*! RAS IP type */
    enum ras_ip_type ip_type;
    /*! Interrupt handler function */
    intr_handler_func intr_func;
    /*! Init function */
    init_handler_func init_func;
    /*! start function */
    start_handler_func start_func;
    /*! Handle */
    mod_ras_handle ras_handle;
    /*! IP-specific ISR configuration */
    union {
        struct mod_ras_cpu_isr_config cpu;
        struct mod_ras_gic_isr_config gic;
    };
};

struct mod_fmu_ras_notification_desc {
    /*! Device index, an index into the element array */
    uint8_t device_idx;
    /*! Sub-node index, the meaning of which is FMU-specific - Critical */
    uint16_t node_ce_idx;
    /*! Sub-node index, the meaning of which is FMU-specific - Non Critical*/
    uint16_t node_nce_idx;
    /*! Safety mechanism index, the possible values of which are FMU-specific */
    uint8_t sm_idx;
    /*! Notification handler function */
    fmu_notification_handler_func notify_func;
    /*! Snapshot and status clear function */
    fmu_notification_snapshot_func snapshot_func;
    /*! Init function */
    init_handler_func init_func;
    /*! start function */
    start_handler_func start_func;
    /*! Handle */
    mod_ras_handle ras_handle;
    /*! start mode */
    enum mod_ras_start_mode start_mode;
    /*! Base address of the GICT registers (AP/SI) */
    uintptr_t base;
};

struct mod_ras_desc {
    enum mod_ras_desc_type type;
    union {
        struct mod_ras_isr_desc isr_desc;
        struct mod_fmu_ras_notification_desc notify_desc;
    };
};

/*!
 * \brief RAS context configuration.
 */
struct ras_context {
    /*! RAS descriptors for interrupt and notification based sources */
    struct mod_ras_desc *descriptors;
    /*! Number of descriptors */
    unsigned int desc_count;
    /*! RAS module configuration */
    const struct mod_ras_config *ras_config;
    /*! SSU API context */
    struct mod_ssu_sys_register_api *ssu_sys_reg_api_ctx;
    /*! CMN Cyprus RAS API context */
    const struct mod_cmn_cyprus_ras_api *cmn_ras_api;
};

typedef int32_t (*fmu_fault_notify_func)(
    const struct mod_fmu_ras_notification_desc *desc);

struct mod_ras_api {
    int32_t (*take_snapshot_and_clear_status)(
        struct mod_fmu_fault_notification_params *params,
        bool *proc_in_progress);
};

/*!
 * \}
 */

#endif /* MOD_RAS_HANDLER_H */
