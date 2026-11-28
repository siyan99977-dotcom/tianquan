#include "hx_remote.h"
#include "hx_motion.h"
#include <cassert>
#include <cstdio>
int main() {
    HxAppPolicy p;std::string error;
    assert(hx_parse_app_policy(R"({"latest_version_code":7,"min_supported_version_code":7,"disabled_versions":[],"announcement_id":"1","announcement":"公告"})",p,error)&&p.allowed());
    assert(hx_parse_app_policy(R"({"latest_version_code":7,"min_supported_version_code":7,"announcement_id":"2","announcement":"\u516c\u544a\ud83d\ude00"})",p,error)&&p.announcement=="公告😀");
    assert(hx_parse_app_policy(R"({"latest_version_code":8,"min_supported_version_code":8,"download_url":"https://example.com/hx_island"})",p,error)&&!p.allowed());
    assert(hx_parse_app_policy(R"({"latest_version_code":7,"min_supported_version_code":1,"disabled_versions":[7]})",p,error)&&!p.allowed());
    const char* bad[]={"{}",R"({"latest_version_code":7,"latest_version_code":8,"min_supported_version_code":1})",R"({"latest_version_code":7,"min_supported_version_code":8})",R"({"latest_version_code":8,"min_supported_version_code":7,"download_url":"http://example.com/a"})",R"({"latest_version_code":8,"min_supported_version_code":7})",R"({"latest_version_code":7,"min_supported_version_code":7,"announcement":"missing id"})"};
    for(auto value:bad)assert(!hx_parse_app_policy(value,p,error));
    HxMotion motion;int fired=0;
    for(int i=0;i<299;++i)if(motion.hold(true,i==0,1.0f/60))++fired;
    assert(fired==0);
    for(int i=0;i<30;++i)if(motion.hold(true,false,1.0f/60))++fired;
    assert(fired==1);
    motion.hold(false,false,1.0f/60);
    assert(!motion.hold(true,true,1.0f/60));
    puts("POLICY + FIVE SECOND HOLD PASS");
}
