/*
 * Arm SCP/MCP Software
 * Copyright (c) 2022-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *      Message Handling Unit 3 (MHU3) Device Driver.
 */

#include <internal/mhu3.h>

#include <mod_mhu3.h>

#ifdef BUILD_HAS_MOD_TIMER
#    include <mod_timer.h>
#endif

#include <mod_transport.h>

#include <fwk_id.h>
#include <fwk_interrupt.h>
#include <fwk_log.h>
#include <fwk_mm.h>
#include <fwk_mmio.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>

#include <stddef.h>
#include <stdint.h>

/*
 * Maximum number doorbell channels.
 *
 * MHUv3 architecture supports up to 128 channels but
 * only few channels are expected to be configured on
 * a typical platform for communication between
 *    SCP <---> MCP
 *    SCP <---> RSS
 *    SCP <---> AP
 *    SCP <---> LCPn
 */
#define MHU_DOORBELL_CHANNEL_COUNT_MAX 6

/* MHU channel context */
struct mhu3_channel_ctx {
    /* ID of the transport channel the MHUv3 channel is bound to */
    fwk_id_t transport_id;
    /* Indicates whether the transport channel is bound to the MHUv3 channel */
    bool transport_id_bound;
    /* Transport API */
    const struct mod_transport_driver_input_api *transport_api;
    /*! Fast Channel Callback Parameter */
    uintptr_t callback_param;
    /*! Fast Channel Callback on isr */
    void (*callback)(uintptr_t param);
};

/* MHU device context */
struct mhu3_device_ctx {
    /* Pointer to the device configuration */
    const struct mod_mhu3_device_config *config;
    /* Resolved incoming mailbox frame base */
    struct mhu3_mbx_reg *in_mbx;
    /* Resolved outgoing postbox frame base */
    struct mhu3_pbx_reg *out_pbx;
    /* Resolved target incoming mailbox frame base */
    struct mhu3_mbx_reg *in_target_mbx;
    /* Resolved target outgoing postbox frame base */
    struct mhu3_pbx_reg *out_target_pbx;
    /* Table of channel contexts */
    struct mhu3_channel_ctx *channel_ctx_table;
    /* Number of channels (represented by sub-elements) */
    unsigned int channels_count;
    uint32_t owned_fch[32];
    uint32_t enabled_fcg;
    unsigned int fch_group_size;
    unsigned int fch_count;
    unsigned int fch_word_bytes;
    bool started;
    struct mod_mhu3_stats stats;
#ifdef BUILD_HAS_MOD_TIMER
    /*! Timer API */
    const struct mod_timer_api *timer_api;
#endif
};

/* MHU context */
struct mod_mhu3_ctx {
    /* Table of device contexts */
    struct mhu3_device_ctx *device_ctx_table;
    /* Number of devices in the device context table */
    unsigned int device_count;
};

struct channel_status_data {
    /* Pointer to channel status register */
    const volatile uint32_t *st_reg;
    /* Channel flag position */
    uint32_t position;
};

static struct mod_mhu3_ctx mhu3_ctx;

static int mhu3_resolve_frame_base(
    uintptr_t base,
    uint32_t frame_blk_id,
    uint32_t wrapper_blk_id,
    uintptr_t *frame_base)
{
    uint32_t blk_id;
    uint32_t feat_spt0;

    if ((base == 0U) || (frame_base == NULL)) {
        return FWK_E_PARAM;
    }

    /* Step 1: Read BLK_ID to identify the starting block. */
    blk_id = fwk_mmio_read_32(base) & MHU3_BLK_ID_MASK;

    if (blk_id == frame_blk_id) {
        /*
         * At a PBX/MBX frame: read FEAT_SPT0 to check if TZE is
         * supported. When supported, the frame moves up by MHU3_BLOCK_SIZE.
         */
        feat_spt0 = fwk_mmio_read_32(
            base + offsetof(struct mhu3_pbx_reg, PBX_FEAT_SPT0));
        if ((feat_spt0 & MHU3_FEAT_SPT0_TZE_SPT_MASK) != 0U) {
            *frame_base = base + MHU3_BLOCK_SIZE;
        } else {
            *frame_base = base;
        }
        return FWK_SUCCESS;
    }

    if (blk_id == wrapper_blk_id) {
        /*
         * At the security wrapper block (SSC for PBX, RSC for MBX).
         * TZE is active: the target frame is at base + MHU3_BLOCK_SIZE.
         */
        *frame_base = base + MHU3_BLOCK_SIZE;
        return FWK_SUCCESS;
    }

    return FWK_E_PARAM;
}

