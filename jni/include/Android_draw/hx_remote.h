#pragma once
#include <string>
#include <vector>
#include <cstdint>

inline constexpr const char *HX_API_BASE_URL = "https://api.example.com/lihua-api";
inline constexpr int HX_VERSION_CODE=119;
inline constexpr const char *HX_VERSION_NAME="1.1.9";
struct HxAppPolicy {
    int latest=0,minimum=0;
    std::vector<int> disabled;
    std::string version_name,download_url,announcement_id,announcement;
    bool allowed() const;
};
bool hx_parse_app_policy(const std::string&,HxAppPolicy&,std::string&);
bool hx_fetch_app_policy(HxAppPolicy&,std::string&);
struct HxConfig {
    std::string server_url = HX_API_BASE_URL;
    std::string license;
    std::string pinned_public_key;
    std::string ca_file;
};
struct HxRule {
    enum Type { SourceIpv4 = 1, TcpDestinationPort = 2 } type = SourceIpv4;
    std::string value;
};
struct HxRuleSet {
    std::string version;
    std::string rules_text;
    std::string sha256;
    std::vector<HxRule> rules;
};
// Production schema: version, rules_text and SHA-256; unrelated API fields are ignored safely.
// Only INPUT source-IPv4 DROP and INPUT TCP destination-port DROP lines are accepted.
bool hx_parse_rule_json(const std::string &json, HxRuleSet &out, std::string &error);
bool hx_load_config(HxConfig &out, std::string &error, const std::string &path = "");
bool hx_save_license_key(const std::string &key, std::string &error);
std::string hx_local_notice();   // 本地公告文本（notice.txt）
bool hx_verify_license(const HxConfig &config, std::string &access_token, std::string &error);
bool hx_fetch_rules(const HxConfig &config, const std::string &access_token, HxRuleSet &out, std::string &error);
#ifdef HX_PLATFORM_APP
extern "C" int hx_filter_set_rules(const int *types, const char *const *values, int count, int enable);
#endif
