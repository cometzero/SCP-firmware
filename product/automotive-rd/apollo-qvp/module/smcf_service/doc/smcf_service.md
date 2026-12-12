\ingroup GroupPLATFORMModule PLATFORM Product Modules
\addtogroup GroupSMCFService Apollo QVP SMCF Service

# Apollo QVP SMCF Service Module

## 1. Implemented Scope

`smcf_service` is the Apollo QVP service layer that sits between generic
SMCF data producers and source consumers. It owns the Apollo QVP view of SMCF
Monitor Group Instances (MGIs), Monitor Local Instances (MLIs), source
metadata, and the latest cached sample for each exported source.

The current implementation provides:

- an Apollo QVP static source catalog built from product configuration
- one source entry per exported MGI/MLI stream
- a read-oriented source API for generic `<client>` modules
- a control API retained for service-wide sampling control
- AMU and Sensor refresh paths using the existing SMCF driver APIs
- local service-owned cache entries for payload, sequence, timestamp, and state
- SMCF sample-ready notification handling
- power-domain transition handling for start and stop of MGI sampling
- debugger-only sample printing for integration-test, unit-test, and debug
  flows

The source API is intentionally generic. It does not expose client-specific
identifiers, shared-memory layout, protocol formats, or setter functions.
Those concerns belong to the `<client>` module that consumes the source API.

## 2. Architecture View

![SMCF service runtime](smcf_service_runtime.drawio.svg)

[smcf_service_runtime.drawio.svg](smcf_service_runtime.drawio.svg)

The diagram shows the SMCF producer path and the `smcf_service` cache refresh
boundary. Arrows show the direction of execution or data movement for the
refresh path:

1. `smcf` configures the MGI sample type, period, and data address.
2. `smcf_service` requests MGI sampling start through the platform wrapper.
3. `smcf` enables MGI sampling by calling `mgi_enable_sample()`.
4. SMCF hardware captures configured MLI data.
5. The DMA engine writes the raw sample into the configured SRAM buffer.
6. `smcf` handles the sample-complete interrupt and queues internal work.
7. The SMCF event path notifies registered users that a sample is ready.
8. `smcf_service` refreshes the cache entries belonging to the notifying MGI.
9. AMU sources are normalized into 64-bit counters.
10. Sensor sources are copied as ordered 32-bit sample words.
11. The service stores a caller-readable cache entry.

The start and collection phases are separate:

- SMCF element initialization prepares the sample type, sample period, monitor
  enable state, interrupt setup, and DMA read/write addresses.
- `start_sampling_all_mgis()` does not copy data. It calls the platform SMCF
  sampling API, which reaches `mgi_enable_sample()` in the `smcf` module.
- It does not issue a separate software DMA-start operation. DMA writes are a
  hardware result of an enabled MGI sample operation.
- Without `mgi_enable_sample()`, the MGI configuration is present but the
  periodic hardware sample operation is not enabled for that MGI, so normal
  periodic DMA writes for that MGI are not expected.
- The DMA write happens only after hardware performs a sample operation.
- `smcf_service` collects data later, after the SMCF sample-complete interrupt,
  framework event, and public sample-ready notification.

`<client>` modules are not part of the SMCF refresh loop. A `<client>` reads a
snapshot later through the source API.

The sampling control and debugger-only print path are shown separately:

![SMCF service sampling control](smcf_service_sampling_control.drawio.svg)

[smcf_service_sampling_control.drawio.svg](smcf_service_sampling_control.drawio.svg)

## 3. Source Model

### 3.1 Source Catalog

The source catalog is owned and exported by `smcf_service`. It
turns the Apollo QVP MGI/MLI configuration into platform monitoring sources that
clients can use without knowing the platform-specific MGI layout. Each catalog
entry represents one configured MGI/MLI stream and is identified publicly by a
product-specific platform source ID.

Clients use the catalog with platform source IDs defined by Apollo QVP product
configuration. They call `get_source_desc()` with a source ID to
discover the source name, type, payload size, and backing SMCF IDs. They use
the same source ID with `get_source_sample()` whenever they need
the latest cached payload.

The catalog is built once after all module element configuration has been
registered. It is owned by `smcf_service`; clients receive descriptor copies,
not pointers to service-owned catalog entries.

### 3.2 Current Apollo QVP Sources

