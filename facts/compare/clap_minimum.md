<!-- SPDX-License-Identifier: GPL-3.0-only -->
# CLAP minimum: entry point, plugin functions and extensions

- Upstream: `https://github.com/free-audio/clap` (read-only clone, nothing copied into this repo)
- Pinned tag: `1.2.10` (newest release tag on the clone date)
- Pinned commit SHA: `195b42a004144fab0b3cf95e9c067187d15365b7`
- Machine: owner's Windows laptop, Claude session
- Clone date (New York): 2026-12-04
- Method: header inspection at the pinned commit. All paths are relative to the upstream repository root. `not found in source` means the pinned source does not state it.

## Entry point and factory

| Item | Fact (quoted or named) | Source path:line |
| --- | --- | --- |
| Entry symbol | `CLAP_EXPORT extern const clap_plugin_entry_t clap_entry;` | `include/clap/entry.h:132` |
| Entry struct field: version | `clap_version_t clap_version; // initialized to CLAP_VERSION` | `include/clap/entry.h:62` |
| Entry function: init | `bool(CLAP_ABI *init)(const char *plugin_path);`; "Returns true on success" | `include/clap/entry.h:100, :87` |
| Entry function: deinit | `void(CLAP_ABI *deinit)(void);` | `include/clap/entry.h:118` |
| Entry function: get_factory | `const void *(CLAP_ABI *get_factory)(const char *factory_id);`; "Returns null if the factory is not provided." | `include/clap/entry.h:128, :122` |
| Export macro, Windows or Cygwin | Under `#if !defined(CLAP_EXPORT)` and `# if defined _WIN32 || defined __CYGWIN__`: `__attribute__((dllexport))` when `__GNUC__` is defined, else `__declspec(dllexport)` | `include/clap/private/macros.h:4-10` |
| Export macro, other platforms | `#if __GNUC__ >= 4 || defined(__clang__)` gives `CLAP_EXPORT __attribute__((visibility("default")))`; the remaining branch is `#define CLAP_EXPORT` (empty) | `include/clap/private/macros.h:11-16` |
| Calling convention macro | Under `#if !defined(CLAP_ABI)`: `# if defined _WIN32 || defined __CYGWIN__` gives `#define CLAP_ABI __cdecl`; otherwise `#define CLAP_ABI` (empty) | `include/clap/private/macros.h:20-26` |
| Version of the pinned headers | `CLAP_VERSION_MAJOR 1`, `CLAP_VERSION_MINOR 2`, `CLAP_VERSION_REVISION 10` | `include/clap/version.h:23-25` |
| Plugin factory id | `CLAP_PLUGIN_FACTORY_ID[] = "clap.plugin-factory"` | `include/clap/factory/plugin-factory.h:7` |

## Factory and descriptor

| Item | Fact (quoted or named) | Source path:line |
| --- | --- | --- |
| Factory function: get_plugin_count | `uint32_t(CLAP_ABI *get_plugin_count)(const struct clap_plugin_factory *factory);` | `include/clap/factory/plugin-factory.h:21` |
| Factory function: get_plugin_descriptor | `const clap_plugin_descriptor_t *(CLAP_ABI *get_plugin_descriptor)(`; "Returns null in case of error." | `include/clap/factory/plugin-factory.h:27, :25` |
| Factory function: create_plugin | `const clap_plugin_t *(CLAP_ABI *create_plugin)(`; takes factory, `const clap_host_t *host`, `const char *plugin_id` | `include/clap/factory/plugin-factory.h:36-38` |
| Factory thread rule | "Every method must be thread-safe." | `include/clap/factory/plugin-factory.h:13` |
| create_plugin and host callbacks | "The plugin is not allowed to use the host callbacks in the create method." | `include/clap/factory/plugin-factory.h:33` |
| Descriptor mandatory fields | "Mandatory fields must be set and must not be blank." | `include/clap/plugin.h:15` |
| Descriptor field: id | `const char *id;` marked "mandatory" | `include/clap/plugin.h:25` |
| Descriptor field: name | `const char *name;` marked "mandatory" | `include/clap/plugin.h:26` |
| Descriptor optional fields | vendor, url, manual_url, support_url, version, description ("can be null or blank") | `include/clap/plugin.h:27-32, :16` |
| Descriptor field: features | `const char *const *features;`; "The array of pointers must be null terminated." | `include/clap/plugin.h:38, :36` |
| Descriptor field: clap_version | `clap_version_t clap_version; // initialized to CLAP_VERSION` | `include/clap/plugin.h:13` |

