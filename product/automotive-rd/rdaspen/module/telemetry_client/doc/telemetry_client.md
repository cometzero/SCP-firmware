\ingroup GroupPLATFORMModule PLATFORM Product Modules
\addtogroup GroupTelemetryClient telemetry_client

# telemetry_client Design

Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.

## Table of Contents

- [1. Purpose](#1-purpose)
- [2. Module Interaction](#2-module-interaction)
- [3. Static Configuration](#3-static-configuration)
  - [3.1 RD-Aspen Configuration](#31-rd-aspen-configuration)
- [4. Source Setup](#4-source-setup)
  - [4.1 Runtime Storage](#41-runtime-storage)
- [5. Runtime Data Update](#5-runtime-data-update)
  - [5.1 Update Algorithm](#51-update-algorithm)
  - [5.2 Timestamp Handling](#52-timestamp-handling)
- [6. Dynamic DE State](#6-dynamic-de-state)
- [7. SHMTI Ownership](#7-shmti-ownership)
- [8. Invalid Source Data](#8-invalid-source-data)
  - [8.1 Error Handling](#81-error-handling)
- [9. Planned Multi-Source Test DE](#9-planned-multi-source-test-de)

## 1. Purpose

`telemetry_client` adapts platform source samples from `smcf_service` into Data
Event (DE) payloads consumed by the generic `telemetry` module.

The module owns:

- the static DE-to-source configuration
- metric conversion callbacks
- per-DE source and output buffers
- the list of DEs currently enabled through this source
- conversion of source samples into telemetry DE data

The module does not own:

- the `smcf_service` source cache or sampling control
- SCMI command processing
- SHMTI selection, allocation, or TDCF storage

## 2. Module Interaction

![telemetry_client module interaction](telemetry_client_interaction.svg)

Figure: telemetry_client module interaction

The interaction is:

1. `scmi_telemetry` validates SCMI commands and calls the generic `telemetry`
   API.
2. `telemetry` calls the `telemetry_client` driver API to discover, enable,
   disable, and read DEs.
3. `telemetry_client` obtains source descriptions and cached samples from
   `smcf_service`.
4. `telemetry_client` converts valid source samples into DE payloads.
5. `telemetry` writes the returned DE data into TDCF storage.

SCMI DE configuration changes telemetry state only. It does not start or stop
SMCF sampling.

## 3. Static Configuration

The module configuration identifies the SMCF source API and provides two
parallel DE tables:

```c
struct mod_telemetry_client_config {
    fwk_id_t source_api_id;
    const struct mod_telemetry_de_desc *de_desc_table;
    const struct mod_telemetry_client_de_config *de_config_table;
    uint32_t de_count;
};
```

The tables have distinct responsibilities:

- `mod_telemetry_de_desc[]` defines the SCMI-visible identifier, group,
  payload size, and attributes.
- `mod_telemetry_client_de_config[]` defines the SMCF source index, name,
  and metric callback.

Both tables use the same DE index and contain the same number of entries.
A compile-time assertion in the product configuration verifies that the table
sizes match.

The current metric callback receives one source sample:

```c
typedef int (*mod_telemetry_client_metric_callback)(
    const struct mod_smcf_service_source_sample *sample,
    struct mod_telemetry_de_data *de_data);

struct mod_telemetry_client_de_config {
    uint32_t source_idx;
    const char *name;
    mod_telemetry_client_metric_callback process_metric;
};
```

The source index identifies an entry exported through the public
`smcf_service` source API. `telemetry_client` uses it with
`get_source_desc()` and `get_source_sample()`.

### 3.1 RD-Aspen Configuration

The RD-Aspen FVP currently configures two sensor metrics against the same SMCF
source:

| DE name | Processing |
| --- | --- |
| `sensor_max` | Select the maximum 32-bit sensor sample value. |
| `sensor_avg` | Calculate the integer average of the 32-bit sensor values. |

The per-DE table has the following form:

```c
static const struct mod_telemetry_client_de_config de_config_table[] = {
    [SENSOR_MAX] = {
        .source_idx = SENSOR_SOURCE_IDX,
        .name = "sensor_max",
        .process_metric = telemetry_client_metrics_sensor_max_value,
    },
    [SENSOR_AVERAGE] = {
        .source_idx = SENSOR_SOURCE_IDX,
        .name = "sensor_avg",
        .process_metric = telemetry_client_metrics_sensor_average_value,
    },
};
```

Each metric writes one 64-bit DE value.
Both names fit within the SCMI DE name limit of 15 characters plus the null
terminator. `get_de_name()` also truncates configured names to that limit.

## 4. Source Setup

Source setup is split across the framework bind rounds:

```text
telemetry_client.bind(round 0)
  -> bind to the smcf_service source API

telemetry_client.bind(round 1)
  -> query smcf_service for the source description associated with each configured DE
  -> validate the DE configuration
  -> allocate the per-DE source and output buffers
```

The framework completes bind round 0 for all modules before starting round 1.
This ensures that the source provider is bound before `telemetry_client`
queries its source descriptions.

For each configured DE, the setup process:

1. validates the DE name, metric callback, and output size
2. calls `get_source_desc()` with the configured source index
3. validates that the source payload size is non-zero
4. allocates a raw source buffer for the source
5. allocates a qword-aligned output buffer sized for the DE payload

After source setup completes in bind round 1, the generic `telemetry` module
calls `get_de_list()` during startup. `telemetry_client` then returns its
static DE descriptor table.

### 4.1 Runtime Storage

Runtime storage is indexed by the configured DE index:

```c
struct telemetry_client_ctx {
    uint32_t de_count;
    uint32_t de_enabled_count;
    struct telemetry_client_de_ctx *de_ctx_table;
    struct mod_telemetry_de_data *de_data_list;
    uint8_t **raw_payloads;
    size_t *raw_payload_size_bytes;
    uint64_t **payload_qwords;
};
```

The raw buffer size comes from the SMCF source description. The processed
buffer size comes from the corresponding DE descriptor. Both buffers are
allocated in qword-aligned storage. The raw payload byte size is retained for
copying and validation, and the DE byte size determines the output qword
count.

## 5. Runtime Data Update

`telemetry` calls `get_data()` with the number of enabled DEs to update.
The returned array follows enabled-list order rather than static DE
configuration order.

For each enabled DE, `telemetry_client` performs this flow:

```text
DE configuration
  -> configured source index
  -> get_source_sample() into the per-DE raw buffer
  -> process_metric()
  -> store the transformed data in mod_telemetry_de_data
```

The raw and output buffers are cleared before each update. The configured raw
buffer is passed to `get_source_sample()`, and `process_metric()` converts a
valid sample into the DE output buffer.

The generic `telemetry` module does not interpret the platform source payload
or calculate platform metrics.

### 5.1 Update Algorithm

The current single-source update can be represented by the following
pseudocode:

```text
for each requested entry in enabled_de_list {
    de = configured_de(entry.source_de_index);

    clear(de.raw_payload);
    clear(de.output_payload);
    de.timestamp = 0;

    sample = get_source_sample(de.source_idx, de.raw_payload);
    if (sample.valid) {
        de.process_metric(&sample, &de.output);
        if (sample.timestamp_enabled)
            de.timestamp = sample.timestamp;
    }
}
```

Only valid samples are passed to a metric callback. The callback receives the
source payload and the already allocated DE output buffer.

### 5.2 Timestamp Handling

`SCMI_TELEMETRY_DE_ATTR_1()` advertises whether a DE supports timestamps.
When enabling a DE, the SCMI request selects whether an individual timestamp
is required. These settings do not select the TDCF timestamp layout.

For the current single-source DEs, `telemetry_client` copies the source
timestamp when `sample.timestamp_enabled` is true. Otherwise, it returns a
zero timestamp.

The generic `telemetry` source configuration selects line or block timestamp
storage. RD-Aspen configures `uses_blk_ts = false`, so a timestamp-enabled DE
uses a line timestamp. Block timestamp sources are not supported by the
current generic `telemetry` implementation.

## 6. Dynamic DE State

The `telemetry_client` driver provides the following dynamic DE operations:

- `enable_de()` adds a DE to the enabled-DE list.
- `disable_de()` removes one DE and keeps the list contiguous.
- `get_data()` updates entries from the enabled-DE list.

The list management is equivalent to:

```text
enable(DE)  -> append DE if it is not already enabled
disable(DE) -> remove DE and shift later entries left
```

Repeated enable or disable requests succeed without duplicating or corrupting
the list. Disable-all handling is owned by the generic telemetry module, which
disables active DEs one at a time through `disable_de()`. A request to read more
entries than are currently enabled returns a range error.

During `TELEMETRY_RESET`, `scmi_telemetry` calls the generic `telemetry`
module's `telemetry_reset()` API. The reset operation disables each active DE
through the normal per-DE disable operation. For RD-Aspen, this reuses the
existing `telemetry_client` disable callback while the generic `telemetry`
module releases the SHMTI allocation and updates its enabled-DE counts. No
reset-specific handling is added in `telemetry_client`.

The same reset operation also stops periodic updates, clears each DE's
timestamp and SHMTI assignment, verifies that no SHMTI payload allocation
remains after per-DE cleanup, and resets the number of enabled DEs tracked per
source and across the telemetry module. It also clears the current sampling
rate. Static DE and SHMTI configuration remains unchanged, allowing telemetry
to be configured again after reset.

Enabling or disabling a DE affects telemetry publication only. It does not
change SMCF sampling state.

## 7. SHMTI Ownership

`telemetry_client` returns converted DE data. It does not select an SHMTI,
allocate a TDCF offset, or write TDCF storage.

The SCMI telemetry configuration supplies each agent's SHMTI view.
`LIST_SHMTI` reports only the entries in the requesting agent's configured
view. The generic `telemetry` module allocates the selected DE in an SHMTI
and writes the converted data.

Platform memory definitions provide the reserved telemetry memory region. The
SCMI Telemetry and generic telemetry configurations define the logical SHMTI
layout and agent-visible addresses within that region. Platform security and
memory protection remain outside `telemetry_client`.

## 8. Invalid Source Data

`smcf_service` reports whether a cached source sample is valid and whether its
timestamp is usable.

When a source sample is invalid, `telemetry_client` leaves the cleared DE
payload and zero timestamp in the returned data. This prevents stale source
data from being published as a current telemetry value.

`telemetry_client` returns source API and metric callback errors to the generic
`telemetry` module.

### 8.1 Error Handling

The main failure cases are:

| Condition | Result |
| --- | --- |
| Missing configuration or a zero payload size | Initialization fails with a data error. |
| Source API is not bound or is incomplete | Initialization fails with a state error. |
| Runtime buffer allocation fails | Initialization fails with a memory error. |
| DE or enabled-list index is out of range | The operation returns a range error. |
| Source API or metric processing fails | The error is returned to `telemetry`. |
| Source sample is marked invalid | The operation succeeds with cleared data. |

## 9. Planned Multi-Source Test DE

Multi-source support extends one DE configuration to reference a list of
platform sources. Its metric callback receives an ordered array of source
samples and the number of entries in that array. The following abstract
interfaces show the intended shape; they are not current public API names:

```c
typedef int (*multi_source_metric_callback)(
    const struct mod_smcf_service_source_sample *samples,
    size_t sample_count,
    struct mod_telemetry_de_data *de_data);

struct multi_source_de_config {
    const uint32_t *source_indices;
    size_t source_count;
    const char *name;
    multi_source_metric_callback process_metric;
};
```

A third test DE combines sensor and AMU samples to validate the multi-source
path. It is compiled or configured only when `BUILD_HAS_DEBUGGER` is enabled.
Release builds continue to expose only `sensor_max` and `sensor_avg`.

An illustrative configuration is:

```c
#ifdef BUILD_HAS_DEBUGGER
static const uint32_t test_sources[] = {
    SENSOR_SOURCE_IDX,
    AMU_SOURCE_IDX,
};

static const struct multi_source_de_config test_de_config = {
    .source_indices = test_sources,
    .source_count = FWK_ARRAY_SIZE(test_sources),
    .name = "multi_src_test",
    .process_metric = process_multi_source_test,
};
#endif /* BUILD_HAS_DEBUGGER */
```

For each enabled multi-source DE, `telemetry_client` fetches only the
configured sources into per-DE payload buffers and preserves their configured
order before invoking the metric callback.

Timestamp selection for a multi-source DE is platform-defined.
When line timestamping is enabled in the platform configuration,
`telemetry_client` must select one timestamp for the DE.