static int mhu3_resolve_mbx_frame(uintptr_t base, struct mhu3_mbx_reg **mbx_reg)
{
    uintptr_t frame_base;
    int status;

    if (mbx_reg == NULL) {
        return FWK_E_PARAM;
    }

    status = mhu3_resolve_frame_base(
        base, MHU3_MBX_BLK_ID, MHU3_RSC_BLK_ID, &frame_base);
    if (status != FWK_SUCCESS) {
        return status;
    }

    *mbx_reg = (struct mhu3_mbx_reg *)frame_base;

    return FWK_SUCCESS;
}

static int mhu3_resolve_pbx_frame(uintptr_t base, struct mhu3_pbx_reg **pbx_reg)
{
    uintptr_t frame_base;
    int status;

    if (pbx_reg == NULL) {
        return FWK_E_PARAM;
    }

    status = mhu3_resolve_frame_base(
        base, MHU3_PBX_BLK_ID, MHU3_SSC_BLK_ID, &frame_base);
    if (status != FWK_SUCCESS) {
        return status;
    }

    *pbx_reg = (struct mhu3_pbx_reg *)frame_base;

    return FWK_SUCCESS;
}

static void mhu3_isr(void)
{
    int status;
    unsigned int interrupt;
    unsigned int device_idx;
    struct mhu3_device_ctx *device_ctx;
    struct mod_mhu3_channel_config *channel;
    struct mhu3_channel_ctx *channel_ctx;
    struct mhu3_mbx_reg *mbx_reg;
    struct mhu3_mbx_mdbcw_reg *mdbcw_reg;
    unsigned int pending = 0U;

    status = fwk_interrupt_get_current(&interrupt);
    if (status != FWK_SUCCESS) {
        return;
    }

    for (device_idx = 0U; device_idx < mhu3_ctx.device_count; device_idx++) {
        device_ctx = &mhu3_ctx.device_ctx_table[device_idx];
        if (device_ctx->config->irq == interrupt) {
            break;
        }
    }

    if (device_idx >= mhu3_ctx.device_count) {
        return;
    }
    mbx_reg = device_ctx->in_mbx;
    if (mbx_reg == NULL) {
        return;
    }
    device_ctx->stats.irq_entries++;
    /*
     * In case we need to use it for doorbell. This way we don't have to assign
     * it every time we have a doorbell channel inside the loop
     */
    mdbcw_reg = (struct mhu3_mbx_mdbcw_reg
                     *)((uint8_t *)mbx_reg + MHU3_MBX_MDBCW_PAGE_OFFSET);

    while (pending < device_ctx->channels_count) {
        channel = &(device_ctx->config->channels[pending]);
        channel_ctx = &(device_ctx->channel_ctx_table[pending]);
        switch (channel->type) {
        case MOD_MHU3_CHANNEL_TYPE_DBCH:
            /*
             * This implementation will not work if configured hardware(MHU3)
             * requires to support more than 32 doorbell channels.
             *
             * Status of the interrupts of doorbell channel
             * is read using MBX_DBCH_INT_ST<n> register where
             * n = 0..3, that is, each 32 bits of MBX_DBCH_INT_ST<n> will
             * indicate status of each corresponding doorbell channel
             * 0b1 indicates interrupt pending.
             *
             * NOTE: We only check MBX_DBCH_INT_ST[0] because
             * although MHUv3 supports upto 128 channels, it is not
             * expected hardware to be configured more than 32 channels.
             */
            if ((((1u << channel->dbch.mbx_channel) &
                  mbx_reg->MBX_DBCH_INT_ST[0]) != 0u) &&
                ((mdbcw_reg[channel->dbch.mbx_channel].MDBCW_ST_MSK &
                  (1UL << channel->dbch.mbx_flag_pos)) != 0u)) {
                /*
                 * Logical channels can share a physical doorbell channel.
                 * Dispatch only its unmasked flag and write the W1C register
                 * directly: a read-modify-write could clear unrelated flags.
                 */
                mdbcw_reg[channel->dbch.mbx_channel].MDBCW_CLR =
                    (1UL << channel->dbch.mbx_flag_pos);
                if (channel_ctx->transport_id_bound) {
                    channel_ctx->transport_api->signal_message(
                        channel_ctx->transport_id);
                }
            }
            break;

        case MOD_MHU3_CHANNEL_TYPE_FCH:
            if ((channel->fch.direction == MOD_MHU3_FCH_DIR_IN) &&
                (((mbx_reg->MBX_FCH_GRP_INT_ST[channel->fch.grp_num] >>
                  channel->fch.idx) &
                 1u) != 0u)) {
                channel_ctx = &(device_ctx->channel_ctx_table[pending]);
                /*
                 * We only check for whether the callback is NULL as the
                 * register callback function checks for both callback and
                 * callback_param before registering so that we can save a few
                 * cycles here.
                 */
                if (channel_ctx->callback != NULL) {
                    device_ctx->stats.callbacks++;
                    channel_ctx->callback(channel_ctx->callback_param);
                }
            }
            break;

        default:
            break;
        }
        pending++;
    }
    /* Group IRQ masks cannot isolate a single unowned channel. Drain such
     * payloads only in owned groups and report them instead of livelocking. */
    for (unsigned int group = 0; group < 32; group++) {
        if (!(device_ctx->enabled_fcg & (1UL << group))) {
            continue;
        }
        uint32_t unowned = mbx_reg->MBX_FCH_GRP_INT_ST[group] &
            ~device_ctx->owned_fch[group];
        for (unsigned int bit = 0; bit < device_ctx->fch_group_size; bit++) {
            unsigned int channel = group * device_ctx->fch_group_size + bit;
            if (!(unowned & (1UL << bit)) || channel >= device_ctx->fch_count) {
                continue;
            }
            uintptr_t address = (uintptr_t)device_ctx->in_mbx +
                MHU3_MBX_MDFCW_PAGE_OFFSET +
                channel * device_ctx->fch_word_bytes;
            if (device_ctx->fch_word_bytes == sizeof(uint64_t)) {
                (void)*(volatile uint64_t *)address;
            } else {
                (void)*(volatile uint32_t *)address;
            }
            device_ctx->stats.unregistered++;
            device_ctx->stats.last_unregistered_channel = channel;
            FWK_LOG_ERR("MHU_FCE_UNREGISTERED channel=%u", channel);
        }
    }

}