## Plugin object and process call

| Item | Fact (quoted or named) | Source path:line |
| --- | --- | --- |
| Plugin struct field: desc | `const clap_plugin_descriptor_t *desc;` | `include/clap/plugin.h:42` |
| Plugin struct field: plugin_data | `void *plugin_data; // reserved pointer for the plugin` | `include/clap/plugin.h:44` |
| Plugin function: init | `bool(CLAP_ABI *init)(const struct clap_plugin *plugin);` thread tag `[main-thread]` | `include/clap/plugin.h:53, :52` |
| Plugin function: destroy | `void(CLAP_ABI *destroy)(const struct clap_plugin *plugin);` thread tag `[main-thread & !active]` | `include/clap/plugin.h:58, :57` |
| Plugin function: activate | `bool(CLAP_ABI *activate)(...double sample_rate, uint32_t min_frames_count, uint32_t max_frames_count);` `[main-thread & !active]` | `include/clap/plugin.h:68-71, :67` |
| Plugin function: deactivate | `void(CLAP_ABI *deactivate)(const struct clap_plugin *plugin);` `[main-thread & active]` | `include/clap/plugin.h:73, :72` |
| Plugin function: start_processing | `bool(CLAP_ABI *start_processing)(...)` `[audio-thread & active & !processing]` | `include/clap/plugin.h:78, :77` |
| Plugin function: stop_processing | `void(CLAP_ABI *stop_processing)(...)` `[audio-thread & active & processing]` | `include/clap/plugin.h:82, :81` |
| Plugin function: reset | `void(CLAP_ABI *reset)(...)` `[audio-thread & active]` | `include/clap/plugin.h:90, :89` |
| Plugin function: process | `clap_process_status(CLAP_ABI *process)(..., const clap_process_t *process);` `[audio-thread & active & processing]` | `include/clap/plugin.h:96-97, :95` |
| Plugin function: get_extension | `const void *(CLAP_ABI *get_extension)(const struct clap_plugin *plugin, const char *id);`; "returns null if not supported"; `[thread-safe]` | `include/clap/plugin.h:104, :99, :103` |
| Plugin function: on_main_thread | `void(CLAP_ABI *on_main_thread)(const struct clap_plugin *plugin);` `[main-thread]` | `include/clap/plugin.h:109, :108` |
| Which plugin functions may be null | not found in source | `include/clap/plugin.h (no statement)` |
| Process status values | `CLAP_PROCESS_ERROR = 0`, `CLAP_PROCESS_CONTINUE = 1`, `CLAP_PROCESS_CONTINUE_IF_NOT_QUIET = 2`, `CLAP_PROCESS_TAIL = 3`, `CLAP_PROCESS_SLEEP = 4` | `include/clap/process.h:12-26` |
| Process struct: audio and event members | `frames_count`, `audio_inputs`, `audio_outputs`, `audio_inputs_count`, `audio_outputs_count`, `in_events`, `out_events` | `include/clap/process.h:41, :51-54, :58, :61` |
| Process audio buffer counts | "they must have the same count as specified by clap_plugin_audio_ports->count()" | `include/clap/process.h:47-48` |

## Host object

| Item | Fact (quoted or named) | Source path:line |
| --- | --- | --- |
| Host struct field: host_data | `void *host_data; // reserved pointer for the host` | `include/clap/host.h:12` |
| Host fields: name, vendor, url, version | "name and version are mandatory." | `include/clap/host.h:14-18` |
| Host function: get_extension | `const void *(CLAP_ABI *get_extension)(const struct clap_host *host, const char *extension_id);` | `include/clap/host.h:25` |
| Host function: request_restart | `void(CLAP_ABI *request_restart)(const struct clap_host *host);` | `include/clap/host.h:30` |
| Host function: request_process | `void(CLAP_ABI *request_process)(const struct clap_host *host);` | `include/clap/host.h:35` |
| Host function: request_callback | `void(CLAP_ABI *request_callback)(const struct clap_host *host);` | `include/clap/host.h:46` |

