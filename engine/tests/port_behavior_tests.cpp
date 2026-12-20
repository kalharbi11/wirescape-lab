// SPDX-License-Identifier: GPL-3.0-only
#include "engine2.h"
#include "../../tests/native/abi2/dsp_fixture.h"
#include "../../tests/native/abi2/allocation_watch.h"
#include <cmath>
#include <memory>
using namespace wirescape::engine2;
static ws2_event note(uint32_t type,uint32_t source=1,int32_t id=7){ws2_event e{};e.struct_size=sizeof(e);e.type=type;e.key=69;e.note_id=id;e.source_id=source;e.channel=0;e.value=type==WS2_NOTE_ON?1.f:0.f;return e;}
static void adsr(){
 auto f=std::make_unique<DspFixture>(ws::Module<ws2ports::Adsr>::descriptor());f->ins[0].flags=WS2_CONSTANT;auto e=note(WS2_NOTE_ON);f->process.events={sizeof(ws2_event_list),1,&e};f->run(17);float held=f->output[0][0][16];
 e=note(WS2_NOTE_OFF,2);f->run(17);VERIFY(f->output[0][0][0]>held);held=f->output[0][0][16];e=note(WS2_NOTE_OFF,1,8);f->run(17);VERIFY(f->output[0][0][0]>held);held=f->output[0][0][16];e=note(WS2_NOTE_OFF);f->run(17);VERIFY(f->output[0][0][0]<held);
 f->reset();f->ins[0].flags=WS2_CONNECTED|WS2_CONSTANT;f->input[0][0][0]=0;e=note(WS2_NOTE_ON);f->run(17);for(int i=0;i<17;++i)VERIFY(f->output[0][0][i]==0);
 f->input[0][0][0]=1;e=note(WS2_NOTE_OFF);f->run(17);VERIFY(f->output[0][0][0]>0);held=f->output[0][0][16];f->input[0][0][0]=0;f->run(17);VERIFY(f->output[0][0][0]<held);
 auto poly=std::make_unique<DspFixture>(ws::Module<ws2ports::Adsr>::descriptor(),48000,4);poly->ins[0].flags=WS2_CONSTANT;e=note(WS2_NOTE_ON);e.channel=2;poly->process.events={sizeof(ws2_event_list),1,&e};poly->run(17);for(int c=0;c<4;++c)VERIFY((poly->output[0][c][0]>0)==(c==2));
}
static void lfo(){
 auto a=std::make_unique<DspFixture>(ws::Module<ws2ports::Lfo>::descriptor()),b=std::make_unique<DspFixture>(ws::Module<ws2ports::Lfo>::descriptor());VERIFY(a->parameter[3][0][0]==0);ws2_transport t{sizeof(t),WS2_PLAYING,300,.75,0,4,4,0,0};b->process.transport=&t;a->run(17);b->run(17);for(int i=0;i<17;++i)VERIFY(a->output[0][0][i]==b->output[0][0][i]);
 a->reset();b->reset();a->parameter[3][0][0]=1;b->process.transport=nullptr;b->parameter[3][0][0]=0;a->run(17);b->run(17);for(int i=0;i<17;++i)VERIFY(a->output[0][0][i]==b->output[0][0][i]);
 a->process.transport=&t;t.flags=0;t.beat=.25;a->run(17);for(int i=0;i<17;++i)VERIFY(a->output[0][0][i]==1);t.beat=.5;a->run(17);for(int i=0;i<17;++i)VERIFY(std::abs(a->output[0][0][i])<1.e-6f);t.flags=WS2_PLAYING;t.beat=0;a->run(17);VERIFY(a->output[0][0][0]==0&&a->output[0][0][1]>0);
}
static void vca(){
 for(uint32_t mask=0;mask<8;++mask){auto f=std::make_unique<DspFixture>(ws::Module<ws2ports::Vca>::descriptor(),48000,4);f->ins[0].flags=WS2_CONNECTED|((mask&1)?WS2_CONSTANT:0);f->ins[1].flags=WS2_CONNECTED|((mask&2)?WS2_CONSTANT:0);f->pars[0].flags=(mask&4)?WS2_CONSTANT:0;f->ins[2].flags=WS2_CONSTANT;
  for(int c=0;c<4;++c)for(int i=0;i<17;++i){f->input[0][c][i]=1.f+i*.125f;f->input[1][c][i]=.25f+i*.015625f;f->parameter[0][c][i]=.5f+i*.03125f;}f->run(17);VERIFY(bool(f->outs[0].flags&WS2_CONSTANT)==(mask==7));
  for(int c=0;c<4;++c)for(int i=0;i<(mask==7?1:17);++i)VERIFY(f->output[0][c][i]==f->input[0][c][(mask&1)?0:i]*f->input[1][c][(mask&2)?0:i]*f->parameter[0][0][(mask&4)?0:i]);
 }
}
// CV 2, its amount and the two ways to combine, per voice. Audio may be negative (a CV through the audio input).
static std::unique_ptr<DspFixture> vca_rig(bool cv1,bool cv2,float amount,float combine,uint32_t voices=4){
    auto f=std::make_unique<DspFixture>(ws::Module<ws2ports::Vca>::descriptor(),48000,voices);
    f->ins[1].flags=cv1?WS2_CONNECTED:WS2_CONSTANT;f->ins[2].flags=cv2?WS2_CONNECTED:WS2_CONSTANT;
    for(uint32_t c=0;c<voices;++c)for(int i=0;i<256;++i){
        f->input[0][c][i]=.5f-.005f*i;f->input[1][c][i]=cv1?.2f*(c+1)-.004f*i:1.f;f->input[2][c][i]=cv2?.6f-.005f*i:0.f;
    }
    f->parameter[0][0][0]=.8f;f->parameter[1][0][0]=amount;f->parameter[2][0][0]=combine;
    return f;
}
static void vca_two_sources(){
    for(int mask=0;mask<4;++mask)for(float amount:{0.f,.5f,1.f})for(float combine:{0.f,1.f}){
        const bool cv1=mask&1,cv2=mask&2;
        auto f=vca_rig(cv1,cv2,amount,combine);
        f->run();
        for(int c=0;c<4;++c)for(int i=0;i<256;++i){
            const float audio=f->input[0][c][i],one=f->input[1][c][cv1?i:0],two=f->input[2][c][cv2?i:0];
            if(!cv2){VERIFY(f->output[0][c][i]==audio*one*.8f);continue;} // exactly the old VCA, negative values included
            const float control=std::max(0.f,combine>0?one*(1-amount+amount*two):(cv1?one:0.f)+amount*two);
            VERIFY(std::abs(f->output[0][c][i]-audio*control*.8f)<1e-6f);
        }
    }
}
// Patching CV 2, unpatching it and switching Combine glide: with steady inputs no output sample jumps.
static void vca_no_clicks(){
    auto f=vca_rig(false,false,1,0,2);
    auto steady=[&](int port,float value,bool connected){f->ins[port].flags=WS2_CONSTANT|(connected?WS2_CONNECTED:0);for(int c=0;c<2;++c)f->input[port][c][0]=value;};
    steady(0,1,true);steady(1,1,false);steady(2,0,false);
    float last=.8f;
    auto settle=[&](float level){
        for(int block=0;block<4;++block){
            f->run(100);
            const bool constant=f->outs[0].flags&WS2_CONSTANT;
            for(int i=0;i<100;++i){const float v=f->output[0][1][constant?0:i];VERIFY(std::abs(v-last)<.02f);last=v;}
        }
        VERIFY(std::abs(last-level)<1e-5f);
    };
    settle(.8f);
    steady(2,.25f,true);settle(.2f);            // CV 2 alone sets the gain
    steady(1,1.f,true);settle(1.f);              // Add: 1 + .25
    f->parameter[2][0][0]=1;settle(.2f);         // Multiply: 1 * .25
    // The engine fades a removed cable to the unpatched value before it disconnects the port.
    for(int c=0;c<2;++c)for(int i=0;i<256;++i)f->input[2][c][i]=.25f*(255-i)/255;
    f->ins[2].flags=WS2_CONNECTED;f->run();
    for(int i=0;i<256;++i){const float v=f->output[0][1][i];VERIFY(std::abs(v-last)<.02f);last=v;}
    steady(2,0.f,false);settle(.8f);
}
// Low-pass gate modes (mode 1 Vactrol, 2 Combo, 3 Low-pass). Params: 0 gain, 1 cv2_amount, 2 combine, 3 mode, 4 decay.
static std::unique_ptr<DspFixture> lpg_rig(float mode,float gain,bool cv1){
    auto f=std::make_unique<DspFixture>(ws::Module<ws2ports::Vca>::descriptor(),48000,1);
    f->ins[1].flags=cv1?WS2_CONNECTED:WS2_CONSTANT;f->ins[2].flags=WS2_CONSTANT;f->ins[3].flags=WS2_CONNECTED;
    f->parameter[0][0][0]=gain;f->parameter[3][0][0]=mode;
    for(int i=0;i<256;++i){f->input[1][0][i]=1.f;f->input[3][0][i]=0.f;}
    return f;
}
static float lpg_block(DspFixture&f,uint32_t&clock,float hz,float*peak_out=nullptr){
    double energy=0;float peak=0;
    for(int i=0;i<256;++i)f.input[0][0][i]=std::sin(6.283185307f*hz*float(clock+i)/48000.f);
    clock+=256;f.run();
    for(int i=0;i<256;++i){const float v=f.output[0][0][i];VERIFY(std::isfinite(v));energy+=v*v;peak=std::max(peak,std::abs(v));}
    if(peak_out)*peak_out=peak;
    return float(std::sqrt(energy/256));
}
static void vca_lpg_modes(){
    for(float mode:{1.f,2.f,3.f}){
        // Open: control 1 passes a 100 Hz tone at about unity.
        auto f=lpg_rig(mode,1,true);uint32_t clock=0;float rms=0;
        for(int b=0;b<60;++b)rms=lpg_block(*f,clock,100);
        VERIFY(rms>.6f&&rms<.75f);
        // Closed: control 0 dies away within two seconds.
        for(int i=0;i<256;++i)f->input[1][0][i]=0.f;
        for(int b=0;b<400;++b)rms=lpg_block(*f,clock,100);
        VERIFY(rms<1e-3f);
        // Strike with the level at 0: a burst that then decays.
        auto s=lpg_rig(mode,0,false);clock=0;
        float before=lpg_block(*s,clock,220);VERIFY(before<1e-3f);
        s->input[3][0][0]=1.f;float first=lpg_block(*s,clock,220);s->input[3][0][0]=0.f;
        float later=0;for(int b=0;b<4;++b)later=std::max(later,lpg_block(*s,clock,220));
        float tail=0;for(int b=0;b<300;++b)tail=lpg_block(*s,clock,220);
        VERIFY(std::max(first,later)>.05f&&tail<std::max(first,later)*.05f);
    }
    // Combo closes darker than it opens: high tones fade sooner than low ones.
    // Decay calibration and darkening are kernel checks: modules/vca/tests.cpp.
    // Longer Decay holds the sound longer.
    auto held=[](float decay){auto f=lpg_rig(2,1,true);f->parameter[4][0][0]=decay;uint32_t clock=0;for(int b=0;b<40;++b)lpg_block(*f,clock,200);
        for(int i=0;i<256;++i)f->input[1][0][i]=0.f;float sum=0;for(int b=0;b<100;++b)sum+=lpg_block(*f,clock,200);return sum;};
    VERIFY(held(1.5f)>held(.06f)*2.f);
    // Switching VCA <-> Combo with steady audio does not jump, and VCA returns exactly.
    auto f=lpg_rig(0,1,true);f->ins[0].flags=WS2_CONNECTED|WS2_CONSTANT;f->input[0][0][0]=.5f;f->input[1][0][0]=.6f;f->ins[1].flags=WS2_CONNECTED|WS2_CONSTANT;
    f->run(64);float last=f->output[0][0][0];VERIFY(last==.5f*.6f);
    for(float mode:{2.f,3.f,1.f,0.f}){f->parameter[3][0][0]=mode;for(int b=0;b<20;++b){f->run(64);const bool c=f->outs[0].flags&WS2_CONSTANT;for(int i=0;i<64;++i){const float v=f->output[0][0][c?0:i];VERIFY(std::abs(v-last)<.02f);last=v;}}}
    VERIFY(last==.5f*.6f);
    // No allocation while gating.
    auto g=lpg_rig(2,1,true);{allocation_watch::Scope watch;uint32_t clock=0;for(int b=0;b<8;++b)lpg_block(*g,clock,300);VERIFY(watch.allocations()==0);}
}
static void vcf(){
 auto f=std::make_unique<DspFixture>(ws::Module<ws2ports::Vcf>::descriptor());f->input[0][0][0]=NAN;VERIFY(f->d->process(f->state,&f->process)==WS2_INVALID);for(int p=0;p<2;++p)VERIFY((f->outs[p].flags&WS2_CONSTANT)&&f->output[p][0][0]==0);
 auto g=std::make_unique<DspFixture>(ws::Module<ws2ports::Vcf>::descriptor());f->reset();g->reset();std::fill_n(f->input[0][0],256,0);std::fill_n(g->input[0][0],256,0);f->run(17);for(int p=0;p<2;++p)for(int i=0;i<17;++i)VERIFY(f->output[p][0][i]==0);f->reset();f->input[0][0][0]=INFINITY;g->input[0][0][0]=1.e6f;f->run(17);g->run(17);for(int p=0;p<2;++p)for(int i=0;i<17;++i)VERIFY(std::isfinite(f->output[p][0][i])&&f->output[p][0][i]==g->output[p][0][i]);
 ws2ports::Vcf dsp;dsp.reset();auto probe=std::make_unique<DspFixture>(ws::Module<ws2ports::Vcf>::descriptor(),48000,4);probe->process.frames=17;ws::Block block(probe->process);dsp.process(block);VERIFY(dsp.coefficient_recomputes==4);probe->parameter[0][0][0]=2000;dsp.process(block);VERIFY(dsp.coefficient_recomputes==8);dsp.process(block);VERIFY(dsp.coefficient_recomputes==8);probe->pars[0].flags=0;for(int i=0;i<17;++i)probe->parameter[0][0][i]=1000+100.f*i;dsp.process(block);VERIFY(dsp.coefficient_recomputes==76);
}
static void vco(){
 auto a=std::make_unique<DspFixture>(ws::Module<ws2ports::Vco>::descriptor()),b=std::make_unique<DspFixture>(ws::Module<ws2ports::Vco>::descriptor());for(auto*f:{a.get(),b.get()}){f->ins[0].flags=WS2_CONSTANT;std::fill_n(f->input[1][0],256,0);for(uint32_t p=3;p<6;++p)f->ins[p].flags=0; /* VCO v3 sync/FM unpatched */}auto e=note(WS2_NOTE_ON);a->process.events=b->process.events={sizeof(ws2_event_list),1,&e};a->run(17);b->run(17);b->process.events.count=0;e=note(WS2_NOTE_OFF);a->run(17);b->run(17);for(int i=0;i<17;++i)VERIFY(a->output[0][0][i]==b->output[0][0][i]);e=note(WS2_NOTE_CHOKE);a->run(17);b->run(17);
 // retired: intended sound change S7.9 (A63): CHOKE no longer resets phase.
 VERIFY(a->output[0][0][0]==b->output[0][0][0]);
 constexpr double tau=6.283185307179586476925286766559;
 for(int i=1;i<17;++i){
  const float expected=static_cast<float>(std::sin(tau*(34.*440.+i*220.)/48000.));
  if(a->output[0][0][i]!=expected){
   std::fprintf(stderr,"S7.9 VCO CHOKE first mismatch sample %d: actual %.9g expected %.9g\n",i,a->output[0][0][i],expected);
   VERIFY(a->output[0][0][i]==expected);
  }
 }
 a->process.events.count=0;a->ins[1].flags=WS2_CONNECTED|WS2_CONSTANT;a->input[1][0][0]=-1000;a->run(17);VERIFY(a->output[0][0][0]!=0);for(int i=1;i<17;++i)VERIFY(a->output[0][0][i]==a->output[0][0][0]);
}
struct Cv {
 static constexpr ws::Info info{"test.cv","CV",1};static constexpr std::array<ws2_port,0>inputs{};static constexpr std::array outputs{ws::port("cv","CV",WS2_CV_BI)};static constexpr std::array<ws2_param,0>params{};
 void prepare(const ws::Setup&){}void reset(){}void process(ws::Block&b){b.out(0).set_channels(b.channels());b.out(0).mark_constant();for(uint32_t c=0;c<b.channels();++c)b.out(0).ch(c)[0]=.75f;}
};
static void cv(){const ws2_descriptor*modules[]={ws::Module<ws2ports::Adsr>::descriptor(),ws::Module<ws2ports::Lfo>::descriptor(),ws::Module<ws2ports::Vca>::descriptor(),ws::Module<ws2ports::Vcf>::descriptor(),ws::Module<ws2ports::Vco>::descriptor()};
 for(auto*d:modules)for(uint32_t p=0;p<d->param_count;++p)if(!(d->params[p].flags&WS2_STEPPED)){VERIFY(d->params[p].flags&WS2_MODULATABLE);Engine e;VERIFY(e.add_node(1,ws::Module<Cv>::descriptor()));VERIFY(e.add_node(2,d));VERIFY(e.set_channels(1,4));if(d->input_count&&d->inputs[0].kind==WS2_SIGNAL)VERIFY(e.connect(1,0,2,0));VERIFY(e.modulate(1,0,2,p,.01f));VERIFY(e.output(2,0,0));VERIFY(e.prepare());float samples[256]{};float*out[]={samples};{allocation_watch::Scope watch;for(int i=0;i<3;++i)VERIFY(e.render(out,1,256)==WS2_OK);VERIFY(watch.allocations()==0);}VERIFY(e.meter().faults==0);for(float sample:samples)VERIFY(std::isfinite(sample));}
}