static bool is_channel_free(void *channel_data)
{
    bool status = false;
    struct channel_status_data *channel_stat = channel_data;

    if ((*channel_stat->st_reg & channel_stat->position) == 0) {
        status = true;
    } else {
        FWK_LOG_DEBUG("[MHU3] channel busy");
    }

    return status;
}

static int mhu3_raise_interrupt(fwk_id_t ch_id)
{
    int status;
    struct mhu3_device_ctx *device_ctx;
    unsigned int ch_idx;
    struct mhu3_pbx_reg *pbx_reg;
    struct mhu3_pbx_pdbcw_reg *pdbcw_reg;
    struct mod_mhu3_channel_config *channel;
    struct mod_mhu3_dbch_config *dbch_channel;
    struct channel_status_data channel_stat;

    device_ctx = &mhu3_ctx.device_ctx_table[fwk_id_get_element_idx(ch_id)];
    ch_idx = fwk_id_get_sub_element_idx(ch_id);
    pbx_reg = device_ctx->out_pbx;
    channel = &(device_ctx->config->channels[ch_idx]);

    switch (channel->type) {
    case MOD_MHU3_CHANNEL_TYPE_DBCH:
        pdbcw_reg = (struct mhu3_pbx_pdbcw_reg
                         *)((uint8_t *)pbx_reg + MHU3_PBX_PDBCW_PAGE_OFFSET);
        dbch_channel = &(channel->dbch);
        channel_stat.st_reg = &pdbcw_reg[dbch_channel->pbx_channel].PDBCW_ST;
        channel_stat.position = 0x1u << dbch_channel->pbx_flag_pos;

        /*
         * We can use up to 32 flags(bits) per channels for 32 events, however
         * we are using only 1 flag(bit) per channel
         */
#ifdef BUILD_HAS_MOD_TIMER
        status = device_ctx->timer_api->wait(
            device_ctx->config->timer_id,
            device_ctx->config->resp_wait_timeout_us,
            is_channel_free,
            (void *)&channel_stat);

        if (status != FWK_SUCCESS) {
            return FWK_E_TIMEOUT;
        }
#else
        if (!is_channel_free(&channel_stat)) {
            return FWK_E_STATE;
        }
#endif

        pdbcw_reg[dbch_channel->pbx_channel].PDBCW_SET |= 0x1u
            << dbch_channel->pbx_flag_pos;
        status = FWK_SUCCESS;
        break;

    default:
        status = FWK_E_PARAM;
        break;
    }

    return status;
}

