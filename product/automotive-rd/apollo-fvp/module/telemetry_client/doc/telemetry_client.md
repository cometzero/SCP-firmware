\ingroup GroupPLATFORMModule PLATFORM Product Modules
\addtogroup GroupTelemetryClient telemetry_client

# telemetry_client Design

Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.

## Table of Contents

- [1. Purpose](#1-purpose)
- [2. Module Interaction](#2-module-interaction)
- [3. Static Configuration](#3-static-configuration)
  - [3.1 Apollo FVP Configuration](#31-apollo-fvp-configuration)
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
Event (DE) payloads consumed by the `telemetry` module.

The module owns:

- the static DE-to-source configuration
- metric conversion callbacks
- per-DE source and output buffers
- conversion of source samples into telemetry DE data

The module does not own:

- the `smcf_service` source cache or sampling control
- SCMI command processing
- SHMTI selection, allocation, or TDCF storage

## 2. Module Interaction

![telemetry_client module interaction](telemetry_client_interaction.svg)

Figure: telemetry_client module interaction

The interaction is:

1. `scmi_telemetry` validates SCMI commands and calls the `telemetry` module
   API.
2. `telemetry` calls the `telemetry_client` driver API to discover and read
   DEs. The `telemetry` module owns their enabled state.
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

### 3.1 Apollo FVP Configuration

The Apollo FVP FVP currently configures two sensor metrics against the same SMCF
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
terminator. `get_de_name()` truncates configured names to the buffer capacity
provided by its caller.

## 4. Source Setup

Source setup is split across the framework bind rounds:

```text
telemetry_client.bind(round 0)
  -> bind to the smcf_service source API

telemetry_client.bind(round 1)
  -> query smcf_service for each configured DE source description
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

After source setup completes in bind round 1, the `telemetry` module
calls `get_de_list()` during startup. `telemetry_client` then returns its
static DE descriptor table.

### 4.1 Runtime Storage

Runtime storage is indexed by the configured DE index:

```c
struct telemetry_client_ctx {
    uint32_t de_count;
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

`telemetry` calls `get_data()` with an ordered array of source-local DE indexes
and its entry count. The returned array follows the requested index order.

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
valid sample into the DE output buffer. Each result starts with a cleared
payload, a zero timestamp, and data validity cleared. Data is marked valid only
after the source and metric operation succeeds.

The `telemetry` module does not interpret the platform source payload
or calculate platform metrics.

### 5.1 Update Algorithm

The current single-source update can be represented by the following
pseudocode:

```text
for each de_index in requested_de_indices {
    de = configured_de(de_index);

    clear(de.raw_payload);
    clear(de.output_payload);
    de.timestamp = 0;
    de.data_valid = false;

    status = get_source_sample(de.source_idx, &sample);
    if (status != FWK_SUCCESS)
        return status;

    if (!sample.valid)
        continue;

    status = de.process_metric(&sample, &de.output);
    if (status != FWK_SUCCESS) {
        log_error(status);
        continue;
    }

    de.data_valid = true;
    if (sample.timestamp_enabled)
        de.timestamp = sample.timestamp;
}
```

Only valid samples are passed to a metric callback. The callback receives the
source payload and the already allocated DE output buffer. An unavailable
sample leaves only the affected DE result invalid, allowing later requested
DEs to be processed. A metric callback error is logged and handled in the same
way. A source API error is returned because the ordered result array could not
be fulfilled.

### 5.2 Timestamp Handling

`SCMI_TELEMETRY_DE_ATTR_1()` advertises whether a DE supports timestamps.
When enabling a DE, the SCMI request selects whether an individual timestamp
is required. These settings do not select the TDCF timestamp layout.

For the current single-source DEs, `telemetry_client` copies the source
timestamp when `sample.timestamp_enabled` is true. Otherwise, it returns a
zero timestamp. The `telemetry` module derives timestamp validity from the
configured timestamp layout and data validity.

The `telemetry` module's source configuration selects line or block timestamp
storage. Apollo FVP configures `uses_blk_ts = false`, so a timestamp-enabled DE
uses a line timestamp. Block timestamp sources are not supported by the
current `telemetry` module implementation.

## 6. Dynamic DE State

The `telemetry` module owns the enabled-index list for this source. The
`telemetry_client` driver does not publish `enable_de()` or `disable_de()`
hooks because it has no source-specific hardware activation work. Its
`get_data()` operation processes exactly the source-local indexes supplied by
the `telemetry` module.

During `TELEMETRY_RESET`, `scmi_telemetry` calls the `telemetry` module's
`telemetry_reset()` API. The `telemetry` module stops periodic updates,
releases each active DE's SHMTI allocation, clears timestamp and SHMTI state,
verifies that no SHMTI payload allocation remains, and resets enabled-DE state
and the current sampling rate. Static configuration remains unchanged,
allowing telemetry to be configured again after reset. No reset-specific
handling is added in `telemetry_client`.

Enabling or disabling a DE affects telemetry publication only. It does not
change SMCF sampling state.

## 7. SHMTI Ownership

`telemetry_client` returns converted DE data. It does not select an SHMTI,
allocate a TDCF offset, or write TDCF storage.

The SCMI telemetry configuration supplies each agent's SHMTI view.
`LIST_SHMTI` reports only the entries in the requesting agent's configured
view. The `telemetry` module allocates the selected DE in an SHMTI
and writes the converted data.

Platform memory definitions provide the reserved telemetry memory region. The
The `scmi_telemetry` and `telemetry` configurations define the logical SHMTI
layout and agent-visible addresses within that region. Platform security and
memory protection remain outside `telemetry_client`.

## 8. Invalid Source Data

`smcf_service` reports whether a cached source sample is valid and whether its
timestamp is usable.

When a source sample is invalid, `telemetry_client` leaves the cleared DE
payload and zero timestamp in the returned data and clears their validity.
Generic `telemetry` sets TDCF Data-invalid and clears Timestamp-valid for this
state. The consumer therefore does not interpret the cleared payload as a
valid zero measurement.

A source API failure is returned unchanged and is not converted into a normal
DE-invalid result. A metric callback failure is logged and leaves only that DE
invalid while later requested DEs continue to be processed.

### 8.1 Error Handling

The main failure cases are:

- Missing configuration or a zero payload size causes initialization to fail
  with a data error.
- An unbound or incomplete source API causes initialization to fail with a
  state error.
- A runtime buffer allocation failure causes initialization to fail with a
  memory error.
- An out-of-range source-local DE index causes the operation to return a range
  error.
- A source API failure is returned unchanged.
- A metric processing failure is logged and leaves that DE invalid.
- An invalid source sample returns success with cleared, invalid data.
- A later successful sample marks the DE valid again without a reset.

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