struct CvGate {
 static constexpr ws::Info info{"test.cv_gate","CV gate",1};
 static constexpr std::array<ws2_port,0> inputs{};
 static constexpr std::array outputs{ws::port("gate","Gate",WS2_GATE)};
 static constexpr std::array<ws2_param,0> params{};
 void prepare(const ws::Setup&){} void reset(){}
 void process(ws::Block&b){
  b.out(0).set_channels(b.channels());b.out(0).mark_constant(false);
  for(uint32_t c=0;c<b.channels();++c)for(uint32_t i=0;i<b.frames();++i)
   b.out(0).ch(c)[i]=((b.frame_position()+i)/512)%2==0?.75f:0.f;
 }
};
static void cv_new_ports(){
 const ws2_descriptor*modules[]={
  ws::Module<ws2ports::Mixer>::descriptor(),ws::Module<ws2ports::Noise>::descriptor(),
  ws::Module<ws2ports::Output>::descriptor(),ws::Module<ws2ports::ScaleOffset>::descriptor(),
  ws::Module<ws2ports::Slew>::descriptor(),ws::Module<ws2ports::Clock>::descriptor(),
  ws::Module<ws2ports::FunctionEnvelope>::descriptor(),ws::Module<ws2ports::Ladder>::descriptor()};
 uint32_t covered=0,expected=0;
 for(auto*d:modules)
  for(uint32_t p=0;p<d->param_count;++p)
   if(!(d->params[p].flags&WS2_STEPPED))++expected;
 for(auto*d:modules){
  for(uint32_t p=0;p<d->param_count;++p){
   const auto&param=d->params[p];
   if(param.flags&WS2_STEPPED){VERIFY(!(param.flags&WS2_MODULATABLE));continue;}
   VERIFY(param.flags&WS2_MODULATABLE);
   std::unique_ptr<Engine> engines[3];
   for(int variant=0;variant<3;++variant){
    engines[variant]=std::make_unique<Engine>();
    auto&e=*engines[variant];
    VERIFY(e.add_node(1,ws::Module<Cv>::descriptor()));
    VERIFY(e.add_node(2,d));
    VERIFY(e.add_node(3,ws::Module<CvGate>::descriptor()));
    VERIFY(e.set_channels(1,4));VERIFY(e.set_channels(2,4));VERIFY(e.set_channels(3,4));
    for(uint32_t port=0;port<d->input_count;++port){
     if(d->inputs[port].kind!=WS2_SIGNAL)continue;
     const bool gate=std::strcmp(d->id,"essentials.slew")==0||
                     std::strcmp(d->id,"essentials.function_envelope")==0;
     if(std::strcmp(d->id,"essentials.clock")!=0)
      VERIFY(e.connect(gate?3u:1u,0,2,port));
    }
    if(std::strcmp(d->id,"essentials.clock")==0&&p==3)
     VERIFY(e.set_parameter(2,p,.25f));
    // Function Envelope's hold only acts in Trigger mode (1); no-op while absent.
    if(std::strcmp(d->id,"essentials.function_envelope")==0&&std::strcmp(param.id,"hold")==0){
     uint32_t mode=3;
     for(uint32_t q=0;q<d->param_count;++q)if(std::strcmp(d->params[q].id,"mode")==0){mode=q;break;}
     if(mode<d->param_count)VERIFY(e.set_parameter(2,mode,1.f));
    }
    if(variant==1)VERIFY(e.modulate(1,0,2,p,.75f));
    if(variant==2){
     VERIFY(e.modulate(1,0,2,p,.6f));
     VERIFY(e.add_node(4,ws::Module<Cv>::descriptor()));
     VERIFY(e.set_channels(4,4));
     VERIFY(e.modulate(4,0,2,p,-.6f));
    }
    for(uint32_t channel=0;channel<4;++channel)VERIFY(e.output(2,0,channel));
    VERIFY(e.prepare());
   }
   bool changed=false;
   for(int block=0;block<240;++block){
    float data[3][4][256]{};
    for(int variant=0;variant<3;++variant){
     float*rows[]={data[variant][0],data[variant][1],data[variant][2],data[variant][3]};
     {allocation_watch::Scope watch;
      VERIFY(engines[variant]->render(rows,4,256)==WS2_OK);
      VERIFY(watch.allocations()==0);}
     VERIFY(engines[variant]->meter().faults==0);
    }
    for(int channel=0;channel<4;++channel)for(int i=0;i<256;++i){
     const float base=data[0][channel][i], altered=data[1][channel][i];
     VERIFY(std::isfinite(base)&&std::isfinite(altered));
     VERIFY(std::abs(data[2][channel][i]-base)<1.e-5f);
     changed|=std::abs(altered-base)>1.e-6f;
    }
   }
   VERIFY(changed);++covered;
  }
 }
 VERIFY(covered==expected); // expected = non-stepped params (17 on main: mixer 2, noise 1, output 0, scale 2, slew 2, clock 4, envelope 3, ladder 3)
 VERIFY(expected>0);
}

