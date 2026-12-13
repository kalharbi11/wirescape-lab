// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../port_state.h"
namespace multi_output {
// 16 audio channels in, the same 16 out: each outN is a per-voice passthrough of inN (see modules/output).
#define WS_MO_IN(n) ws::port("in" #n, "Ch " #n, WS2_AUDIO, WS2_SUM)
#define WS_MO_OUT(n) ws::port("out" #n, "Ch " #n, WS2_AUDIO)
struct MultiOutput {
 static constexpr uint32_t channel_count=16;
 static constexpr ws::Info info{"essentials.multi_output","Multi Out",1};
 static constexpr std::array inputs{WS_MO_IN(1),WS_MO_IN(2),WS_MO_IN(3),WS_MO_IN(4),WS_MO_IN(5),WS_MO_IN(6),WS_MO_IN(7),WS_MO_IN(8),
  WS_MO_IN(9),WS_MO_IN(10),WS_MO_IN(11),WS_MO_IN(12),WS_MO_IN(13),WS_MO_IN(14),WS_MO_IN(15),WS_MO_IN(16)};
 static constexpr std::array outputs{WS_MO_OUT(1),WS_MO_OUT(2),WS_MO_OUT(3),WS_MO_OUT(4),WS_MO_OUT(5),WS_MO_OUT(6),WS_MO_OUT(7),WS_MO_OUT(8),
  WS_MO_OUT(9),WS_MO_OUT(10),WS_MO_OUT(11),WS_MO_OUT(12),WS_MO_OUT(13),WS_MO_OUT(14),WS_MO_OUT(15),WS_MO_OUT(16)};
 static constexpr std::array<ws2_param,0>params{};
 void prepare(const ws::Setup&){}void reset(){}
 void process(ws::Block&b){
  const uint32_t channels=b.channels();
  for(uint32_t k=0;k<channel_count;++k){
   const auto in=b.in(k);auto out=b.out(k);out.set_channels(channels);
   const bool constant=in.constant();out.mark_constant(constant);const uint32_t n=constant?1u:b.frames();
   for(uint32_t c=0;c<channels;++c){const ws::Channel src=in.ch(c);float*dst=out.ch(c);for(uint32_t i=0;i<n;++i)dst[i]=src[i];}
  }
 }
 int save_state(ws::Writer w){return w.u32(1)?WS2_OK:WS2_CAPACITY;}
 int load_state(ws::Reader r){uint32_t version;if(!r.u32(version))return WS2_INVALID;return version==1?WS2_OK:WS2_UNSUPPORTED;}
};
#undef WS_MO_IN
#undef WS_MO_OUT
}