The current Apollo QVP configuration exports five sources:

| Source ID | Source name | Backing data | Type |
| --- | --- | --- | --- |
| `PLATFORM_MONITORING_SOURCE_SMD_SENSOR` | `smd-sensor` | SMD expansion MGI/MLI | Sensor |
| `PLATFORM_MONITORING_SOURCE_AP_CL0_AMU` | `ap-cluster0-amu` | AP Cluster 0 MGI/MLI | AMU |
| `PLATFORM_MONITORING_SOURCE_AP_CL1_AMU` | `ap-cluster1-amu` | AP Cluster 1 MGI/MLI | AMU |
| `PLATFORM_MONITORING_SOURCE_AP_CL2_AMU` | `ap-cluster2-amu` | AP Cluster 2 MGI/MLI | AMU |
| `PLATFORM_MONITORING_SOURCE_AP_CL3_AMU` | `ap-cluster3-amu` | AP Cluster 3 MGI/MLI | AMU |

### 3.3 Source Descriptor

Each source descriptor contains:

- `plt_source_id`: product-specific platform monitoring source identifier
- `name`: human-readable source name from product configuration
- `type`: AMU or Sensor
- `smcf_mgi_id`: backing SMCF MGI element ID
- `smcf_mli_id`: backing SMCF MLI sub-element ID
- `payload_size_bytes`: payload size exposed by the source
- `supports_timestamp`: timestamp capability for the cached source

## 4. Configuration

The module is configured per element, with one element per SMCF MGI. Each MGI
element declares its backing SMCF element ID and the list of MLIs that should be
exported as service sources.

```c
struct mod_smcf_service_mgi_conf {
    fwk_id_t smcf_mgi_id;
    struct mod_smcf_service_mli_conf *mlis;
};

struct mod_smcf_service_mli_conf {
    enum platform_monitoring_source_id plt_source_id;
    enum mod_smcf_service_source_type_idx type;
    const char *name;
    size_t payload_size_bytes;
    bool supports_timestamp;
};
```

Configuration members:

| Member | Description |
| --- | --- |
| `smcf_mgi_id` | Backing SMCF MGI element ID. |
| `mlis` | Array of MLI entries exported as platform monitoring sources. |
| `plt_source_id` | Product-specific platform monitoring source ID assigned to this MLI. |
| `type` | Source type used to select the AMU or Sensor refresh path. |
| `name` | Source name assigned by product configuration. |
| `payload_size_bytes` | Number of payload bytes copied for this source. |
| `supports_timestamp` | Whether cache-refresh timestamps are reported as valid. |

Supported source types:

- `MOD_SMCF_SERVICE_SOURCE_TYPE_IDX_AMU`
- `MOD_SMCF_SERVICE_SOURCE_TYPE_IDX_SENSOR`

Example configuration:

```c
static const struct fwk_element element_table[] = {
    [SI0_SMCF_MGI_IDX_SMD_SMCF_EXPANSION_MGI] = {
        .name = "SMD_MGI",
        .sub_element_count = SI0_SMCF_SMD_SMCF_EXPANSION_MGI_MLI_IDX_COUNT,
        .data = &((struct mod_smcf_service_mgi_conf) {
            .smcf_mgi_id = FWK_ID_ELEMENT(
                FWK_MODULE_IDX_SMCF,
                SI0_SMCF_MGI_IDX_SMD_SMCF_EXPANSION_MGI),
            .mlis = (struct mod_smcf_service_mli_conf[]) {
                [SI0_SMCF_SMD_SMCF_EXPANSION_MGI_MLI_IDX_0] = {
                    .type = MOD_SMCF_SERVICE_SOURCE_TYPE_IDX_SENSOR,
                    .name = "smd-sensor",
                    .payload_size_bytes =
                        NUM_OF_SENSOR_VALUES * sizeof(uint32_t),
                    .supports_timestamp = true,
                },
            },
        }),
    },
    [SI0_SMCF_MGI_IDX_COUNT] = { 0 },
};
```

Adding or changing sources requires updating the Apollo QVP product
configuration. The service does not discover source topology dynamically.

## 5. Dependencies

The module binds to the following APIs:

| Provider module | API identifier | Purpose |
| --- | --- | --- |
| `MOD_SMCF_PLATFORM` | `MOD_SMCF_PLATFORM_API_IDX_SAMPLING_API` | Start and stop MGI sampling. |
| `MOD_AMU_SMCF_DRV` | `MOD_AMU_SMCF_DRV_API_IDX_DATA` | Read AMU counter data. |
| `MOD_SENSOR_SMCF_DRV` | `MOD_SENSOR_SMCF_DRV_API_IDX_GET_MULTIPLE_SAMPLES` | Read Sensor sample data. |

When notifications are enabled, the module subscribes to:

| Notification source | Notification ID | Purpose |
| --- | --- | --- |
| `MOD_SMCF` | `mod_smcf_notification_id_new_data_sample_ready` | Refresh sources under the notifying MGI. |
| `MOD_POWER_DOMAIN` | `MOD_PD_NOTIFICATION_IDX_POWER_STATE_TRANSITION` | Start or stop MGI sampling on system-top state changes. |

## 6. Exposed APIs

### 6.1 Control API

The control API is retained for service-wide sampling control:

```c
struct mod_smcf_service_control_api {
    int (*start_sampling_all_mgis)(void);
    int (*stop_sampling_all_mgis)(void);
};
```

The control API performs service-wide actions:

- `start_sampling_all_mgis()` starts sampling on every configured MGI.
- `stop_sampling_all_mgis()` stops sampling on every configured MGI.

This API is global to the service. A `<client>` should not use it unless that
client owns the platform policy for starting or stopping all exposed sources.

### 6.2 Source API

The source API is the preferred interface for generic `<client>` modules:

```c
struct mod_smcf_service_source_api {
    int (*get_source_count)(uint32_t *count);
    int (*get_source_desc)(
        enum platform_monitoring_source_id plt_source_id,
        struct mod_smcf_service_source_desc *desc);
    int (*get_source_sample)(
        enum platform_monitoring_source_id plt_source_id,
        struct mod_smcf_service_source_sample *sample);
};
```

The source API provides read access to the source catalog and to caller-owned
sample copies. It does not expose service-owned cache pointers.

### 6.3 Debug API

The debug API is compiled only when `BUILD_HAS_DEBUGGER` is enabled. It is used
for integration-test, unit-test, and debug flows, and is not part of the
release-build API surface:

```c
struct mod_smcf_service_debug_api {
    int (*toggle_print)(void);
};
```

- `toggle_print()` toggles service-side sample printing for integration-test,
  unit-test, and debug flows.
- Release builds do not expose `MOD_SMCF_SERVICE_API_IDX_DEBUG`.

### 6.4 Source Sample

The source sample structure combines the copied payload and runtime state:

```c
struct mod_smcf_service_source_sample {
    void *payload;
    size_t payload_size_bytes;
    uint64_t timestamp;
    uint32_t sequence;
    bool valid;
    bool enabled;
    bool timestamp_enabled;
};
```

The caller owns `payload` and passes its capacity in `payload_size_bytes`.
On success, `get_source_sample()` updates `payload_size_bytes` with the copied
payload size.

## 7. Runtime Behavior

### 7.1 Initialization and Binding

The initialization and bind flow is:

```text
smcf_service_init()
  -> read SMCF element count
  -> allocate the MGI configuration table

smcf_service_element_init()
  -> store one MGI configuration pointer

smcf_service_bind()
  -> build the flat source catalog
  -> bind smcf_platform, amu_smcf_drv, and sensor_smcf_drv APIs
```

After bind completes, the source catalog is available through the source API.

### 7.2 Sample-Ready Notification Path

When an MGI sample completes, the generic `smcf` module emits a
`mod_smcf_notification_id_new_data_sample_ready` notification. `smcf_service`
subscribes to that notification for each configured MGI.

The service refresh path is:

```text
smcf_service_process_notification()
  -> smcf_service_process_new_sample()
  -> smcf_service_refresh_source_internal()
  -> smcf_service_capture_amu_source()
       or
     smcf_service_capture_sensor_source()
```

`smcf_service_process_new_sample()` refreshes every configured MLI source under
the notifying MGI.

### 7.3 AMU Source Handling

AMU sources use the AMU SMCF driver:

```text
smcf_service_capture_amu_source()
  -> amu_smcf_drv.get_counters()
  -> smcf.get_data()
```