// Test-only WS2_MAX_PARAMS (128) SDK module: distinct IDs, real SDK prepare/process and high-index views.
struct Param64Probe {
    static constexpr ws::Info info{"test.param64", "Parameter cap probe", 1};
    static constexpr std::array<ws2_port, 0> inputs{};
    static constexpr std::array outputs{ws::port("out", "Out", WS2_CV_UNI)};
    static constexpr auto ids = [] {
        std::array<std::array<char, 5>, WS2_MAX_PARAMS> names{};
        for (uint32_t i = 0; i < WS2_MAX_PARAMS; ++i) {
            names[i][0] = 'p';
            names[i][1] = static_cast<char>('0' + i / 100);
            names[i][2] = static_cast<char>('0' + i / 10 % 10);
            names[i][3] = static_cast<char>('0' + i % 10);
            names[i][4] = '\0';
        }
        return names;
    }();
    static constexpr auto params = [] {
        std::array<ws2_param, WS2_MAX_PARAMS> values{};
        constexpr uint32_t flags = WS2_STEPPED | WS2_AUTOMATABLE;
        for (uint32_t i = 0; i < WS2_MAX_PARAMS; ++i)
            values[i] = ws::param(ids[i].data(), "Value", 0, 1, 0, "", flags, WS2_LINEAR, 0, 4, 1);
        return values;
    }();
    void prepare(const ws::Setup &) {}
    void reset() {}
    void process(ws::Block &b) {
        b.out(0).set_channels(1);
        b.out(0).mark_constant(false);
        const auto a = b.param(0).ch(0), z31 = b.param(31).ch(0);
        const auto z32 = b.param(32).ch(0), z63 = b.param(WS2_MAX_PARAMS - 1).ch(0);
        auto *out = b.out(0).ch(0);
        for (uint32_t i = 0; i < b.frames(); ++i) out[i] = 0.125f * (a[i] + z31[i] + z32[i] + z63[i]);
    }
};

