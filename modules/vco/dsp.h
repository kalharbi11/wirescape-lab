// SPDX-License-Identifier: GPL-3.0-only
// essentials.vco adapter: ports, parameters, notes and state around the analog VCO kernel
// (dsp/analog_vco.h). The kernel holds the sound; this file only turns rows into kernel calls.
#pragma once
#include "../port_state.h"
#include "dsp/analog_vco.h"
namespace ws2ports {
struct Vco {
    // Version 3 (2026-12-17): analog waves, sub, sync, through-zero and exponential FM. Every ID and
    // meaning of version 2 is kept; new ports and parameters are appended, and their defaults make
    // a version 2 patch sound exactly as before (Audio = the same sine).
    static constexpr ws::Info info{"essentials.vco","VCO",3};
    enum In { I_PITCH, I_FM, I_NOTES, I_SYNC, I_LIN_FM, I_EXP_FM };
    enum Param { P_FREQUENCY, P_OCTAVE, P_FINE, P_WAVE, P_WIDTH, P_SUB, P_SUB_OCTAVE, P_LIN_FM, P_EXP_FM, P_DRIFT, P_COUNT };
    static constexpr std::array inputs{
        ws::port("pitch","Pitch",WS2_PITCH),ws::port("fm","FM Hz",WS2_AUDIO),
        ws::port("notes","Notes",WS2_EV_NOTES,WS2_POLY,0,nullptr,WS2_EVENT),
        ws::port("sync","Sync",WS2_AUDIO),ws::port("lin_fm","Lin FM",WS2_AUDIO),ws::port("exp_fm","Exp FM",WS2_AUDIO)};
    // Output 0 keeps its ID and default meaning (the sine); Wave picks what it carries.
    static constexpr std::array outputs{ws::port("audio","Audio",WS2_AUDIO),
        ws::port("sine","Sine",WS2_AUDIO),ws::port("triangle","Triangle",WS2_AUDIO),ws::port("saw","Saw",WS2_AUDIO),
        ws::port("square","Square",WS2_AUDIO),ws::port("even","Even",WS2_AUDIO),ws::port("sub","Sub",WS2_AUDIO)};
    static constexpr uint32_t kKnob=WS2_MODULATABLE|WS2_PER_VOICE|WS2_AUDIO_RATE_OK|WS2_AUTOMATABLE;
    static constexpr uint32_t kStep=WS2_STEPPED|WS2_MODULATABLE|WS2_PER_VOICE|WS2_AUTOMATABLE;
    // IDs, order and legacy indices are permanent. Choice labels live in the presentation sidecar.
    static constexpr std::array params{
        ws::param("frequency","Frequency",.01f,20000,220,"Hz",kKnob),
        ws::param("octave","Octave",-4,4,0,"oct",kStep,WS2_LINEAR,1,4,1),
        ws::param("fine","Fine",-100,100,0,"ct",kKnob,WS2_LINEAR,2),
        ws::param("wave","Wave",0,4,0,"",kStep,WS2_LINEAR,3,4,1),            // Sine, Triangle, Saw, Square, Even
        ws::param("pulse_width","Width",5,95,50,"%",kKnob,WS2_LINEAR,4),
        ws::param("sub","Sub",0,1,0,"",kKnob,WS2_LINEAR,5),                    // sub level mixed into Audio
        ws::param("sub_octave","Sub Oct",0,1,0,"",kStep,WS2_LINEAR,6,4,1),    // -1 oct, -2 oct
        ws::param("lin_fm_depth","Lin FM",0,2,.5f,"",kKnob,WS2_LINEAR,7),      // through-zero index
        ws::param("exp_fm_depth","Exp FM",0,4,1,"oct",kKnob,WS2_LINEAR,8),     // octaves per unit
        ws::param("drift","Drift",0,1,0,"",kKnob,WS2_LINEAR,9)};
    static_assert(params.size()==P_COUNT);
    static constexpr double kDriftOctaves=15./1200.;  // furthest wander at Drift 1: 15 cents