## Plugin type feature strings

| Item | Fact (quoted or named) | Source path:line |
| --- | --- | --- |
| Feature string: instrument | `#define CLAP_PLUGIN_FEATURE_INSTRUMENT "instrument"`; comment: "Add this feature if your plugin can process note events and then produce audio" | `include/clap/plugin-features.h:16, :15` |
| Feature string: audio effect | `#define CLAP_PLUGIN_FEATURE_AUDIO_EFFECT "audio-effect"`; comment: "Add this feature if your plugin is an audio effect" | `include/clap/plugin-features.h:19, :18` |
| Feature string: note effect | `#define CLAP_PLUGIN_FEATURE_NOTE_EFFECT "note-effect"` | `include/clap/plugin-features.h:22` |
| Whether features are required for a plugin type | not found in source | `include/clap/plugin-features.h (no statement)` |

## Extensions: audio-ports, note-ports, params

| Item | Fact (quoted or named) | Source path:line |
| --- | --- | --- |
| audio-ports: extension id | `CLAP_EXT_AUDIO_PORTS[] = "clap.audio-ports"` | `include/clap/ext/audio-ports.h:16` |
| audio-ports: absent extension | "If the plugin does not implement this extension, it won't have audio ports." | `include/clap/ext/audio-ports.h:10` |
| audio-ports: plugin functions | `count(const clap_plugin_t *plugin, bool is_input)` and `get(plugin, index, is_input, clap_audio_port_info_t *info)`, both `[main-thread]` | `include/clap/ext/audio-ports.h:70-71, :75-79` |
| audio-ports: port info fields | `id`, `name[CLAP_NAME_SIZE]`, `flags`, `channel_count`, `port_type`, `in_place_pair` | `include/clap/ext/audio-ports.h:45-64` |
| audio-ports: port type strings | `CLAP_PORT_MONO[] = "mono"`, `CLAP_PORT_STEREO[] = "stereo"` | `include/clap/ext/audio-ports.h:17-18` |
| audio-ports: flags | `CLAP_AUDIO_PORT_IS_MAIN = 1 << 0`, `CLAP_AUDIO_PORT_SUPPORTS_64BITS = 1 << 1`, `CLAP_AUDIO_PORT_PREFERS_64BITS = 1 << 2`, `CLAP_AUDIO_PORT_REQUIRES_COMMON_SAMPLE_SIZE = 1 << 3` | `include/clap/ext/audio-ports.h:28-39` |
| audio-ports: sample size | "32 bits support is required for both host and plugins. 64 bits audio is optional." | `include/clap/ext/audio-ports.h:12` |
| audio-ports: when ports may change | "The plugin is only allowed to change its ports configuration while it is deactivated." | `include/clap/ext/audio-ports.h:14` |
| note-ports: extension id | `CLAP_EXT_NOTE_PORTS[] = "clap.note-ports"` | `include/clap/ext/note-ports.h:12` |
| note-ports: absent extension | "If the plugin does not implement this extension, it won't have note input or output." | `include/clap/ext/note-ports.h:9` |
| note-ports: plugin functions | `count(const clap_plugin_t *plugin, bool is_input)` and `get(plugin, index, is_input, clap_note_port_info_t *info)`, both `[main-thread]` | `include/clap/ext/note-ports.h:44-45, :49-53` |
| note-ports: port info fields | `id`, `supported_dialects`, `preferred_dialect`, `name[CLAP_NAME_SIZE]` | `include/clap/ext/note-ports.h:35-38` |
| note-ports: dialects | `CLAP_NOTE_DIALECT_CLAP = 1 << 0`, `CLAP_NOTE_DIALECT_MIDI = 1 << 1`, `CLAP_NOTE_DIALECT_MIDI_MPE = 1 << 2`, `CLAP_NOTE_DIALECT_MIDI2 = 1 << 3` | `include/clap/ext/note-ports.h:20-29` |
| note events (note on / off, param value, MIDI) | `CLAP_EVENT_NOTE_ON = 0`, `CLAP_EVENT_NOTE_OFF = 1`, `CLAP_EVENT_PARAM_VALUE = 5`, `CLAP_EVENT_MIDI = 10` | `include/clap/events.h:91-92, :108, :119` |
| params: extension id | `CLAP_EXT_PARAMS[] = "clap.params"` | `include/clap/ext/params.h:127` |
| params: absent extension | not found in source; upstream README example guards the call: `if (params)` before `params->count(plugin)` | `include/clap/ext/params.h (no statement)`; `README.md:54-60` |
| params: plugin functions | `count`, `get_info`, `get_value`, `value_to_text`, `text_to_value`, `flush` | `include/clap/ext/params.h:261, :266, :273, :280, :290, :304` |
| params: flush thread tag | `[active ? audio-thread : main-thread]` | `include/clap/ext/params.h:303` |
| params: info fields | `id`, `flags`, `cookie`, `name[CLAP_NAME_SIZE]`, `module[CLAP_PATH_SIZE]`, `min_value`, `max_value`, `default_value` | `include/clap/ext/params.h:213-255` |
| params: id stability | "Stable parameter identifier, it must never change." | `include/clap/ext/params.h:212` |
| params: value range | "Minimum plain value. Must be finite"; "Default plain value. Must be in [min, max] range." | `include/clap/ext/params.h:253-255` |
| params: info flags (first) | `CLAP_PARAM_IS_STEPPED = 1 << 0`, `CLAP_PARAM_IS_PERIODIC = 1 << 1`, `CLAP_PARAM_IS_HIDDEN = 1 << 2`, `CLAP_PARAM_IS_READONLY = 1 << 3`, `CLAP_PARAM_IS_BYPASS = 1 << 4`, `CLAP_PARAM_IS_AUTOMATABLE = 1 << 5` | `include/clap/ext/params.h:136-167` |
| params: host functions | `rescan`, `clear`, `request_flush` | `include/clap/ext/params.h:365, :369, :381` |