#ifdef BUILD_HAS_FAST_CHANNELS

static bool owns_channel(fwk_id_t id)
{
    unsigned int element = fwk_id_get_element_idx(id);
    return fwk_id_get_module_idx(id) == FWK_MODULE_IDX_MHU3 &&
        element < mhu3_ctx.device_count &&
        fwk_id_get_sub_element_idx(id) <
            mhu3_ctx.device_ctx_table[element].channels_count;
}

static int mhu3_get_fch_address(
    fwk_id_t fch_id,
    struct mod_transport_fast_channel_addr *fch_addr)
{
    int status = FWK_E_PARAM;
    unsigned int ch_idx, fch_offset;
    struct mhu3_device_ctx *device_ctx;
    struct mhu3_pbx_reg *pbx_reg, *pbx_reg_target;
    struct mhu3_mbx_reg *mbx_reg, *mbx_reg_target;
    uintptr_t fcw_regs, fcw_regs_target;
    struct mod_mhu3_channel_config *channel;
    struct mod_mhu3_fc_config *fch_channel;
    uint32_t fch_cfg0;

    if (!fwk_module_is_valid_sub_element_id(fch_id) || !owns_channel(fch_id) ||
        (fch_addr == NULL)) {
        return status;
    }

    device_ctx = &mhu3_ctx.device_ctx_table[fwk_id_get_element_idx(fch_id)];
    ch_idx = fwk_id_get_sub_element_idx(fch_id);
    pbx_reg = device_ctx->out_pbx;
    mbx_reg = device_ctx->in_mbx;

    pbx_reg_target = device_ctx->out_target_pbx;
    mbx_reg_target = device_ctx->in_target_mbx;

    channel = &(device_ctx->config->channels[ch_idx]);

    switch (channel->type) {
    case MOD_MHU3_CHANNEL_TYPE_FCH:
        fch_channel = &(channel->fch);
        if (fch_channel->direction == MOD_MHU3_FCH_DIR_OUT) {
            fcw_regs = (uintptr_t)pbx_reg + MHU3_PBX_PFCW_PAGE_OFFSET;
            fcw_regs_target =
                (uintptr_t)mbx_reg_target + MHU3_MBX_MDFCW_PAGE_OFFSET;
            fch_cfg0 = pbx_reg->PBX_FCH_CFG0;

            status = FWK_SUCCESS;
        } else if (fch_channel->direction == MOD_MHU3_FCH_DIR_IN) {
            fcw_regs = (uintptr_t)mbx_reg + MHU3_MBX_MDFCW_PAGE_OFFSET;
            fcw_regs_target =
                (uintptr_t)pbx_reg_target + MHU3_PBX_PFCW_PAGE_OFFSET;
            fch_cfg0 = mbx_reg->MBX_FCH_CFG0;

            status = FWK_SUCCESS;
        }

        if (status == FWK_SUCCESS) {
            fch_offset = fch_channel->idx +
                fch_channel->grp_num *
                    (1u + MHU3_MASKED_RECOVER(
                        fch_cfg0 & MHU3_FCH_CFG0_NUM_FCH_PER_GRP_MASK,
                        MHU3_FCH_CFG0_NUM_FCH_PER_GRP_BITSTART,
                        MHU3_FCH_CFG0_NUM_FCH_PER_GRP_LEN));
            fch_addr->length = (MHU3_MASKED_RECOVER(
                                    fch_cfg0 & MHU3_FCH_CFG0_FCH_WS_MASK,
                                    MHU3_FCH_CFG0_FCH_WS_BITSTART,
                                    MHU3_FCH_CFG0_FCH_WS_LEN) == FCH_WS_32BIT) ?
                sizeof(uint32_t) :
                sizeof(uint64_t);
            fch_offset *= fch_addr->length;
            fch_addr->local_view_address = fcw_regs + fch_offset;
            fch_addr->target_view_address = fcw_regs_target + fch_offset;
        }

        break;

    default:
        break;
    }

