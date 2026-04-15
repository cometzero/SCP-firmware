/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef SRAM_HANDLER_H
#define SRAM_HANDLER_H

#include <stddef.h>
#include <stdint.h>

/*!
 * \brief initialize sram handler .
 *
 * \param[in] base_address address of the sram location
 * \param[in] sram_size total size of the sram
 * \param[in] chunk_size size of memory chunk
 *
 * \retval FWK_SUCCESS on success
 * \retval < 0 on failure
 */
int32_t sram_handler_init(
    uint64_t base_address,
    size_t sram_size,
    size_t chunk_size);

/*!
\brief get buffer
*
* \retval pointer to buffer
*/
uint8_t *sram_handler_get_buffer();

/*!
\brief get buffer size
*
* \retval buffer size
*/
size_t sram_handler_get_buffer_size();

#endif /* SRAM_HANDLER_H */
