/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     SCP Platform Support
 */

#ifndef MOD_SI0_PLATFORM_H
#define MOD_SI0_PLATFORM_H

#include <fwk_id.h>
#include <fwk_module_idx.h>

#include <stdint.h>
#include <stdbool.h>

#define WARM_RESET_MAX_RETRIES 10

/* Bit0 is typically used as "channel free" in SCMI shmem layouts.
 * TF-A css/scmi side is expecting that bit to be set when the channel is free.
 */
#define SCMI_SHMEM_CHAN_STAT_FREE (1U << 0)

/*!
 * \addtogroup GroupPLATFORMModule PLATFORM Product Modules
 * @{
 */

/*!
 * \defgroup GroupSI0Platform SI0 Platform Support
 * @{
 */

/*!
 * \brief Indices of the interfaces exposed by the module.
 */
enum mod_si0_platform_api_idx {
    /*! API index for the powerdown interface of SCMI module */
    MOD_SI0_PLATFORM_API_IDX_SCMI_POWER_DOWN,
    /*! API index for the driver interface of the SYSTEM POWER module */
    MOD_SI0_PLATFORM_API_IDX_SYSTEM_POWER_DRIVER,
    /*! Number of exposed interfaces */

    /*! Interface for Transport module */
    MOD_SCP_PLATFORM_API_IDX_TRANSPORT_SIGNAL,

    MOD_SI0_PLATFORM_API_IDX_VMCU_CONTROL,
    MOD_SI0_PLATFORM_API_COUNT
};

/*!
 * \brief Events used by platform system module.
 */
enum mod_si0_platform_event_idx {
    /*! Event requesting check for power domain OFF */
    MOD_SI0_PLATFORM_CHECK_PD_OFF,
    /*! Deferred AP watchdog recovery through the existing warm reset flow. */
    MOD_SI0_PLATFORM_AP_WATCHDOG,
    MOD_SI0_PLATFORM_RSE_RECOVERY_DONE,
    MOD_SI0_PLATFORM_WATCHDOG_REARM,

    /*! Event requesting AP recovery after an uncontainable CPU error. */
    MOD_SI0_PLATFORM_RAS_RECOVERY,

    /*! Event polling physical PPU state during RAS recovery. */
    MOD_SI0_PLATFORM_RAS_CHECK_PHYSICAL_OFF,

    /*! RSE warm-reset response received */
    MOD_SI0_PLATFORM_RSE_RESPONSE_RECEIVED,

    /*! RSE warm-reset response failed or timed out */
    MOD_SI0_PLATFORM_RSE_RESPONSE_FAILED,

    /*! Number of defined events */
    MOD_SI0_PLATFORM_CONTROL_POLL,
    MOD_SI0_PLATFORM_RSE_RECOVERY_POLL,
    MOD_SI0_PLATFORM_EVENT_COUNT
};

/*!
 * \brief Event to check all CPUs are powered off.
 */
static const fwk_id_t mod_si0_platform_event_check_ppu_off =
    FWK_ID_EVENT(FWK_MODULE_IDX_SI0_PLATFORM, MOD_SI0_PLATFORM_CHECK_PD_OFF);

/*! Event raised when the RSE warm-reset response is received. */
static const fwk_id_t mod_si0_platform_event_rse_response_received =
    FWK_ID_EVENT(
        FWK_MODULE_IDX_SI0_PLATFORM,
        MOD_SI0_PLATFORM_RSE_RESPONSE_RECEIVED);

/*! Event raised when the RSE warm-reset response fails or times out. */
static const fwk_id_t mod_si0_platform_event_rse_response_failed = FWK_ID_EVENT(
    FWK_MODULE_IDX_SI0_PLATFORM,
    MOD_SI0_PLATFORM_RSE_RESPONSE_FAILED);

/*!
 * \brief Notification indices.
 */
enum mod_si0_platform_notification_idx {
    /*! SI0 subsystem initialization completion notification */
    MOD_SI0_PLATFORM_NOTIFICATION_IDX_SUBSYS_INITIALIZED,

    /*! Number of notifications defined by the module */
    MOD_SI0_PLATFORM_NOTIFICATION_COUNT,
};

/*!
 * \brief Identifier for the
 * ::MOD_SI0_PLATFORM_NOTIFICATION_IDX_SUBSYS_INITIALIZED notification.
 */