    return status;
}

static int mhu3_get_fch_interrupt_type(
    fwk_id_t fch_id,
    enum mod_transport_fch_interrupt_type *fch_interrupt_type)
{
    struct mhu3_device_ctx *device_ctx;
    struct mod_mhu3_channel_config *channel;
    unsigned int ch_idx;

    if (!fwk_module_is_valid_sub_element_id(fch_id) || !owns_channel(fch_id) ||
        (fch_interrupt_type == NULL)) {
        return FWK_E_PARAM;
    }

    device_ctx = &mhu3_ctx.device_ctx_table[fwk_id_get_element_idx(fch_id)];
    ch_idx = fwk_id_get_sub_element_idx(fch_id);
    channel = &(device_ctx->config->channels[ch_idx]);

    if (channel->type != MOD_MHU3_CHANNEL_TYPE_FCH) {
        return FWK_E_PARAM;
    }

    *fch_interrupt_type = MOD_TRANSPORT_FCH_INTERRUPT_TYPE_HW;

    return FWK_SUCCESS;
}

static int mhu3_fch_register_callback(
    fwk_id_t fch_id,
    uintptr_t param,
    void (*fch_callback)(uintptr_t param))
{
    struct mhu3_device_ctx *device_ctx;
    unsigned int ch_idx;
    struct mhu3_channel_ctx *channel_ctx;
    struct mod_mhu3_channel_config *channel;

    if ((fch_callback == NULL) || ((void *)param == NULL)) {
        return FWK_E_PARAM;
    }

    if (!fwk_module_is_valid_sub_element_id(fch_id) || !owns_channel(fch_id)) {
        return FWK_E_PARAM;
    }

    device_ctx = &mhu3_ctx.device_ctx_table[fwk_id_get_element_idx(fch_id)];
    ch_idx = fwk_id_get_sub_element_idx(fch_id);
    channel = &device_ctx->config->channels[ch_idx];
    if ((channel->type != MOD_MHU3_CHANNEL_TYPE_FCH) ||
        (channel->fch.direction != MOD_MHU3_FCH_DIR_IN)) {
        return FWK_E_PARAM;
    }
    /* Some transport clients register during start, after this driver starts.
     * Publish the callback and its group ownership in one interrupt exclusion. */
    unsigned int flags = fwk_interrupt_global_disable();
    channel_ctx = &(device_ctx->channel_ctx_table[ch_idx]);
    channel_ctx->callback_param = param;
    channel_ctx->callback = fch_callback;
    if (device_ctx->started) {
        struct mhu3_mbx_reg *mbx = device_ctx->in_mbx;
        device_ctx->owned_fch[channel->fch.grp_num] |= 1UL << channel->fch.idx;
        device_ctx->enabled_fcg |= 1UL << channel->fch.grp_num;
        mbx->MBX_FCG_INT_EN = device_ctx->enabled_fcg;
        mbx->MBX_FCH_CTRL |= SCP_MHU3_MBX_INT_EN;
    }
    fwk_interrupt_global_enable(flags);
    return FWK_SUCCESS;
}

#endif

static struct mod_transport_driver_api mhu3_mod_transport_driver_api = {
    .trigger_event = mhu3_raise_interrupt,
#ifdef BUILD_HAS_FAST_CHANNELS
    .get_fch_address = mhu3_get_fch_address,
    .get_fch_interrupt_type = mhu3_get_fch_interrupt_type,
    .fch_register_callback = mhu3_fch_register_callback,
#endif
};