static void param64_sdk() {
    const auto *d = ws::Module<Param64Probe>::descriptor();
    VERIFY(d->param_count == WS2_MAX_PARAMS);
    for (uint32_t i = 0; i < d->param_count; ++i) {
        VERIFY(std::strlen(d->params[i].id) == 4);
        for (uint32_t j = 0; j < i; ++j) VERIFY(std::strcmp(d->params[i].id, d->params[j].id) != 0);
    }
    Engine e;
    VERIFY(e.add_node(1, d));
    VERIFY(e.output(1, 0, 0));
    VERIFY(e.register_producer() == 0);
    VERIFY(e.prepare()); // invokes the SDK descriptor's real prepare callback
    auto push = [&](uint32_t index, uint64_t frame) {
        ws2_event event{};
        event.struct_size = sizeof(event);
        event.type = WS2_PARAM;
        event.index = index;
        event.channel = -1;
        event.value = 1.f;
        VERIFY(e.enqueue(0, 1, WS2_DIRECT_PORT, event, frame) == WS2_OK);
    };
    push(0, 0);
    push(31, 0);
    push(32, 0);
    float samples[128]{};
    float *rows[]{samples};
    {
        allocation_watch::Scope watch;
        VERIFY(e.render(rows, 1, 128) == WS2_OK);
        VERIFY(watch.allocations() == 0);
    }
    for (float sample : samples) VERIFY(sample == 0.375f);
    push(WS2_MAX_PARAMS - 1, 133); // sample-accurate high-index event at offset 5 of the next block
    {
        allocation_watch::Scope watch;
        VERIFY(e.render(rows, 1, 128) == WS2_OK);
        VERIFY(watch.allocations() == 0);
    }
    for (uint32_t i = 0; i < 128; ++i) VERIFY(samples[i] == (i < 5 ? 0.375f : 0.5f));
    VERIFY(e.meter().faults == 0);
}