## Extensions an instrument and an effect need

| Item | Fact (quoted or named) | Source path:line |
| --- | --- | --- |
| Extensions an instrument plugin must provide (notes, params, audio-ports) | not found in source: no header states that an instrument must implement any extension; extensions are queried through `get_extension`, which "returns null if not supported"; as an example (not a requirement), the upstream template tags itself `CLAP_PLUGIN_FEATURE_INSTRUMENT` (`src/plugin-template.c:28`), returns audio-ports and note-ports from `get_extension`, and returns `NULL` for `CLAP_EXT_PARAMS` after `// TODO: add support to CLAP_EXT_PARAMS` (`src/plugin-template.c:284-291`) | `include/clap/plugin.h:99, :104`; `src/plugin-template.c:28, :284-291`; `README.md:54-60` |
| Extensions an effect plugin must provide | not found in source: no header states that an effect must implement any extension | `include/clap/plugin.h:99, :104` |
| Extensions that give an instrument note input and audio output | note-ports (note input) and audio-ports (audio output): each is absent unless the plugin implements it | `include/clap/ext/note-ports.h:9; include/clap/ext/audio-ports.h:10` |
| Extension that gives an effect audio input and output | audio-ports: absent unless the plugin implements it | `include/clap/ext/audio-ports.h:10` |

## Licence

| Item | Fact (quoted or named) | Source path:line |
| --- | --- | --- |
| Licence name | `MIT License` | `LICENSE:1` |
| Copyright line | `Copyright (c) 2021 Alexandre BIQUE` | `LICENSE:3` |
| Permission grant | "Permission is hereby granted, free of charge, to any person obtaining a copy" | `LICENSE:5` |
| Notice condition | "The above copyright notice and this permission notice shall be included in all" | `LICENSE:12` |
| Warranty | `THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND` | `LICENSE:15` |