/*
 * Framework handlers
 */

static int mhu3_init(
    fwk_id_t module_id,
    unsigned int device_count,
    const void *unused)
{
    if (device_count == 0U) {
        return FWK_E_PARAM;
    }

    mhu3_ctx.device_ctx_table =
        fwk_mm_calloc(device_count, sizeof(mhu3_ctx.device_ctx_table[0]));

    mhu3_ctx.device_count = device_count;

    return FWK_SUCCESS;
}

static int mhu3_device_init(
    fwk_id_t device_id,
    unsigned int sub_element_count,
    const void *data)
{
    int status = FWK_SUCCESS;
    struct mod_mhu3_device_config *config =
        (struct mod_mhu3_device_config *)data;
    struct mhu3_device_ctx *device_ctx;
    struct mhu3_mbx_reg *mbx_reg;
    struct mhu3_pbx_reg *pbx_reg;
    uint32_t fch_cfg0, ext_suprt, group_size, group_count, channel_count;
    uint32_t word_bits;
    struct mod_mhu3_channel_config *channel;
    unsigned int channel_num;

    if ((config->in == 0u) && (config->out == 0u)) {
        return FWK_E_PARAM;
    }

    device_ctx = &mhu3_ctx.device_ctx_table[fwk_id_get_element_idx(device_id)];

    device_ctx->config = config;
    device_ctx->channels_count = sub_element_count;
    device_ctx->channel_ctx_table = fwk_mm_calloc(
        sub_element_count, sizeof(device_ctx->channel_ctx_table[0]));

    status =
        mhu3_resolve_mbx_frame(device_ctx->config->in, &device_ctx->in_mbx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status =
        mhu3_resolve_pbx_frame(device_ctx->config->out, &device_ctx->out_pbx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (device_ctx->config->in_target != 0U) {
        status = mhu3_resolve_mbx_frame(
            device_ctx->config->in_target, &device_ctx->in_target_mbx);
        if (status != FWK_SUCCESS) {
            return status;
        }
    }

    if (device_ctx->config->out_target != 0U) {
        status = mhu3_resolve_pbx_frame(
            device_ctx->config->out_target, &device_ctx->out_target_pbx);
        if (status != FWK_SUCCESS) {
            return status;
        }
    }

    mbx_reg = device_ctx->in_mbx;
    pbx_reg = device_ctx->out_pbx;

    /*
     * Loop to verify that the desired Fast Channel Number and Group
     * are correct according to Hardware
     */
    for (channel_num = 0u; channel_num < sub_element_count; channel_num++) {
        channel = &(device_ctx->config->channels[channel_num]);
        if (channel->type == MOD_MHU3_CHANNEL_TYPE_FCH) {
            if ((channel->fch.direction == MOD_MHU3_FCH_DIR_IN) &&
                (mbx_reg != NULL)) {
                fch_cfg0 = mbx_reg->MBX_FCH_CFG0;
                ext_suprt = mbx_reg->MBX_FEAT_SPT0;
            } else if ((channel->fch.direction == MOD_MHU3_FCH_DIR_OUT) &&
                       (pbx_reg != NULL)) {
                fch_cfg0 = pbx_reg->PBX_FCH_CFG0;
                ext_suprt = pbx_reg->PBX_FEAT_SPT0;
            } else {
                status = FWK_E_PARAM;
                break;
            }
            /* All three channel-count fields encode the count minus one. */
            group_size = 1u + MHU3_MASKED_RECOVER(
                fch_cfg0 & MHU3_FCH_CFG0_NUM_FCH_PER_GRP_MASK,
                MHU3_FCH_CFG0_NUM_FCH_PER_GRP_BITSTART,
                MHU3_FCH_CFG0_NUM_FCH_PER_GRP_LEN);
            group_count = 1u + MHU3_MASKED_RECOVER(
                fch_cfg0 & MHU3_FCH_CFG0_NUM_FCG_MASK,
                MHU3_FCH_CFG0_NUM_FCG_BITSTART,
                MHU3_FCH_CFG0_NUM_FCG_LEN);
            channel_count = 1u + MHU3_MASKED_RECOVER(
                fch_cfg0 & MHU3_FCH_CFG0_NUM_FCH_MASK,
                MHU3_FCH_CFG0_NUM_FCH_BITSTART,
                MHU3_FCH_CFG0_NUM_FCH_LEN);
            word_bits = MHU3_MASKED_RECOVER(
                fch_cfg0 & MHU3_FCH_CFG0_FCH_WS_MASK,
                MHU3_FCH_CFG0_FCH_WS_BITSTART,
                MHU3_FCH_CFG0_FCH_WS_LEN);
            if ((channel->fch.direction == MOD_MHU3_FCH_DIR_IN &&
                 !(fch_cfg0 & (1UL << 10))) ||
                ((ext_suprt & MHU3_FEAT_SPT0_FCE_SPT_MASK) == 0u) ||
                ((word_bits != FCH_WS_32BIT) && (word_bits != FCH_WS_64BIT)) ||
                (channel_count * word_bits > 0x1000U * 8U) ||
                (channel->fch.grp_num >= group_count) ||
                (channel->fch.idx >= group_size) ||
                (channel->fch.grp_num * group_size + channel->fch.idx >=
                 channel_count)) {
                status = FWK_E_PARAM;
                break;
            }
            if (channel->fch.direction == MOD_MHU3_FCH_DIR_IN) {
                device_ctx->fch_group_size = group_size;
                device_ctx->fch_count = channel_count;
                device_ctx->fch_word_bytes = word_bits / 8;
            }
        }
    }

    return status;
}

static int mhu3_bind(fwk_id_t id, unsigned int round)
{
    int status;
    struct mhu3_device_ctx *device_ctx;
    struct mhu3_channel_ctx *channel_ctx;
    unsigned int channel_idx;

    if ((round == 1) && fwk_id_is_type(id, FWK_ID_TYPE_ELEMENT)) {
        device_ctx = &mhu3_ctx.device_ctx_table[fwk_id_get_element_idx(id)];

#ifdef BUILD_HAS_MOD_TIMER
        /* Bind to timer API */
        status = fwk_module_bind(
            device_ctx->config->timer_id,
            FWK_ID_API(FWK_MODULE_IDX_TIMER, MOD_TIMER_API_IDX_TIMER),
            &device_ctx->timer_api);

        if (status != FWK_SUCCESS) {
            return status;
        }

        if (device_ctx->timer_api->wait == NULL) {
            return FWK_E_DATA;
        }
#endif
        for (channel_idx = 0; channel_idx < device_ctx->channels_count;
             channel_idx++) {
            channel_ctx = &device_ctx->channel_ctx_table[channel_idx];
            if (channel_ctx->transport_id_bound) {
                status = fwk_module_bind(
                    channel_ctx->transport_id,
                    FWK_ID_API(
                        FWK_MODULE_IDX_TRANSPORT,
                        MOD_TRANSPORT_API_IDX_DRIVER_INPUT),
                    &channel_ctx->transport_api);

                if (status != FWK_SUCCESS) {
                    /* Unable to bind back to TRANSPORT channel */
                    fwk_unexpected();
                    return status;
                }
            }
        }
    }

    return FWK_SUCCESS;
}

static int get_stats(fwk_id_t device_id, struct mod_mhu3_stats *stats)
{
    unsigned int element = fwk_id_get_element_idx(device_id);
    if (stats == NULL || fwk_id_get_module_idx(device_id) != FWK_MODULE_IDX_MHU3 ||
        !fwk_id_is_type(device_id, FWK_ID_TYPE_ELEMENT) ||
        element >= mhu3_ctx.device_count) {
        return FWK_E_PARAM;
    }
    unsigned int flags = fwk_interrupt_global_disable();
    *stats = mhu3_ctx.device_ctx_table[element].stats;
    fwk_interrupt_global_enable(flags);
    return FWK_SUCCESS;
}

static const struct mod_mhu3_diagnostic_api diagnostic_api = {
    .get_stats = get_stats,
};

static int mhu3_process_bind_request(
    fwk_id_t source_id,
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void **api)
{
    enum mod_mhu3_api_idx api_id_type;
    struct mhu3_device_ctx *device_ctx;
    struct mhu3_channel_ctx *channel_ctx;
    unsigned int ch_idx;

    if (fwk_id_get_api_idx(api_id) == MOD_MHU3_API_IDX_DIAGNOSTIC &&
        fwk_id_is_type(target_id, FWK_ID_TYPE_ELEMENT)) {
        *api = &diagnostic_api;
        return FWK_SUCCESS;
    }
    if (!fwk_id_is_type(target_id, FWK_ID_TYPE_SUB_ELEMENT)) {
        /*
         * Something tried to bind to the module or an element. Only binding to
         * a slot (sub-element) is allowed.
         */
        fwk_unexpected();
        return FWK_E_ACCESS;
    }

    device_ctx = &mhu3_ctx.device_ctx_table[fwk_id_get_element_idx(target_id)];
    ch_idx = fwk_id_get_sub_element_idx(target_id);

    channel_ctx = &(device_ctx->channel_ctx_table[ch_idx]);
    api_id_type = (enum mod_mhu3_api_idx)fwk_id_get_api_idx(api_id);

    switch (api_id_type) {
    case MOD_MHU3_API_IDX_TRANSPORT_DRIVER:
        if (device_ctx->config->channels[ch_idx].type ==
            MOD_MHU3_CHANNEL_TYPE_DBCH) {
            channel_ctx->transport_id = source_id;
            channel_ctx->transport_id_bound = true;
        }
        *api = &mhu3_mod_transport_driver_api;
        break;

    default:
        /* Invalid config */
        fwk_unexpected();
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

static int mhu3_start(fwk_id_t id)
{
    int status;
    unsigned int i;
    struct mhu3_device_ctx *device_ctx;
    struct mhu3_pbx_reg *pbx;
    struct mhu3_mbx_reg *mbx;

    if (fwk_id_get_type(id) == FWK_ID_TYPE_MODULE) {
        return FWK_SUCCESS;
    }

    device_ctx = &mhu3_ctx.device_ctx_table[fwk_id_get_element_idx(id)];

    pbx = device_ctx->out_pbx;
    mbx = device_ctx->in_mbx;
    if (pbx != NULL) {
        pbx->PBX_CTRL |= MHU3_OP_REQ;
    }
    if (mbx != NULL) {
        mbx->MBX_CTRL |= MHU3_OP_REQ;
    }

    device_ctx->enabled_fcg = 0;
    for (i = 0; i < 32; i++) {
        device_ctx->owned_fch[i] = 0;
    }
    for (i = 0; i < device_ctx->channels_count; i++) {
        const struct mod_mhu3_channel_config *channel =
            &device_ctx->config->channels[i];
        if (channel->type == MOD_MHU3_CHANNEL_TYPE_FCH &&
            channel->fch.direction == MOD_MHU3_FCH_DIR_IN &&
            device_ctx->channel_ctx_table[i].callback != NULL) {
            device_ctx->owned_fch[channel->fch.grp_num] |=
                1UL << channel->fch.idx;
            device_ctx->enabled_fcg |= 1UL << channel->fch.grp_num;
        }
    }
    if (mbx != NULL && (mbx->MBX_FEAT_SPT0 & MHU3_FEAT_SPT0_FCE_SPT_MASK)) {
        mbx->MBX_FCH_CTRL &= ~SCP_MHU3_MBX_INT_EN;
        mbx->MBX_FCG_INT_EN = device_ctx->enabled_fcg;
        if (device_ctx->enabled_fcg != 0) {
            mbx->MBX_FCH_CTRL |= SCP_MHU3_MBX_INT_EN;
        }
    }

    status = fwk_interrupt_set_isr(device_ctx->config->irq, &mhu3_isr);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status = fwk_interrupt_enable(device_ctx->config->irq);
    if (status != FWK_SUCCESS) {
        return status;
    }

    device_ctx->started = true;

    return FWK_SUCCESS;
}

/* MHU module definition */
const struct fwk_module module_mhu3 = {
    .type = FWK_MODULE_TYPE_DRIVER,
    .api_count = (unsigned int)MOD_MHU3_API_IDX_COUNT,
    .init = mhu3_init,
    .element_init = mhu3_device_init,
    .bind = mhu3_bind,
    .start = mhu3_start,
    .process_bind_request = mhu3_process_bind_request,
};