static void param_cap() {
    // #402, then workshop drum-module: the host accepts up to WS2_MAX_PARAMS (128) parameters and rejects one more.
    static_assert(WS2_MAX_PARAMS == 128u, "parameter cap");
    const ws2_descriptor *base = ws::Module<ws2ports::Vca>::descriptor();
    static ws2_param many[WS2_MAX_PARAMS + 1];
    for (auto &p : many) p = base->params[0];
    for (uint32_t count : {50u, 64u, 65u, WS2_MAX_PARAMS, WS2_MAX_PARAMS + 1}) {
        ws2_descriptor d = *base;
        d.param_count = count;
        d.params = many;
        Engine e;
        VERIFY(e.add_node(1, &d) == (count <= WS2_MAX_PARAMS));
    }
}
// Workshop drum-module: a module sees WS2_CONNECTED on an output when a live cable leaves it.
struct OutConnectedProbe {
    static constexpr ws::Info info{"test.out_connected", "Output connected probe", 1};
    static constexpr std::array<ws2_port, 0> inputs{};
    static constexpr std::array outputs{ws::port("a", "A", WS2_CV_UNI), ws::port("report", "Report", WS2_CV_UNI)};
    static constexpr std::array<ws2_param, 0> params{};
    void prepare(const ws::Setup &) {}
    void reset() {}
    void process(ws::Block &b) {
        const float report = (b.out(0).connected() ? 1.f : 0.f) + (b.out(1).connected() ? 2.f : 0.f);
        for (uint32_t j = 0; j < 2; ++j) {
            b.out(j).set_channels(1);
            b.out(j).mark_constant(true);
            b.out(j).ch(0)[0] = j == 0 ? 0.25f : report;
        }
        VERIFY(b.out(0).connected() == (report == 1.f || report == 3.f)); // mark_constant keeps the bit
    }
};
static float out_connected_report(bool cable) {
    Engine e;
    VERIFY(e.add_node(1, ws::Module<OutConnectedProbe>::descriptor()));
    VERIFY(e.add_node(2, ws::Module<ws2ports::Vca>::descriptor()));
    if (cable) VERIFY(e.connect(1, 0, 2, 0));
    VERIFY(e.output(1, 1, 0)); // a bus output is not a cable
    VERIFY(e.prepare());
    float samples[64]{};
    float *rows[]{samples};
    VERIFY(e.render(rows, 1, 64) == WS2_OK);
    VERIFY(e.output_constant(1, 0)); // the host strips WS2_CONNECTED but keeps WS2_CONSTANT
    return e.output_sample(1, 1, 0, 0);
}
static void output_connected() {
    VERIFY(out_connected_report(false) == 0.f);
    VERIFY(out_connected_report(true) == 1.f);
}

int main() {
    adsr();
    lfo();
    vca();
    vca_two_sources();
    vca_no_clicks();
    vca_lpg_modes();
    vcf();
    vco();
    cv();
    cv_new_ports();
    param_cap();
    param64_sdk();
    output_connected();
    std::puts("PASS existing-port behavior regressions and every continuous D7 parameter");
}
