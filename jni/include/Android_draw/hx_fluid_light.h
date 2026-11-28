#pragma once
#include "imgui.h"
#include <cmath>
#include <algorithm>
inline ImVec2 hx_capsule_edge(float x,float y,float w,float h,float u) {
    const float r=h*0.5f,l=std::max(0.0f,w-h),arc=3.14159265f*r,total=2*l+2*arc;
    float d=(u-std::floor(u))*total;
    if(d<l)return ImVec2(x+r+d,y);
    d-=l;
    if(d<arc){float a=-1.5707963f+d/r;return ImVec2(x+w-r+r*std::cos(a),y+r+r*std::sin(a));}
    d-=arc;
    if(d<l)return ImVec2(x+w-r-d,y+h);
    d-=l;float a=1.5707963f+d/r;
    return ImVec2(x+r+r*std::cos(a),y+r+r*std::sin(a));
}
inline void hx_fluid_light(ImDrawList* dl,float x,float y,float w,float h,float time,float strength,bool success,bool error=false) {
    if(strength<0.005f)return;
    for(int trail=0;trail<2;++trail)for(int i=0;i<22;++i) {
        const float u=i/22.0f,t=time*0.23f+trail*0.5f-u*0.20f;
        ImVec2 a=hx_capsule_edge(x+1,y+1,w-2,h-2,t),b=hx_capsule_edge(x+1,y+1,w-2,h-2,t-0.20f/22);
        const int alpha=int(220*strength*(1-u)*(1-u));
        ImU32 color=error?IM_COL32(255,96,151,alpha):success?IM_COL32(70,235,159,alpha):IM_COL32(int(91+115*u),int(215-100*u),255,alpha);
        dl->AddLine(a,b,color,1.8f);
        dl->AddLine(a,b,error?IM_COL32(255,96,151,alpha/7):success?IM_COL32(70,235,159,alpha/7):IM_COL32(104,167,255,alpha/7),5.0f);
    }
}