    std::array<wirescape::analog_vco::Voice,16>voice{};std::array<wirescape::analog_vco::Drift,16>drift{};
    std::array<float,16>note_frequency{};std::array<bool,16>note_active{};
    double state_rate=48000.;uint64_t seed=0;
    void prepare(const ws::Setup&s){state_rate=s.sample_rate();seed=s.config.seed;for(auto&v:voice)v.prepare(state_rate);reset();}
    void reset(){
        for(auto&v:voice)v.reset();
        for(uint32_t c=0;c<drift.size();++c)drift[c].seed(seed,c);
        note_frequency.fill(0);note_active.fill(false);
    }
    // State format 2: version 1's fields (rate, then per voice phase, note frequency, note active),
    // then per voice the sub counter and the last sync sample. Format 1 still loads.
    int save_state(ws::Writer out)const{
        if(!out.u32(2)||!write_double(out,state_rate))return WS2_CAPACITY;
        for(size_t c=0;c<voice.size();++c)
            if(!write_double(out,voice[c].phase())||!out.f32(note_frequency[c])||
               !out.u32(note_active[c]?1u:0u))return WS2_CAPACITY;
        for(const auto&v:voice)if(!out.u32(v.sub_count())||!out.f32(v.last_sync()))return WS2_CAPACITY;
        return WS2_OK;
    }
    int load_state(ws::Reader in){
        uint32_t version;
        double saved_rate;
        if(!in.u32(version))return WS2_INVALID;
        if(version!=1&&version!=2)return WS2_UNSUPPORTED;
        if(!read_double(in,saved_rate)||saved_rate!=state_rate)return WS2_INVALID;
        std::array<double,16>p{};decltype(note_frequency) f{};decltype(note_active) a{};
        std::array<uint32_t,16>sub{};std::array<float,16>sync{};
        constexpr double tau=wirescape::analog_vco::kTau;
        for(size_t c=0;c<p.size();++c){
            uint32_t active;
            if(!read_double(in,p[c])||p[c]<0.||p[c]>=tau||
               !in.f32(f[c])||!std::isfinite(f[c])||f[c]<0.f||
               !in.u32(active)||active>1)return WS2_INVALID;
            a[c]=active!=0;
        }
        if(version==2)for(size_t c=0;c<p.size();++c)
            if(!in.u32(sub[c])||sub[c]>3||!in.f32(sync[c])||!std::isfinite(sync[c]))return WS2_INVALID;
        for(size_t c=0;c<p.size();++c)voice[c].restore(p[c],sub[c],sync[c]);
        note_frequency=f;note_active=a;
        return WS2_OK;
    }
    void process(ws::Block&b){
        using namespace wirescape::analog_vco;
        for(uint32_t o=0;o<outputs.size();++o){b.out(o).set_channels(b.channels());b.out(o).mark_constant(false);}
        const bool pitched=b.in(I_PITCH).connected(),sync_on=b.in(I_SYNC).connected(),
                   lin_on=b.in(I_LIN_FM).connected(),exp_on=b.in(I_EXP_FM).connected();
        const double rate=b.sample_rate(),limit=rate*.49,seconds=1./rate;
        b.split([&](uint32_t first,uint32_t end){
            for(uint32_t c=0;c<b.channels();++c){
                auto pitch=b.in(I_PITCH).ch(c),fm=b.in(I_FM).ch(c),sync=b.in(I_SYNC).ch(c),
                     lin=b.in(I_LIN_FM).ch(c),expo=b.in(I_EXP_FM).ch(c);
                ws::Channel par[P_COUNT];for(uint32_t k=0;k<P_COUNT;++k)par[k]=b.param(k).ch(c);
                float*out[outputs.size()];for(uint32_t o=0;o<outputs.size();++o)out[o]=b.out(o).ch(c);
                auto&v=voice[c];
                for(uint32_t i=first;i<end;++i){
                    const float frequency=par[P_FREQUENCY][i];
                    // Version 2's pitch, note and FM path, unchanged.
                    double hz=pitched?261.6255653005986*std::pow(2.,pitch[i])*(frequency/220.):note_active[c]?note_frequency[c]:frequency;
                    double octaves=std::round(par[P_OCTAVE][i])+par[P_FINE][i]/1200.;
                    const float drift_amount=par[P_DRIFT][i];
                    const double wander=drift[c].step(seconds);
                    if(drift_amount>0.f)octaves+=kDriftOctaves*drift_amount*wander;
                    if(exp_on)octaves+=double(expo[i])*par[P_EXP_FM][i];
                    if(octaves!=0.)hz*=std::exp2(octaves);
                    hz=std::clamp(hz+fm[i],0.,limit);
                    if(!(hz==hz))hz=0.;  // a non-finite cable holds the phase
                    // Through-zero linear FM, as a ratio of the carrier: the phase runs backwards below 0 Hz.
                    if(lin_on){const double tz=hz*(1.+double(lin[i])*par[P_LIN_FM][i]);if(tz==tz)hz=std::clamp(tz,-limit,limit);}
                    const double width=std::clamp(double(par[P_WIDTH][i]),5.,95.)*.01;
                    const uint32_t sub_octaves=par[P_SUB_OCTAVE][i]>=.5f?2u:1u;
                    const Frame f=v.render(hz,width,sub_octaves,sync_on,sync_on?sync[i]:0.f);
                    for(uint32_t w=0;w<kWaves;++w)out[1+w][i]=f.wave[w];
                    const int pick=std::clamp(int(std::lround(par[P_WAVE][i])),0,int(kEven));
                    float a=f.wave[pick];
                    const float sub=par[P_SUB][i];
                    if(sub>0.f)a+=std::min(sub,1.f)*f.wave[kSub];
                    out[0][i]=a;
                }
            }
        },[&](const ws2_event&e){uint32_t c=e.channel<0?0:static_cast<uint32_t>(e.channel);if(c>=b.channels())return;
            if(e.type==WS2_NOTE_ON){note_frequency[c]=static_cast<float>(440*std::pow(2.,(e.key-69.)/12.));note_active[c]=true;}
            // Clear the event pitch immediately, but keep the free-running phase continuous.
            else if(e.type==WS2_NOTE_CHOKE){note_active[c]=false;}
        });
    }
};
}
