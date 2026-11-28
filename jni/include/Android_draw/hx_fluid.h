#pragma once
#include <cmath>
#include <algorithm>
struct HxFluid {
    float width=1,height=1,vw=0,vh=0,details=0;
    bool moving=false;
    static void spring(float& x,float& v,float target,float dt) {
        v+=((target-x)*230-v*24)*dt;x+=v*dt;
    }
    void step(float dt,bool busy,bool held,int result,float age) {
        const bool expanded=busy || held || (age<2.8f&&result!=-2);
        const float tw=busy?1.48f:expanded?1.28f:1;
        const float th=busy?1.75f:expanded?1.45f:1;
        dt=std::clamp(dt,0.0f,0.1f);
        details=(expanded?1.0f:0)+(details-(expanded?1.0f:0))*std::exp(-dt*12);
        while(dt>0) {const float h=std::min(dt,1.0f/120);spring(width,vw,tw,h);spring(height,vh,th,h);dt-=h;}
        width=std::clamp(width,0.95f,1.58f);height=std::clamp(height,0.95f,1.88f);
        moving=std::fabs(width-tw)>0.001f||std::fabs(height-th)>0.001f||std::fabs(vw)>0.01f||std::fabs(vh)>0.01f||std::fabs(details-(expanded?1.0f:0))>0.005f;
        if(!moving) {width=tw;height=th;vw=vh=0;details=expanded?1:0;}
    }
};
