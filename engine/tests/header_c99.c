/* SPDX-License-Identifier: MIT */
#include "wirescape/module2.h"
#include <stddef.h>
typedef char signal_header_at_zero[(offsetof(ws2_signal,struct_size)==0)?1:-1];
typedef char event_header_at_zero[(offsetof(ws2_event,struct_size)==0)?1:-1];
#define AFTER(T, A, B) typedef char T##_##B##_after_##A[(offsetof(T,B)>=offsetof(T,A)+sizeof(((T*)0)->A))?1:-1]
AFTER(ws2_process,transport,data_count);
AFTER(ws2_process,data_count,data);
AFTER(ws2_descriptor,latency_frames,data_slot_count);
AFTER(ws2_descriptor,data_slot_count,data_slots);
AFTER(ws2_descriptor,data_slots,adopt);
AFTER(ws2_descriptor,adopt,replace_fade_ms);
AFTER(ws2_process,data,readout_count);
AFTER(ws2_process,readout_count,readouts);
AFTER(ws2_descriptor,replace_fade_ms,readout_count);
AFTER(ws2_descriptor,readout_count,readouts);
/* Old offsets are unchanged: append only. */
#define OFFSET_OF_END(T, F) (offsetof(T,F)+sizeof(((T*)0)->F))
typedef char process_data_end_is_readout_start[(offsetof(ws2_process,readout_count)==OFFSET_OF_END(ws2_process,data))?1:-1];
typedef char descriptor_fade_end_is_readout_start[(offsetof(ws2_descriptor,readout_count)==OFFSET_OF_END(ws2_descriptor,replace_fade_ms))?1:-1];
AFTER(ws2_config,bytes,scratch);
AFTER(ws2_config,scratch,scratch_bytes);
AFTER(ws2_memory,alignment,scratch_bytes);
AFTER(ws2_memory,scratch_bytes,scratch_alignment);
/* Frozen copies of the pre-0031 structs: every old field keeps its offset (any ABI). */
typedef struct { uint32_t struct_size; double sample_rate; uint32_t max_block_frames,max_channels; uint64_t seed; const uint8_t *data; uint32_t bytes; } ws2_config_v0;
typedef struct { uint32_t struct_size; size_t fast_bytes,large_bytes,alignment; } ws2_memory_v0;
#define SAME_OFF(T, V, F) typedef char T##_##F##_same_offset[(offsetof(T,F)==offsetof(V,F))?1:-1]
SAME_OFF(ws2_config,ws2_config_v0,struct_size);
SAME_OFF(ws2_config,ws2_config_v0,sample_rate);
SAME_OFF(ws2_config,ws2_config_v0,max_block_frames);
SAME_OFF(ws2_config,ws2_config_v0,max_channels);
SAME_OFF(ws2_config,ws2_config_v0,seed);
SAME_OFF(ws2_config,ws2_config_v0,data);
SAME_OFF(ws2_config,ws2_config_v0,bytes);
SAME_OFF(ws2_memory,ws2_memory_v0,struct_size);
SAME_OFF(ws2_memory,ws2_memory_v0,fast_bytes);
SAME_OFF(ws2_memory,ws2_memory_v0,large_bytes);
SAME_OFF(ws2_memory,ws2_memory_v0,alignment);
typedef char config_scratch_past_v0[(offsetof(ws2_config,scratch)>=OFFSET_OF_END(ws2_config_v0,bytes))?1:-1];
typedef char memory_alignment_end_is_scratch_start[(offsetof(ws2_memory,scratch_bytes)==OFFSET_OF_END(ws2_memory,alignment))?1:-1];
typedef char memory_scratch_past_v0[(offsetof(ws2_memory,scratch_bytes)>=sizeof(ws2_memory_v0))?1:-1];
typedef char readout_max[(WS2_MAX_READOUTS==8u)?1:-1];
int main(void) {
    ws2_signal s={0}; ws2_event e={0}; ws2_process p={0}; ws2_descriptor d={0}; ws2_readout r={0}; ws2_config c={0}; ws2_memory m={0};
    s.struct_size=sizeof(s); e.struct_size=sizeof(e);
    p.struct_size=offsetof(ws2_process,data_count);
    d.struct_size=offsetof(ws2_descriptor,data_slot_count);
    return WS_ABI2_VERSION==2 && s.struct_size>0 && e.struct_size>0 &&
           p.struct_size<sizeof(p) && d.struct_size<sizeof(d) &&
           p.data_count==0 && p.data==NULL && d.data_slot_count==0 &&
           d.data_slots==NULL && d.adopt==NULL && d.replace_fade_ms==0 &&
           p.readout_count==0 && p.readouts==NULL && d.readout_count==0 && d.readouts==NULL &&
           c.scratch==NULL && c.scratch_bytes==0 && m.scratch_bytes==0 && m.scratch_alignment==0 &&
           r.struct_size==0 ? 0 : 1;
}