static const fwk_id_t mod_si0_platform_notification_subsys_init =
    FWK_ID_NOTIFICATION_INIT(
        FWK_MODULE_IDX_SI0_PLATFORM,
        MOD_SI0_PLATFORM_NOTIFICATION_IDX_SUBSYS_INITIALIZED);

/* QVP AP-domain controls. COMPLETE means firmware boot release and IRQ rearm;
 * OS/PFDI recovery must be established independently by the caller. */
enum mod_si0_recovery_state {
    SI0_RECOVERY_IDLE, SI0_RECOVERY_PENDING, SI0_RECOVERY_OFF,
    SI0_RECOVERY_RELOAD, SI0_RECOVERY_BOOT, SI0_RECOVERY_COMPLETE,
    SI0_RECOVERY_FAILED,
};
enum mod_si0_ap_power_state {
    SI0_AP_RUN, SI0_AP_ARMED, SI0_AP_QUIESCING, SI0_AP_OFF,
    SI0_AP_WAKING, SI0_AP_FAILED,
};
struct mod_si0_vmcu_api {
    int (*recover)(void);
    unsigned int (*recovery_status)(void);
    int (*power_arm)(bool arm);
    unsigned int (*power_status)(void);
    int (*wake)(void);
};
/* Called only by the QVP SCMI policy for the trusted PSCI shutdown channel. */
int si0_vmcu_accept_shutdown(void);
int si0_prepare_core_off(unsigned int core_idx);

/*!
 * \brief List of isolated CPU MPIDs.
 */
struct mod_si0_platform_isolated_cpu_info {
    /*! Number of isolated CPUs */
    uint64_t isolated_cpu_count;

    /*!
     * MPID of Isolated CPUs represented as a list. Value of each MPID
     * specifies the affinity values as per by the MPIDR register format
     *    Bits 63:40 - should be zero
     *    Bits 39:32 - Affinity level 3
     *    Bits 31:24 - should be zero
     *    Bits 23:16 - Affinity level 2
     *    Bits 15:8  - Affinity level 1
     *    Bits 7:0   - Affinity level 0
     */
    uint64_t *isolated_cpu_mpid_list;
};

/*!
 * \brief Module configuration.
 */
struct mod_si0_platform_config {
    /*! AP watchdog WS1 architectural INTID; zero disables recovery. */
    unsigned int ap_watchdog_irq;
    /*! AP cores with configured PFDI monitoring, not physical PD slots. */
    unsigned int ap_pfdi_core_count;
    /*! MPID number of the CPU to be used as primary CPU */
    uint64_t primary_cpu_mpid;

    /*! List of isolated CPUs MPID. */
    struct mod_si0_platform_isolated_cpu_info isolated_cpu_info;

    /*! Timer alarm used to enforce the RSE warm-reset response timeout */
    fwk_id_t rse_response_timeout_alarm_id;

    /*!
     * Maximum amount of time, in microseconds, to wait for the RSE warm-reset
     * response.
     */
    uint32_t rse_response_timeout_us;

    /*! QVP asynchronous recovery alarm and simulation reload budget. */
    fwk_id_t timer_id;
    fwk_id_t rse_recovery_alarm_id;
    uint32_t rse_recovery_timeout_us;
    /*! QVP-only IRQ propagation settling budget, not hardware FTTI. */
    fwk_id_t watchdog_rearm_alarm_id;
    fwk_id_t control_alarm_id;
    uint32_t watchdog_rearm_timeout_us;

    /*! Transport channel identifier */
    fwk_id_t transport_id;

    /*! Optional PMIC HAL element identifier. */
    fwk_id_t pmic_id;

    /*! Number of PMIC rails to inspect at startup; zero disables inspection. */
    unsigned int pmic_rail_count;
};

/*!
 * \brief Event to check all CPUs are powered off.
 */
static const fwk_id_t mod_platform_system_event_check_ppu_off =
    FWK_ID_EVENT(FWK_MODULE_IDX_SI0_PLATFORM, MOD_SI0_PLATFORM_CHECK_PD_OFF);

/*!
 * \brief Platform hook when power transition happen for AP domain.
 */
int pd_transition_ap_platform_hook(unsigned int pd_state);

/*! Log the System Counter configuration after timer initialization. */
void si0_platform_log_system_counter(void);

/*! Schedule AP warm-reset recovery after a forceful SCMI request. */
int si0_platform_schedule_ras_recovery(void);

/*!
 * @}
 */

/*!
 * @}
 */

#endif /* MOD_SI0_PLATFORM_H */
