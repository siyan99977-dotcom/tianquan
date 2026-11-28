#pragma once
#include <algorithm>
#include <cmath>
struct HxMotion {
    float gate=0, event_age=10, ripple_age=10, held_time=0;
    float clock=0;
    float active_mix=0,busy_mix=0,status_age=10,button_hover=0;
    bool animating=false, long_fired=false, previous_busy=false;
    int previous_result=-2;
    static float approach(float value,float target,float speed,float dt) {
        return target+(value-target)*std::exp(-speed*dt);
    }
    void step(float dt,bool open,bool busy,int result,int active=0) {
        dt=std::clamp(dt,0.0f,0.05f);
        clock+=dt;event_age+=dt;ripple_age+=dt;status_age+=dt;
        active_mix=approach(active_mix,active==1?1.0f:0.0f,9,dt);
        busy_mix=approach(busy_mix,busy?1.0f:0.0f,12,dt);
        if(!busy && (previous_busy || result!=previous_result)) event_age=0;
        previous_busy=busy;previous_result=result;
        gate=approach(gate,open?1.0f:0.0f,open?14.0f:19.0f,dt);
        if(std::fabs(gate-(open?1.0f:0.0f))<0.001f) gate=open?1.0f:0.0f;
        animating=(gate>0 && gate<1) || event_age<(result>=0?2.5f:1.0f) || ripple_age<0.65f || status_age<0.3f ||
            std::fabs(active_mix-(active==1?1.0f:0.0f))>0.005f || std::fabs(busy_mix-(busy?1.0f:0.0f))>0.005f;
    }
    bool hold(bool held,bool activated,float dt,float threshold=5.0f) {
        if(activated) {held_time=0;long_fired=false;}
        if(held) held_time+=std::clamp(dt,0.0f,0.05f);
        if(held && held_time>=threshold && !long_fired) {long_fired=true;return true;}
        return false;
    }
};
