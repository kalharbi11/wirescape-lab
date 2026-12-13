// SPDX-License-Identifier: GPL-3.0-only
#include "../../tests/native/abi2/allocation_watch.h"
#include "../../tests/native/abi2/dsp_fixture.h"
#include "../../tests/native/abi2/test_modules.h"
#include "engine2.h"
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/asan_interface.h>
#endif
using namespace wirescape::engine2;
template<uint32_t Delay>struct LatencyTap {
 static constexpr ws::Info info{"test.latency","Latency",1};
 static constexpr std::array inputs{ws::port("signal","Signal"),ws::port("event","Event",WS2_EV_NOTES,WS2_POLY,0,nullptr,WS2_EVENT)};
 static constexpr std::array outputs{ws::port("signal","Signal"),ws::port("event","Event",WS2_EV_NOTES,WS2_POLY,0,nullptr,WS2_EVENT)};
 static constexpr std::array params{ws::param("gain","Gain",0,1,1)};
 void prepare(const ws::Setup&){}void reset(){}
 uint32_t latency_frames()const{return Delay;}
 void process(ws::Block&b){b.out(0).set_channels(1);b.out(0).mark_constant();b.out(0).ch(0)[0]=b.in(0).value(0,0);b.out(1).set_channels(0);for(auto&e:b.events())VERIFY(b.emit(1,e));}
};
struct Rows:ws2test::Rows {
 static inline int prepares=0;
 void prepare(const ws::Setup&s){++prepares;ws2test::Rows::prepare(s);}
};
static void latency(){
 Engine e;VERIFY(e.add_node(1,ws::Module<LatencyTap<7>>::descriptor()));VERIFY(e.add_node(2,ws::Module<LatencyTap<11>>::descriptor()));
 VERIFY(e.add_node(3,ws::Module<LatencyTap<99>>::descriptor()));VERIFY(e.add_node(4,ws::Module<LatencyTap<101>>::descriptor()));VERIFY(e.add_node(5,ws::Module<LatencyTap<1000>>::descriptor()));VERIFY(e.add_node(6,ws::Module<LatencyTap<13>>::descriptor()));
 VERIFY(e.connect(1,0,2,0));VERIFY(e.modulate(3,0,2,0,.1f));VERIFY(e.connect(4,1,2,1));
 VERIFY(e.output(2,0,0));VERIFY(e.output(6,0,1));VERIFY(e.output(1,0,1));VERIFY(e.prepare());
 VERIFY(e.latency_frames(0)==18);VERIFY(e.latency_frames(1)==13);VERIFY(e.latency_frames(2)==0);VERIFY(e.latency_frames(32)==0);VERIFY(e.meter().latency_frames==18);VERIFY(e.feedback_loops().empty());
 for(uint32_t delay:{1u,32u,256u}){
  Config c;c.feedback_block=delay;Engine loop(c);VERIFY(loop.add_node(1,ws::Module<LatencyTap<7>>::descriptor()));VERIFY(loop.add_node(2,ws::Module<LatencyTap<11>>::descriptor()));VERIFY(loop.add_node(3,ws::Module<LatencyTap<13>>::descriptor()));
  VERIFY(loop.connect(1,0,1,0));VERIFY(loop.connect(2,0,3,0));VERIFY(loop.connect(2,1,3,1));VERIFY(loop.connect(3,1,2,1));VERIFY(loop.output(1,0,0));VERIFY(loop.output(3,0,1));VERIFY(loop.prepare());
  VERIFY(loop.latency_frames(0)==7);VERIFY(loop.latency_frames(1)==24);VERIFY(loop.meter().latency_frames==24);
  auto loops=loop.feedback_loops();VERIFY(loops.size()==2);for(auto&l:loops)VERIFY(l.delay_frames==delay);
  VERIFY(loops[0].nodes==std::vector<uint32_t>({1}));VERIFY(loops[1].nodes==std::vector<uint32_t>({2,3}));
 }
 Engine large;VERIFY(large.add_node(1,ws::Module<LatencyTap<UINT32_MAX>>::descriptor()));VERIFY(large.add_node(2,ws::Module<LatencyTap<11>>::descriptor()));VERIFY(large.connect(1,0,2,0));VERIFY(large.output(2,0,0));VERIFY(large.prepare());VERIFY(large.latency_frames(0)==UINT32_MAX);
}
struct DynamicLatency {
    static constexpr ws::Info info{"test.dynamic_latency", "Dynamic latency", 1};
    static constexpr std::array inputs{ws::port("signal", "Signal")};
    static constexpr std::array outputs{ws::port("signal", "Signal")};
    static constexpr std::array params{
        ws::param("frames", "Frames", 0, 64, 7, "frames", WS2_STEPPED | WS2_AUTOMATABLE, WS2_LINEAR, 0, 4, 1)};
    std::atomic<uint32_t> published{7};
    void prepare(const ws::Setup &) { published.store(7, std::memory_order_relaxed); }
    void reset() {}
    uint32_t latency_frames() const { return published.load(std::memory_order_relaxed); }
    void process(ws::Block &b) {
        published.store(static_cast<uint32_t>(b.param(0).value(0, b.frames() - 1)), std::memory_order_relaxed);
        b.out(0).set_channels(1);
        b.out(0).mark_constant();
        b.out(0).ch(0)[0] = b.in(0).value(0, 0);
    }
};
static void dynamic_latency() {
    auto graph = [](Engine &e) {
        VERIFY(e.add_node(1, ws::Module<DynamicLatency>::descriptor()));
        VERIFY(e.add_node(2, ws::Module<LatencyTap<11>>::descriptor()));
        VERIFY(e.add_node(3, ws::Module<LatencyTap<13>>::descriptor()));
        VERIFY(e.connect(1, 0, 2, 0));
        VERIFY(e.output(2, 0, 0));
        VERIFY(e.output(1, 0, 1));
        VERIFY(e.output(3, 0, 1));
        VERIFY(e.register_producer() == 0);
        VERIFY(e.prepare());
    };
    Engine live;
    graph(live);
    VERIFY(live.latency_frames(0) == 18 && live.latency_frames(1) == 13);
    float left[17]{}, right[17]{};
    float *outputs[]{left, right};
    auto change = [&](float frames) {
        ws2_event event{};
        event.struct_size = sizeof(event);
        event.type = WS2_PARAM;
        event.index = 0;
        event.value = frames;
        VERIFY(live.enqueue(0, 1, WS2_DIRECT_PORT, event, 0, Timing::Immediate) == WS2_OK);
        VERIFY(live.render(outputs, 2, 17) == WS2_OK);
    };
    change(23);
    VERIFY(live.latency_frames(0) == 18); // Still the prepared reporting snapshot.
    {
        allocation_watch::Scope watch;
        live.refresh_latency();
        VERIFY(watch.allocations() == 0);
    }
    VERIFY(live.latency_frames(0) == 34 && live.latency_frames(1) == 23);
    VERIFY(live.meter().latency_frames == 34);
    change(31);
    VERIFY(live.latency_frames(0) == 34);
    Engine candidate;
    graph(candidate);
    VERIFY(candidate.latency_frames(0) == 18);
    std::atomic<bool> done{false}, success{false};
    std::thread control([&] {
        success.store(live.replan(candidate, 16000000), std::memory_order_release);
        done.store(true, std::memory_order_release);
    });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!done.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline) {
        VERIFY(live.render(outputs, 2, 17) == WS2_OK);
        std::this_thread::yield();
    }
    control.join();
    VERIFY(success.load(std::memory_order_acquire));
    VERIFY(live.latency_frames(0) == 42 && live.latency_frames(1) == 31);
    VERIFY(live.meter().latency_frames == 42);
    {
        allocation_watch::Scope watch;
        live.refresh_latency();
        VERIFY(watch.allocations() == 0);
    }
    VERIFY(live.latency_frames(0) == 42 && live.latency_frames(1) == 31);
}
// Replan with a caller-supplied callback so a reference engine advances by
// exactly the same samples during publication as it does before and after.
template<class Render> static void staged_replan(Engine &live, Engine &candidate, Render block) {
    std::atomic<bool> done{false};
    bool accepted = false;
    std::thread control([&] {
        accepted = live.replan(candidate, 16000000);
        done.store(true, std::memory_order_release);
    });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    do { block(); std::this_thread::yield(); }
    while (!done.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline);
    control.join();
    VERIFY(accepted);
}
static void continuity(uint32_t frames,uint32_t channels){
 Engine a,b;
 auto build=[&](Engine &e,uint8_t rows){
  VERIFY(e.add_node(1,ws::Module<ws2ports::Vco>::descriptor()));VERIFY(e.add_node(2,ws::Module<ws2ports::Vcf>::descriptor()));
  VERIFY(e.add_node(9,ws::Module<Rows>::descriptor(),{rows}));VERIFY(e.add_node(10,ws::Module<LatencyTap<0>>::descriptor()));
  VERIFY(e.set_channels(1,channels));VERIFY(e.connect(1,0,2,0));VERIFY(e.output(2,1,0));VERIFY(e.register_producer()==0);VERIFY(e.prepare());
 };
 build(a,3);build(b,3);
 float x[256]{},y[256]{};float*xo[]={x};float*yo[]={y};
 auto block=[&](){allocation_watch::ThreadScope watch;VERIFY(a.render(xo,1,frames)==WS2_OK);VERIFY(b.render(yo,1,frames)==WS2_OK);VERIFY(watch.allocations()==0);VERIFY(std::memcmp(x,y,frames*sizeof(float))==0);};
 for(int i=0;i<7;++i)block();
 {Engine candidate;build(candidate,2);staged_replan(a,candidate,block);}
 VERIFY(a.meter().frame==b.meter().frame);
 {Engine candidate;build(candidate,2);staged_replan(a,candidate,block);}
 const int before=Rows::prepares;
 {Engine invalid;VERIFY(!invalid.add_node(9,ws::Module<Rows>::descriptor(),{0}));VERIFY(!a.replan(invalid,16000000));}
 VERIFY(Rows::prepares==before);
 for(int i=0;i<11;++i)block();VERIFY(a.meter().faults==0);
 ws2_event event{};event.struct_size=sizeof(event);event.type=WS2_NOTE_ON;event.value=1;event.channel=0;event.note_id=1;
 VERIFY(a.enqueue(0,10,1,event,a.meter().frame)==WS2_OK);block();Outgoing out;VERIFY(a.pop_egress(out));VERIFY(out.node==10&&out.port==1&&out.event.type==WS2_NOTE_ON);
 {Engine candidate;build(candidate,3);staged_replan(a,candidate,block);}
 VERIFY(a.latency_frames(0)==0);VERIFY(a.enqueue(0,10,1,event,a.meter().frame)==WS2_OK);block();VERIFY(a.pop_egress(out));
}
// Replacement preserves telemetry identity; invalid candidate taps are refused.
static void telemetry_replacement(){
  auto build=[](Engine &e,uint8_t rows){
    VERIFY(e.add_node(9,ws::Module<Rows>::descriptor(),{rows}));
    VERIFY(e.add_node(10,ws::Module<LatencyTap<0>>::descriptor()));
    VERIFY(e.register_producer()==0);
    VERIFY(e.set_telemetry_taps({Tap{Tap::EventOut,10,1},Tap{Tap::Param,10,0},Tap{Tap::Output,9,0}}));
    VERIFY(e.prepare());
  };
  Engine e;build(e,3);
  float audio[17]{};float*out[]={audio};float values[3]{};uint32_t counts[3]{};uint64_t frame=999;
  auto block=[&]{VERIFY(e.render(out,1,17)==WS2_OK);};
  block();
  VERIFY(e.read_telemetry(values,counts,3,frame)==3&&frame==17&&counts[0]==0&&values[1]==1);
  for(uint8_t rows:{uint8_t{2},uint8_t{3}}){
    Engine candidate;build(candidate,rows);staged_replan(e,candidate,block);
    block();
    VERIFY(e.read_telemetry(values,counts,3,frame)==3&&frame==e.meter().frame&&counts[0]==0&&values[1]==1);
    ws2_event note{};note.struct_size=sizeof(note);note.type=WS2_NOTE_ON;note.value=1;note.channel=0;note.note_id=1;
    VERIFY(e.enqueue(0,10,1,note,e.meter().frame)==WS2_OK);block();
    VERIFY(e.read_telemetry(values,counts,3,frame)==3&&frame==e.meter().frame);
    VERIFY(counts[0]==1&&values[1]==1);
    Outgoing emitted;VERIFY(e.pop_egress(emitted)&&emitted.node==10&&emitted.port==1);
  }
  Engine removed,invalid;
  VERIFY(removed.add_node(9,ws::Module<Rows>::descriptor(),{3}));
  VERIFY(removed.set_telemetry_taps({Tap{Tap::Output,9,2}}));VERIFY(removed.prepare());
  VERIFY(invalid.add_node(9,ws::Module<Rows>::descriptor(),{2}));
  VERIFY(!invalid.set_telemetry_taps({Tap{Tap::Output,9,2}}));VERIFY(!removed.replan(invalid,16000000));
  VERIFY(removed.render(out,1,17)==WS2_OK);
  VERIFY(removed.read_telemetry(values,counts,3,frame)==1&&frame==17);
}
struct Feedback {
 static constexpr ws::Info info{"test.loop","Loop",1};
 static constexpr std::array inputs{ws::port("in","In")};static constexpr std::array outputs{ws::port("out","Out")};static constexpr std::array<ws2_param,0>params{};
 void prepare(const ws::Setup&){}void reset(){}
 void process(ws::Block&b){b.out(0).set_channels(1);b.out(0).mark_constant(false);for(uint32_t i=0;i<b.frames();++i)b.out(0).ch(0)[i]=.5f*b.in(0).value(0,i)+(b.frame_position()+i==0?1.f:0.f);}
};
static void feedback_continuity(){
 Engine a,b,candidate;
 auto build=[](Engine &e,uint8_t rows){VERIFY(e.add_node(1,ws::Module<Feedback>::descriptor()));VERIFY(e.add_node(9,ws::Module<Rows>::descriptor(),{rows}));VERIFY(e.connect(1,0,1,0));VERIFY(e.output(1,0,0));VERIFY(e.prepare());};
 build(a,3);build(b,3);build(candidate,2);
 float x[17]{},y[17]{};float*xo[]={x};float*yo[]={y};
 auto block=[&]{allocation_watch::ThreadScope watch;VERIFY(a.render(xo,1,17)==0);VERIFY(b.render(yo,1,17)==0);VERIFY(std::memcmp(x,y,sizeof(x))==0);VERIFY(watch.allocations()==0);};
 for(int i=0;i<10;++i){if(i==3)staged_replan(a,candidate,block);block();}
}
// 0031 §4: the engine lends prepare-time scratch and takes it back when prepare returns.
template<size_t Bytes,size_t Align>struct ScratchProbe {
 static constexpr ws::Info info{"test.scratch","Scratch",1};
 static constexpr std::array inputs{ws::port("in","In")};static constexpr std::array outputs{ws::port("out","Out")};static constexpr std::array<ws2_param,0>params{};
 static inline int prepares=0;static inline bool fail=false;static inline void*ptr=nullptr;static inline size_t bytes=0;
 static ws2_memory memory_requirements(const ws2_config&){ws2_memory m{};m.struct_size=sizeof(m);m.scratch_bytes=Bytes;m.scratch_alignment=Align;return m;}
 bool prepare(const ws::Setup&s){++prepares;auto v=s.scratch();ptr=v.ptr;bytes=v.bytes;if(v.ptr)std::memset(v.ptr,0xA5,v.bytes);return !fail;}
 void reset(){}
 void process(ws::Block&b){b.out(0).set_channels(1);b.out(0).mark_constant();b.out(0).ch(0)[0]=0;}
};
static void scratch_provided(){
 using M=ScratchProbe<4096,64>;
 {Engine e;VERIFY(e.add_node(1,ws::Module<M>::descriptor()));VERIFY(e.output(1,0,0));VERIFY(e.prepare());
  VERIFY(M::ptr&&M::bytes==4096&&reinterpret_cast<uintptr_t>(M::ptr)%64==0);
#ifdef __SANITIZE_ADDRESS__
  VERIFY(__asan_address_is_poisoned(M::ptr)); // freed before prepare() returned
#endif
  {using Z=ScratchProbe<0,0>;Engine z;VERIFY(z.add_node(1,ws::Module<Z>::descriptor()));VERIFY(z.output(1,0,0));VERIFY(z.prepare());
   VERIFY(e.meter().setup_bytes==z.meter().setup_bytes);} // never on Instance::allocations
  float out[17]{};float*o[]={out};allocation_watch::Scope watch;VERIFY(e.render(o,1,17)==WS2_OK);VERIFY(watch.allocations()==0);}
 // Default alignment is 32 (raised from 0); a small alignment is raised to 32.
 {using D=ScratchProbe<100,0>;Engine e;VERIFY(e.add_node(1,ws::Module<D>::descriptor()));VERIFY(e.output(1,0,0));VERIFY(e.prepare());VERIFY(D::ptr&&reinterpret_cast<uintptr_t>(D::ptr)%32==0&&D::bytes==100);}
 {using D=ScratchProbe<100,4096>;Engine e;VERIFY(e.add_node(1,ws::Module<D>::descriptor()));VERIFY(e.output(1,0,0));VERIFY(e.prepare());VERIFY(reinterpret_cast<uintptr_t>(D::ptr)%4096==0);}
 // A failing prepare still frees (leak sanitizer / ASan would report otherwise).
 M::fail=true;{Engine e;bool ok=e.add_node(1,ws::Module<M>::descriptor())&&e.output(1,0,0)&&e.prepare();VERIFY(!ok);
#ifdef __SANITIZE_ADDRESS__
  VERIFY(__asan_address_is_poisoned(M::ptr));
#endif
 }M::fail=false;
 // Over the 64 MiB cap, a non-power-of-two alignment, and alignment above 4096 are refused.
 {using D=ScratchProbe<(size_t(64)<<20)+1,32>;Engine e;bool ok=e.add_node(1,ws::Module<D>::descriptor())&&e.output(1,0,0)&&e.prepare();VERIFY(!ok&&D::prepares==0);}
 {using D=ScratchProbe<64,48>;Engine e;bool ok=e.add_node(1,ws::Module<D>::descriptor())&&e.output(1,0,0)&&e.prepare();VERIFY(!ok&&D::prepares==0);}
 {using D=ScratchProbe<64,8192>;Engine e;bool ok=e.add_node(1,ws::Module<D>::descriptor())&&e.output(1,0,0)&&e.prepare();VERIFY(!ok&&D::prepares==0);}
 // Exactly the cap is accepted.
 {using D=ScratchProbe<(size_t(64)<<20),32>;Engine e;VERIFY(e.add_node(1,ws::Module<D>::descriptor())&&e.output(1,0,0)&&e.prepare()&&D::bytes==(size_t(64)<<20));}
}
// An edit that keeps a node does not prepare it again.
static void scratch_kept_node(){
 using M=ScratchProbe<4096,64>;
 auto build=[](Engine&e,bool extra){VERIFY(e.add_node(1,ws::Module<M>::descriptor()));if(extra)VERIFY(e.add_node(2,ws::Module<LatencyTap<0>>::descriptor()));VERIFY(e.output(1,0,0));VERIFY(e.register_producer()==0);VERIFY(e.prepare());};
 Engine live;build(live,false);
 float x[17]{};float*xo[]={x};auto block=[&]{VERIFY(live.render(xo,1,17)==WS2_OK);};
 block();
 Engine candidate;build(candidate,true);
 M::ptr=nullptr;const int before=M::prepares;
 staged_replan(live,candidate,block);
 VERIFY(M::prepares==before&&M::ptr==nullptr);
}
// A single-threaded host (Config::inline_adoption, the browser worklet) adopts
// inside replan()/refresh_latency(). Its output must be bit-identical to a
// threaded host whose render adopts the same layouts at the same block boundary:
// across an edit that removes a sounding node (tail) and adds one (ramp in),
// through the ramps, and across settling.
static void inline_adoption(){
 Config inline_cfg;inline_cfg.inline_adoption=true;
 auto build=[](Engine&e,bool edited){
  VERIFY(e.add_node(1,ws::Module<ws2ports::Vco>::descriptor()));VERIFY(e.add_node(2,ws::Module<ws2ports::Vcf>::descriptor()));
  VERIFY(e.connect(1,0,2,0));VERIFY(e.output(2,1,0));
  // Rows 9 changes config in the edit: a replacement that adopts its predecessor's state and
  // crossfades, plus a new modulation cable from it, next to a removed and an added node.
  VERIFY(e.add_node(9,ws::Module<Rows>::descriptor(),{uint8_t(edited?2:3)}));VERIFY(e.output(9,0,0));
  if(!edited){VERIFY(e.add_node(5,ws::Module<ws2ports::Vco>::descriptor()));VERIFY(e.output(5,0,0));}
  else{VERIFY(e.add_node(6,ws::Module<ws2ports::Vcf>::descriptor()));VERIFY(e.connect(1,0,6,0));VERIFY(e.output(6,1,0));
       VERIFY(e.modulate(9,0,2,0,.25f));}
  VERIFY(e.register_producer()==0);VERIFY(e.prepare());
 };
 Engine threaded,single(inline_cfg);build(threaded,false);build(single,false);
 static constexpr uint32_t frames=17;
 float x[frames]{},y[frames]{};float*xo[]={x};float*yo[]={y};
 auto lockstep=[&]{VERIFY(threaded.render(xo,1,frames)==WS2_OK);VERIFY(single.render(yo,1,frames)==WS2_OK);VERIFY(std::memcmp(x,y,sizeof(x))==0);};
 // Run op on a control thread while this thread renders the threaded engine, and
 // find the block that adopted (setup_bytes moves only on adoption). Then render
 // the single-thread engine through the same blocks, running op inline right
 // before that block, and compare every sample. Under load the render thread can miss
 // the three-block publication deadline; the engine then withdraws the layout unchanged,
 // so those blocks replay without the op and the op runs again.
 auto edit=[&](auto threaded_op,auto inline_op){
  for(int attempt=0;;++attempt){
   VERIFY(attempt<50);
   const auto before=threaded.meter().setup_bytes;
   std::vector<std::array<float,frames>>recorded;size_t adopted_at=SIZE_MAX;
   std::atomic<bool>done{false};bool accepted=false;
   std::thread control([&]{accepted=threaded_op();done.store(true,std::memory_order_release);});
   const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
   do{VERIFY(threaded.render(xo,1,frames)==WS2_OK);recorded.emplace_back();std::memcpy(recorded.back().data(),x,sizeof(x));
      if(adopted_at==SIZE_MAX&&threaded.meter().setup_bytes!=before)adopted_at=recorded.size()-1;std::this_thread::yield();}
   while(!done.load(std::memory_order_acquire)&&std::chrono::steady_clock::now()<deadline);
   control.join();VERIFY(adopted_at==SIZE_MAX||accepted);
   for(size_t k=0;k<recorded.size();++k){
    if(k==adopted_at){VERIFY(inline_op());VERIFY(single.meter().setup_bytes==threaded.meter().setup_bytes);}
    VERIFY(single.render(yo,1,frames)==WS2_OK);VERIFY(std::memcmp(recorded[k].data(),y,sizeof(y))==0);
   }
   if(adopted_at!=SIZE_MAX)return;
  }
 };
 for(int i=0;i<7;++i)lockstep();
 Engine threaded_candidate,single_candidate(inline_cfg);build(threaded_candidate,true);build(single_candidate,true);
 const auto live_bytes=single.meter().setup_bytes;
 edit([&]{return threaded.replan(threaded_candidate,16000000);},[&]{return single.replan(single_candidate,16000000);});
 const auto transition_bytes=single.meter().setup_bytes;VERIFY(transition_bytes>live_bytes); // node 5 is a fading tail
 for(int i=0;i<30;++i)lockstep(); // past the 5 ms ramps (240 frames)
 edit([&]{threaded.refresh_latency();return true;},[&]{single.refresh_latency();return true;});
 VERIFY(single.meter().setup_bytes<transition_bytes); // settled: the tail is gone
 for(int i=0;i<10;++i)lockstep();
 VERIFY(single.meter().faults==0&&threaded.meter().faults==0);
}
int main() {
    inline_adoption();
    latency();
    dynamic_latency();
    for (uint32_t frames : {1u, 17u, 256u})
        for (uint32_t channels : {1u, 4u, 16u}) continuity(frames, channels);
    telemetry_replacement();
    feedback_continuity();
    scratch_provided();
    scratch_kept_node();
    std::puts("PASS per-bus signal latency, SCC delays, staged continuity/rollback/callbacks/noalloc");
}
