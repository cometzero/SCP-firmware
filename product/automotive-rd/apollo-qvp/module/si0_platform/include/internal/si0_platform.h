/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     SCP sub-system support.
 */

#ifndef SI0_PLATFORM_H
#define SI0_PLATFORM_H

#include <mod_si0_platform.h>

#define MOD_NAME "[SI0_PLATFORM] "

/*
 * Power management interface helper functions.
 */

/*!
 * \brief Helper function to bind to power domain restricted API.
 *
 * \param None.
 *
 * \retval ::FWK_SUCCESS Operation succeeded.
 * \return One of the standard error codes for implementation-defined errors.
 */
int platform_power_mgmt_bind(void);

/*!
 * \brief Helper function to return platform system power driver API.
 *
 * \param None.
 *
 * \return Pointer to the SI0 platform system power driver API.
 */
const void *get_platform_system_power_driver_api(void);

/*
 * SCMI interface helper functions.
 */

/*!
 * \brief Helper function to return platform system SCMI API.
 *
 * \param None.
 *
 * \return Pointer to the SI0 platform system SCMI API.
 */
const void *get_platform_scmi_power_down_api(void);

/*
 * RSE communication interface helper functions.
 */

/*!
 * \brief Helper function to return platform system transport signal API.
 *
 * \param None.
 *
 * \return Pointer to the scp platform transport signal API.
 */
const void *get_rse_platform_transport_signal_api(void);

/*!
 * \brief Start waiting asynchronously for the RSE warm-reset response.
 *
 * \details Start a timeout while allowing the framework event loop to continue.
 * The RSE transport response queues an event that resumes warm reset.
 *
 * \param None.
 *
 * \retval ::FWK_SUCCESS Operation succeeded.
 * \return One of the standard error codes for implementation-defined errors.
 */
int start_rse_warm_reset_response_wait(void);

/*!
 * \brief Cancel the asynchronous RSE warm-reset response timeout.
 *
 * \retval ::FWK_SUCCESS Operation succeeded or the alarm already expired.
 * \return One of the standard error codes for implementation-defined errors.
 */
int cancel_rse_warm_reset_on_response_timeout(void);


struct fwk_event;
int start_rse_recovery(void);
void poll_rse_recovery(unsigned int generation);
int complete_rse_recovery(const struct fwk_event *event);

/*!
 * \brief Helper function to bind to transport and timer module APIs.
 *
 * \param config Pointer to the module config data.
 *
 * \retval ::FWK_SUCCESS Operation succeeded.
 * \return One of the standard error codes for implementation-defined errors.
 */
int platform_rse_bind(const struct mod_si0_platform_config *config);

#endif /* SI0_PLATFORM_H */
