// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "wirescape_sdk.h"
#include <algorithm>
#include "dsp/lpg.h"
namespace ws2ports {
struct Vca {
    static constexpr ws::Info info{"essentials.vca","VCA",3};
    static constexpr std::array inputs{ws::port("audio","Audio",WS2_AUDIO),ws::port("gain_cv","CV 1",WS2_CV_UNI,WS2_POLY,1),
        ws::port("cv2","CV 2",WS2_CV_UNI,WS2_POLY,0),
        ws::port("strike","Strike",WS2_TRIGGER,WS2_POLY,0)};
    static constexpr std::array outputs{ws::port("audio","Audio",WS2_AUDIO)};
    static constexpr std::array params{ws::param("gain","Gain",0,2,1,"",WS2_MODULATABLE|WS2_PER_VOICE|WS2_AUDIO_RATE_OK|WS2_AUTOMATABLE),
        ws::param("cv2_amount","CV 2 Amount",0,1,1,"",WS2_MODULATABLE|WS2_PER_VOICE|WS2_AUDIO_RATE_OK|WS2_AUTOMATABLE,WS2_LINEAR,1),
        ws::param("combine","Combine",0,1,0,"",WS2_STEPPED|WS2_AUTOMATABLE,WS2_LINEAR,2,4,1), // 0 Add, 1 Multiply
        ws::param("mode","Mode",0,3,0,"",WS2_STEPPED|WS2_AUTOMATABLE,WS2_LINEAR,3,4,1), // 0 VCA, 1 Vactrol, 2 Combo, 3 Low-pass
        ws::param("decay","Decay",.06f,1.5f,.25f,"s",WS2_MODULATABLE|WS2_AUTOMATABLE,WS2_LOG,4)};
    static constexpr uint32_t kRows=9; // 7 input/param rows, level, gate output
    // 5 ms glides so that patching CV 2, unpatching it or switching Combine never clicks.
    struct Glide{
        float now=0;
        void to(float target,float step)noexcept{now=now<target?std::min(target,now+step):std::max(target,now-step);}
    };
    struct Blend{Glide cv2,multiply,lone;}; // CV 2 in use; Multiply chosen; CV 1 unpatched (its 1 must not add)
    Blend blend{};bool primed=false;float step=1.f/240;
    float*scratch=nullptr;uint32_t stride=0;
    static ws2_memory memory_requirements(const ws2_config&c){return {sizeof(ws2_memory),kRows*sizeof(float)*c.max_block_frames,0,32};}
    bool prepare(const ws::Setup&s){stride=s.max_block();step=float(1./std::max(1.,s.sample_rate()*.005));
        fade_step=float(1./std::max(1.,s.sample_rate()*.010));tables.prepare(s.sample_rate());reset();scratch=static_cast<float*>(s.alloc(kRows*sizeof(float)*stride));return scratch!=nullptr;}
    void reset(){blend={};primed=false;fade=0;for(auto&g:gates)g.reset();}
    // A70: no saved DSP state; the glides start at their targets and scratch storage is prepared afresh.
    int save_state(ws::Writer out)const{return out.u32(1)?WS2_OK:WS2_CAPACITY;}
    int load_state(ws::Reader in){
        uint32_t version;
        if(!in.u32(version))return WS2_INVALID;
        return version==1?WS2_OK:WS2_UNSUPPORTED;
    }
    void process(ws::Block&b){
        const float use=b.in(2).connected()?1.f:0.f,multiply=b.param(2).value(0)>=.5f?1.f:0.f,lone=b.in(1).connected()?0.f:1.f;
        const uint32_t want=uint32_t(std::clamp(b.param(3).value(0)+.5f,0.f,3.f));
        if(!primed||(use==0.f&&blend.cv2.now==0.f))blend={{use},{multiply},{lone}};
        if(!primed)fade=want?1.f:0.f; // a loaded patch starts in its mode, no fade
        primed=true;
        if(want||fade>0.f){gated(b,use,multiply,lone,want);return;}
        if(blend.cv2.now>0.f||use>0.f)two_sources(b,use,multiply,lone);
        else one_source(b);
    }
    // CV 1 and Gain only: the VCA as it was before CV 2, bit for bit.
    void one_source(ws::Block&b){
        bool constant=b.in(0).constant()&&b.in(1).constant()&&b.param(0).constant();
        b.out(0).set_channels(b.channels());b.out(0).mark_constant(constant);
        const uint32_t count=constant?1:b.frames();
        for(uint32_t c=0;c<b.channels();++c){
            const float*audio=b.in(0).row(c,scratch,count);
            float*out=b.out(0).ch(c);uint32_t i=0;
            if(b.in(1).constant()&&b.param(0).constant()){
                const float cv=b.in(1).value(c),gain=b.param(0).value(c);
                const ws::simd::f4 cv4(cv),gain4(gain);
                for(;i+4<=count;i+=4)(ws::simd::f4::load(audio+i)*cv4*gain4).store(out+i);
                for(;i<count;++i)out[i]=audio[i]*cv*gain;
                continue;
            }
            const float*cv=b.in(1).row(c,scratch+stride,count),*gain=b.param(0).row(c,scratch+2*stride,count);
            for(;i+4<=count;i+=4)(ws::simd::f4::load(audio+i)*ws::simd::f4::load(cv+i)*ws::simd::f4::load(gain+i)).store(out+i);
            for(;i<count;++i)out[i]=audio[i]*cv[i]*gain[i];
        }
    }
    // Add: max(0, CV1 + amount*CV2), where an unpatched CV1 counts as 0.
    // Multiply: max(0, CV1 * (1 - amount + amount*CV2)), where an unpatched CV1 counts as 1.
    void two_sources(ws::Block&b,float use,float multiply,float lone){
        const bool settled=blend.cv2.now==use&&blend.multiply.now==multiply&&blend.lone.now==lone;
        const bool constant=settled&&b.in(0).constant()&&b.in(1).constant()&&b.in(2).constant()&&b.param(0).constant()&&b.param(1).constant();
        b.out(0).set_channels(b.channels());b.out(0).mark_constant(constant);
        const uint32_t count=constant?1:b.frames();
        Blend end=blend;
        for(uint32_t c=0;c<b.channels();++c){
            const float*audio=b.in(0).row(c,scratch,count),*cv1=b.in(1).row(c,scratch+stride,count);
            const float*gain=b.param(0).row(c,scratch+2*stride,count),*cv2=b.in(2).row(c,scratch+3*stride,count);
            const float*amount=b.param(1).row(c,scratch+4*stride,count);
            float*out=b.out(0).ch(c);
            Blend mix=blend;
            for(uint32_t i=0;i<count;++i){
                mix.cv2.to(use,step);mix.multiply.to(multiply,step);mix.lone.to(lone,step);
                const float second=amount[i]*cv2[i];
                const float added=cv1[i]-mix.lone.now+second,multiplied=cv1[i]*(1.f-amount[i]+second);
                const float both=std::max(0.f,added+mix.multiply.now*(multiplied-added));
                out[i]=audio[i]*(cv1[i]+mix.cv2.now*(both-cv1[i]))*gain[i];
            }
            end=mix;
        }
        blend=end;
    }
    // Vactrol, Combo and Low-pass: the level above (CV 1, CV 2, Combine, Gain, as in VCA mode)
    // drives the low-pass gate kernel dsp/lpg.h, row by row, with Strike and Decay. Switching to or
    // from VCA crossfades over 10 ms here; the gates are cleared once VCA is reached. The kernel fades
    // between its own three shapes.
    void gated(ws::Block&b,float use,float multiply,float lone,uint32_t want){
        namespace lpg=wirescape::dsp::lpg;
        const bool two=blend.cv2.now>0.f||use>0.f;
        const uint32_t channels=std::min<uint32_t>(b.channels(),16),count=b.frames();
        if(want)shape=lpg::Shape(want-1); // fading back to VCA keeps the last shape
        const float to=want?1.f:0.f;
        b.out(0).set_channels(channels);b.out(0).mark_constant(false);
        Blend end=blend;float fade_end=fade;
        float*level=scratch+7*stride,*wet=scratch+8*stride;
        for(uint32_t c=0;c<channels;++c){
            const float*audio=b.in(0).row(c,scratch,count),*cv1=b.in(1).row(c,scratch+stride,count);
            const float*gain=b.param(0).row(c,scratch+2*stride,count),*cv2=b.in(2).row(c,scratch+3*stride,count);
            const float*amount=b.param(1).row(c,scratch+4*stride,count),*strike=b.in(3).row(c,scratch+5*stride,count);
            const float*decay=b.param(4).row(c,scratch+6*stride,count);
            float*out=b.out(0).ch(c);
            Blend mix=blend;
            for(uint32_t i=0;i<count;++i){
                float l=cv1[i];
                if(two){
                    mix.cv2.to(use,step);mix.multiply.to(multiply,step);mix.lone.to(lone,step);
                    const float second=amount[i]*cv2[i];
                    const float added=cv1[i]-mix.lone.now+second,multiplied=cv1[i]*(1.f-amount[i]+second);
                    const float both=std::max(0.f,added+mix.multiply.now*(multiplied-added));
                    l=cv1[i]+mix.cv2.now*(both-cv1[i]);
                }
                level[i]=l*gain[i];
            }
            gates[c].render(tables,audio,level,strike,decay,shape,wet,count);
            float f=fade;
            for(uint32_t i=0;i<count;++i){
                f=f<to?std::min(to,f+fade_step):std::max(to,f-fade_step);
                const float vca=audio[i]*level[i];
                out[i]=f>=1.f?wet[i]:vca+f*(wet[i]-vca);
            }
            end=mix;fade_end=f;
        }
        blend=end;fade=fade_end;
        if(fade<=0.f)for(auto&g:gates)g.reset();
    }
    wirescape::dsp::lpg::Tables tables{};
    std::array<wirescape::dsp::lpg::Gate,16> gates{};
    wirescape::dsp::lpg::Shape shape=wirescape::dsp::lpg::Shape::Combo;
    float fade=0,fade_step=1.f/480;
};
}