The AMU driver returns 64-bit counter values. `smcf_service` copies those
values into its source cache as raw payload bytes. The cached AMU payload size
is:

```c
NUM_OF_AMU_COUNTERS * sizeof(uint64_t)
```

### 7.4 Sensor Source Handling

Sensor sources use the Sensor SMCF driver:

```text
smcf_service_capture_sensor_source()
  -> sensor_smcf_drv.get_samples()
  -> smcf.get_data()
```

The Sensor driver copies sample data into the caller-provided buffer.
`smcf_service` provides a local `uint32_t` array and then copies those values
into its source cache as raw payload bytes.

In this document, a sample word means one ordered 32-bit value returned by the
Sensor SMCF driver. The service does not reinterpret the words into physical
units. It preserves the driver order and exposes the bytes with the configured
payload size.

### 7.5 Cache Update

After a successful source capture, `smcf_service` updates:

```c
source->payload[]
source->valid = true
source->sequence++
source->timestamp = fwk_time_current()
```

The timestamp is a service-level timestamp taken when the cache is refreshed.
It is not a hardware timestamp read from the AMU or Sensor payload.

### 7.6 Power-Domain Transition Handling

The service subscribes to the system-top power-domain transition notification.
When the relevant domain enters an on state, the service starts sampling on all
configured MGIs. When it enters a stop state, the service stops sampling and
invalidates source cache entries for those MGIs.

The start request is an enable operation for hardware sampling. It does not
fetch payload data and it does not run the cache-refresh path. Payload data is
copied only after a later sample-complete notification.

## 8. Copy Semantics and Ownership

`smcf_service` owns the source cache. A `<client>` never receives a pointer to
that cache. Instead, it passes a caller-owned buffer to `get_source_sample()`.

The function validates:

1. `plt_source_id` identifies a valid platform monitoring source.
2. `sample` is not `NULL`.
3. `sample->payload` is not `NULL`.
4. `sample->payload_size_bytes` is large enough for the source payload.

The service then copies exactly the source payload size:

```c
fwk_str_memcpy(
    sample->payload,
    source->payload,
    source->desc.payload_size_bytes);
```

The sample returned to the caller contains:

- copied payload bytes in caller-owned memory
- copied payload size
- service-level timestamp
- sequence number
- valid state
- enabled state
- timestamp validity state

The returned `timestamp_enabled` field is true only when:

- the cached sample is valid
- the backing source is enabled
- the source descriptor reports timestamp support

## 9. Debug and Validation Behavior

The original print path is preserved for integration-test, unit-test, and debug
flows.
Printing is now separated from capture. The service first refreshes the source
cache and then optionally prints the cached sample.

FVP sample values are generated random test data. Current FVP validation can
check that notifications arrive, the service refresh path runs, payload bytes
are copied, sequence values change, and logs are produced. It cannot validate
that the payload values represent meaningful platform sensor or AMU readings.

## 10. Known Gaps and Assumptions

### 10.1 `<client>` Module

The source API is implemented, but a production `<client>` module still needs
to bind to it and map service sources into the client's own data model.

A typical `<client>` should:

1. Bind to `MOD_SMCF_SERVICE_API_IDX_SOURCE`.
2. Use the product source IDs required by the client data objects.
3. Call `get_source_desc()` for each required source ID.
4. Build a local mapping from client data objects to `plt_source_id` values.
5. Allocate payload buffers sized from `payload_size_bytes`.
6. Call `get_source_sample()` when it needs a source snapshot.
7. Use `valid`, `enabled`, `sequence`, and `timestamp_enabled` before
   publishing or consuming the payload.

The `<client>` should not duplicate the service-owned raw source cache. It may
keep client-owned state and converted data, but raw SMCF source ownership
remains in `smcf_service`.

### 10.2 Multi-Client Control

The source API is read-oriented and safe for multiple consumers at the API
level. The control API is service-wide. It starts or stops all MGIs and toggles
global printing.

If multiple clients need control over sampling, the service needs an explicit
policy before adding setter-style APIs. Possible future policies include:

- service-owned always-on sampling while the relevant power domain is on
- reference-counted source usage across clients
- platform-policy ownership outside individual clients

No single client should silently stop sources that another client still uses.

### 10.3 Raw Buffer Lifetime

In the normal Apollo QVP path, `smcf` owns the MGI interrupt. The interrupt path
queues internal event work. The service copies payload data later when the
SMCF sample-ready notification is delivered.

This means the raw SMCF SRAM buffer must remain valid from sample-complete IRQ
time until `smcf_service` copies the payload. If another DMA write updates the
same configured raw buffer before the service refresh runs, the service may
copy the newer sample instead of the sample that caused the interrupt.

The design assumes the SMCF sampling-rate is slow enough for queued event
processing, or that stronger sample validation is enabled.

### 10.4 SMCF Header Validation

The generic SMCF data path can validate sample headers, such as data-valid
state and start/end sample count IDs. The current Apollo QVP SMCF configuration
does not enable those header checks.

If torn or replaced samples must be detected, Apollo QVP should enable suitable
SMCF sample-header fields and validate that the SMCF data path checks them
around payload copying.

### 10.5 DMA and SRAM Coherency

MGI DMA writes raw samples into shared SRAM. SCP firmware later reads the same
sample through the configured read address view.

Correctness depends on the SRAM mapping being coherent or device-like for the
SCP view. The current SMCF data path does not perform explicit cache
maintenance before reading DMA-written sample data.

### 10.6 Hardware Timestamping

The current service timestamp is generated with `fwk_time_current()` when the
service cache is refreshed. AMU and Sensor drivers do not currently provide a
separate hardware timestamp through the service source API.

If hardware timestamps are required, the source descriptor and sample format
need to identify the timestamp origin and the low-level driver path must expose
that data.

### 10.7 Static Source Topology

The source catalog is static and derived from Apollo QVP product configuration.
Adding, removing, or renaming sources requires updating the service
configuration and any `<client>` mapping that consumes the affected sources.

## 11. Function Summary

| Function | Role |
| --- | --- |
| `smcf_service_init()` | Validates element count and allocates module-level tables. |
| `smcf_service_element_init()` | Stores per-MGI configuration. |
| `smcf_service_bind()` | Builds the source catalog and binds low-level APIs. |
| `smcf_service_process_bind_request()` | Provides the control, source, or debug API. |
| `smcf_service_start()` | Subscribes to SMCF and power-domain notifications. |
| `smcf_service_process_new_sample()` | Refreshes cached samples for the notifying MGI. |
| `smcf_service_process_pd_transition()` | Starts or stops MGI sampling on power transitions. |

## 12. Example Usage

### 12.1 Bring-Up and Integration-Test Flow

```c
const struct mod_smcf_service_control_api *ctrl_api;
const struct mod_smcf_service_debug_api *debug_api;

fwk_module_bind(
    FWK_ID_MODULE(FWK_MODULE_IDX_SMCF_SERVICE),
    FWK_ID_API(
        FWK_MODULE_IDX_SMCF_SERVICE,
        MOD_SMCF_SERVICE_API_IDX_CONTROL),
    &ctrl_api);

ctrl_api->start_sampling_all_mgis();

fwk_module_bind(
    FWK_ID_MODULE(FWK_MODULE_IDX_SMCF_SERVICE),
    FWK_ID_API(
        FWK_MODULE_IDX_SMCF_SERVICE,
        MOD_SMCF_SERVICE_API_IDX_DEBUG),
    &debug_api);

debug_api->toggle_print();
```

### 12.2 Generic `<client>` Source Flow

```c
const struct mod_smcf_service_source_api *source_api;
struct mod_smcf_service_source_desc desc;
struct mod_smcf_service_source_sample sample;
uint8_t payload[SMCF_SERVICE_SOURCE_PAYLOAD_BYTES];
uint32_t source_count;

fwk_module_bind(
    FWK_ID_MODULE(FWK_MODULE_IDX_SMCF_SERVICE),
    FWK_ID_API(
        FWK_MODULE_IDX_SMCF_SERVICE,
        MOD_SMCF_SERVICE_API_IDX_SOURCE),
    &source_api);

source_api->get_source_count(&source_count);
source_api->get_source_desc(PLATFORM_MONITORING_SOURCE_SMD_SENSOR, &desc);

sample.payload = payload;
sample.payload_size_bytes = sizeof(payload);
source_api->get_source_sample(
    PLATFORM_MONITORING_SOURCE_SMD_SENSOR, &sample);
```
