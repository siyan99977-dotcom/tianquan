#include "hx_remote.h"
#include "HxTrustedRoots.h"
#include <curl/curl.h>
#include <openssl/sha.h>
#include <arpa/inet.h>
#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <cstdlib>
#include <sstream>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
constexpr const char *DEVICE_ID_PATH = "/data/local/tmp/hx_island.device";

struct Reader {
    const std::string &s;
    size_t pos = 0;
    explicit Reader(const std::string &value): s(value) {}
    void ws() { while (pos < s.size() && (s[pos]==' ' || s[pos]=='\r' || s[pos]=='\n' || s[pos]=='\t')) ++pos; }
    bool eat(char c) { ws(); if(pos<s.size() && s[pos]==c) {++pos; return true;} return false; }
    bool quoted(std::string &value) {
        ws(); if(pos>=s.size() || s[pos++]!='"') return false;
        value.clear();
        while(pos<s.size()) {
            const unsigned char c = static_cast<unsigned char>(s[pos++]);
            if(c=='"') return true;
            if(c=='\\') {
                if(pos>=s.size()) return false;
                const char escaped=s[pos++];
                if(escaped=='n') value.push_back('\n');
                else if(escaped=='r') value.push_back('\r');
                else if(escaped=='t') value.push_back('\t');
                else if(escaped=='b') value.push_back('\b');
                else if(escaped=='f') value.push_back('\f');
                else if(escaped=='\\' || escaped=='"' || escaped=='/') value.push_back(escaped);
                else if(escaped=='u') {
                    if(pos+4>s.size()) return false;
                    for(int i=0;i<4;++i) if(!std::isxdigit(static_cast<unsigned char>(s[pos+i]))) return false;
                    // JSON notices may contain escaped CJK and UTF-16 emoji pairs.
                    unsigned code=0;
                    for(int i=0;i<4;++i) { const char h=s[pos++]; code=code*16+(h>='0'&&h<='9'?h-'0':std::tolower(h)-'a'+10); }
                    if(code>=0xd800 && code<=0xdbff) {
                        if(pos+6>s.size()||s[pos]!='\\'||s[pos+1]!='u')return false;
                        pos+=2;unsigned low=0;
                        for(int i=0;i<4;++i){unsigned char h=s[pos++];if(!std::isxdigit(h))return false;low=low*16+(h>='0'&&h<='9'?h-'0':std::tolower(h)-'a'+10);}
                        if(low<0xdc00||low>0xdfff)return false;
                        code=0x10000+((code-0xd800)<<10)+(low-0xdc00);
                    } else if(code>=0xdc00&&code<=0xdfff)return false;
                    if(code<0x80)value.push_back(static_cast<char>(code));
                    else if(code<0x800){value.push_back(static_cast<char>(0xc0|(code>>6)));value.push_back(static_cast<char>(0x80|(code&63)));}
                    else if(code<0x10000){value.push_back(static_cast<char>(0xe0|(code>>12)));value.push_back(static_cast<char>(0x80|((code>>6)&63)));value.push_back(static_cast<char>(0x80|(code&63)));}
                    else {value.push_back(static_cast<char>(0xf0|(code>>18)));value.push_back(static_cast<char>(0x80|((code>>12)&63)));value.push_back(static_cast<char>(0x80|((code>>6)&63)));value.push_back(static_cast<char>(0x80|(code&63)));}
                } else return false;
            } else {
                if(c<0x20) return false;
                value.push_back(static_cast<char>(c));
            }
        }
        return false;
    }
    bool scalar(std::string &v) {
        ws();
        if(pos<s.size() && s[pos]=='"') return quoted(v);
        const size_t start=pos;
        while(pos<s.size() && s[pos]!=',' && s[pos]!=']' && s[pos]!='}' && !std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
        if(start==pos) return false;
        v=s.substr(start,pos-start);
        return v!="null" && v!="true" && v!="false";
    }
    bool skipString() {
        ws(); if(pos>=s.size() || s[pos++]!='"') return false;
        while(pos<s.size()) {
            const unsigned char c=static_cast<unsigned char>(s[pos++]);
            if(c=='"') return true;
            if(c<0x20) return false;
            if(c=='\\') {
                if(pos>=s.size()) return false;
                const char e=s[pos++];
                if(e=='"'||e=='\\'||e=='/'||e=='b'||e=='f'||e=='n'||e=='r'||e=='t') continue;
                if(e!='u'||pos+4>s.size()) return false;
                for(int i=0;i<4;++i) if(!std::isxdigit(static_cast<unsigned char>(s[pos+i]))) return false;
                pos+=4;
            }
        }
        return false;
    }
    bool skipValue(unsigned depth=0) {
        if(depth>16) return false;
        ws(); if(pos>=s.size()) return false;
        if(s[pos]=='"') return skipString();
        if(s[pos]=='{') {
            ++pos; ws(); if(eat('}')) return true;
            do { std::string key; if(!quoted(key) || !eat(':') || !skipValue(depth+1)) return false; } while(eat(','));
            return eat('}');
        }
        if(s[pos]=='[') {
            ++pos; ws(); if(eat(']')) return true;
            do { if(!skipValue(depth+1)) return false; } while(eat(','));
            return eat(']');
        }
        const size_t start=pos;
        while(pos<s.size() && s[pos]!=',' && s[pos]!=']' && s[pos]!='}' && !std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
        if(start==pos) return false;
        const std::string token=s.substr(start,pos-start);
        return token=="null" || token=="true" || token=="false" ||
            std::all_of(token.begin(),token.end(),[](unsigned char c){return std::isdigit(c)||c=='-'||c=='+'||c=='.'||c=='e'||c=='E';});
    }
};

bool valid_ipv4(const std::string &ip) {
    in_addr parsed{};
    if(inet_pton(AF_INET, ip.c_str(), &parsed)!=1) return false;
    char buff[INET_ADDRSTRLEN]{};
    return inet_ntop(AF_INET,&parsed,buff,sizeof(buff)) && ip==buff;
}
size_t curl_write(char *ptr, size_t size, size_t count, void *userdata) {
    auto *body=static_cast<std::string*>(userdata);
    if(size!=0 && count > SIZE_MAX / size) return 0;
    const size_t length=size*count;
    if(length>body->max_size()-body->size()) return 0;
    body->append(ptr,length); return length;
}
bool valid_url(const std::string &s) {
    return s.compare(0,8,"https://")==0 && s.size()>8 && s.size()<2048 &&
        s.find('@')==std::string::npos && s.find('#')==std::string::npos &&
        s.find_first_of("\r\n\t ")==std::string::npos;
}
std::string trim(const std::string &line) {
    const size_t start=line.find_first_not_of(" \r\t");
    if(start==std::string::npos) return "";
    const size_t end=line.find_last_not_of(" \r\t");
    return line.substr(start,end-start+1);
}
std::string default_key_conf_path() {
    std::string cwd_key;
    char cwd[4096];
    if(getcwd(cwd,sizeof(cwd))) {
        cwd_key=std::string(cwd)+"/key.conf";
        struct stat sb{};
        if(lstat(cwd_key.c_str(),&sb)==0) return cwd_key;
    }
    char executable[4096];
    const ssize_t n=readlink("/proc/self/exe",executable,sizeof(executable)-1);
    if(n>0) {
        executable[n]='\0';
        const std::string path(executable);
        const size_t slash=path.find_last_of('/');
        if(slash!=std::string::npos) {
            const std::string executable_key=path.substr(0,slash+1)+"key.conf";
            struct stat sb{};
            if(lstat(executable_key.c_str(),&sb)==0) return executable_key;
        }
    }
    if(!cwd_key.empty()) return cwd_key;
    return "/data/local/tmp/key.conf";
}
std::string json_quote(const std::string &value) {
    std::string out="\"";
    for(unsigned char c:value) {
        if(c=='"' || c=='\\') { out.push_back('\\'); out.push_back(static_cast<char>(c)); }
        else if(c<0x20) { char buf[7]; std::snprintf(buf,sizeof(buf),"\\u%04x",c); out+=buf; }
        else out.push_back(static_cast<char>(c));
    }
    out.push_back('"'); return out;
}
std::string sha256_hex(const std::string &value) {
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(value.data()),value.size(),digest);
    static const char hex[]="0123456789abcdef";
    std::string out; out.reserve(64);
    for(unsigned char b:digest) {out.push_back(hex[b>>4]);out.push_back(hex[b&15]);}
    return out;
}
bool get_device_id(std::string &id, std::string &error) {
    struct stat sb{};
    if(lstat(DEVICE_ID_PATH,&sb)==0) {
        if(!S_ISREG(sb.st_mode) || (sb.st_mode&0077)!=0 || sb.st_size<16 || sb.st_size>128) {error="设备标识文件权限或格式错误";return false;}
        std::ifstream in(DEVICE_ID_PATH); std::getline(in,id); id=trim(id);
        if(id.size()<16 || id.size()>128) {error="设备标识文件内容无效";return false;}
        return true;
    }
    if(errno!=ENOENT) {error="读取设备标识失败";return false;}
    unsigned char bytes[24];
    int fd=open("/dev/urandom",O_RDONLY|O_CLOEXEC);
    if(fd<0) {error="无法生成设备标识";return false;}
    size_t got=0;
    while(got<sizeof(bytes)) {ssize_t n=read(fd,bytes+got,sizeof(bytes)-got); if(n<=0){close(fd);error="生成设备标识失败";return false;} got+=static_cast<size_t>(n);}
    close(fd);
    static const char hex[]="0123456789abcdef";
    id=""; id.reserve(sizeof(bytes)*2);
    for(unsigned char b:bytes){id.push_back(hex[b>>4]);id.push_back(hex[b&15]);}
    fd=open(DEVICE_ID_PATH,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
    if(fd<0) {
        if(errno==EEXIST) return get_device_id(id,error);
        error="无法保存设备标识"; return false;
    }
    const std::string line=id+"\n"; size_t written=0;
    while(written<line.size()) {ssize_t n=write(fd,line.data()+written,line.size()-written);if(n<=0){close(fd);unlink(DEVICE_ID_PATH);error="保存设备标识失败";return false;}written+=static_cast<size_t>(n);}
    if(fchmod(fd,0600)!=0 || fsync(fd)!=0) {close(fd);error="设备标识文件权限设置失败";return false;}
    close(fd); return true;
}
struct HttpResult { long status=0; std::string body; std::string detail; CURLcode code=CURLE_OK; };
HttpResult request(const std::string &url, struct curl_slist *headers, const std::string *post=nullptr,
                   const HxConfig *cfg=nullptr,long timeout=12000L) {
    HttpResult result; CURL *curl=curl_easy_init();
    if(!curl) {result.code=CURLE_FAILED_INIT;return result;}
    char error_buffer[CURL_ERROR_SIZE]{};
    curl_easy_setopt(curl,CURLOPT_ERRORBUFFER,error_buffer);
    curl_easy_setopt(curl,CURLOPT_URL,url.c_str());
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,curl_write);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,&result.body);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,timeout);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,std::min(5000L,timeout));
    curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);
    curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);
    curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
    // Android certificate directories need not use the hash layout expected by
    // the linked OpenSSL. Supply a PEM trust store directly instead.
    if(cfg && !cfg->ca_file.empty()) {
        curl_easy_setopt(curl,CURLOPT_CAINFO,cfg->ca_file.c_str());
    } else {
        curl_blob roots{};
        roots.data=const_cast<char*>(HX_TRUSTED_ROOTS);
        roots.len=sizeof(HX_TRUSTED_ROOTS)-1;
        roots.flags=CURL_BLOB_COPY;
        const CURLcode trust=curl_easy_setopt(curl,CURLOPT_CAINFO_BLOB,&roots);
        if(trust!=CURLE_OK) {
            result.code=trust;result.detail="加载内置信任证书失败";
            curl_easy_cleanup(curl);return result;
        }
    }
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https");
#else
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS,CURLPROTO_HTTPS);
#endif
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_USERAGENT,"HxIsland/2.0");
    struct curl_slist* actual_headers=nullptr;
    for(auto* h=headers;h;h=h->next)actual_headers=curl_slist_append(actual_headers,h->data);
    const std::string version_header="X-Client-Version-Code: "+std::to_string(HX_VERSION_CODE);
    actual_headers=curl_slist_append(actual_headers,version_header.c_str());
    const std::string version_name_header=std::string("X-Client-Version: ")+HX_VERSION_NAME;
    actual_headers=curl_slist_append(actual_headers,version_name_header.c_str());
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,actual_headers);
    if(cfg && !cfg->pinned_public_key.empty()) curl_easy_setopt(curl,CURLOPT_PINNEDPUBLICKEY,cfg->pinned_public_key.c_str());
    if(post) {curl_easy_setopt(curl,CURLOPT_POST,1L);curl_easy_setopt(curl,CURLOPT_POSTFIELDS,post->data());curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE_LARGE,static_cast<curl_off_t>(post->size()));}
    result.code=curl_easy_perform(curl);
    if(result.code!=CURLE_OK) result.detail=error_buffer[0]?error_buffer:curl_easy_strerror(result.code);
    curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&result.status);
    curl_easy_cleanup(curl);curl_slist_free_all(actual_headers); return result;
}
std::string server_error(const HttpResult &response,const char *stage) {
    Reader reader(response.body);std::string detail;
    if(reader.eat('{')) do {
        std::string key;if(!reader.quoted(key)||!reader.eat(':'))break;
        if(key=="detail"){reader.quoted(detail);break;}
        if(!reader.skipValue())break;
    } while(reader.eat(','));
    if(detail.empty()) {
        if(response.status==404)detail=std::string(stage)=="获取规则"?"尚未发布规则或接口地址不存在":"激活接口地址不存在";
        else if(response.status==401)detail="会话已失效 请重新验证";
        else if(response.status==403)detail="授权被服务器拒绝";
        else if(response.status==429)detail="请求过于频繁 请稍后重试";
        else if(response.status>=500)detail="服务器内部异常 请联系管理员";
        else detail="请求失败";
    }
    return std::string(stage)+"失败 HTTP "+std::to_string(response.status)+"："+detail;
}
bool parse_token(const std::string &json, std::string &token, std::string &error) {
    Reader r(json); if(!r.eat('{')) {error="激活响应 JSON 错误";return false;}
    bool found=false;
    if(!r.eat('}')) do {
        std::string key;
        if(!r.quoted(key)||!r.eat(':')) {error="激活响应字段错误";return false;}
        if(key=="access_token" && !found) {if(!r.quoted(token)||token.size()<16||token.size()>512){error="激活响应 token 无效";return false;}found=true;}
        else if(!r.skipValue()) {error="激活响应 JSON 值错误";return false;}
    } while(r.eat(','));
    r.ws(); if(!r.eat('}')||r.pos!=json.size()||!found){error="激活响应缺少 access_token";return false;}
    return true;
}
bool parse_rules_text(const std::string &text, std::vector<HxRule> &rules, std::string &error) {
    if(text.empty()) { error="云端规则文本为空"; return false; }
    size_t pos=0;
    while(pos<text.size()) {
        size_t end=text.find('\n',pos); if(end==std::string::npos) end=text.size();
        std::string line=text.substr(pos,end-pos); if(!line.empty()&&line.back()=='\r') line.pop_back();
        pos=end==text.size()?end:end+1; if(line.empty()) continue;
        std::istringstream in(line); std::vector<std::string> t; std::string token;
        while(in>>token) t.push_back(token);
        HxRule rule;
        if(t.size()==7 && t[0]=="iptables" && (t[1]=="-I"||t[1]=="-A") && t[2]=="INPUT" && t[3]=="-s" && t[5]=="-j" && t[6]=="DROP" && valid_ipv4(t[4])) {
            rule.type=HxRule::SourceIpv4; rule.value=t[4];
        } else if(t.size()==9 && t[0]=="iptables" && t[1]=="-A" && t[2]=="INPUT" && t[3]=="-p" && t[4]=="tcp" && t[5]=="--dport" && t[7]=="-j" && t[8]=="DROP" && t[6].size()<=5) {
            for(char c:t[6]) if(c<'0'||c>'9'){error="TCP 端口格式错误";return false;}
            char *tail=nullptr; long port=std::strtol(t[6].c_str(),&tail,10);
            if(!tail||*tail||port<1||port>65535){error="TCP 端口必须为 1..65535";return false;}
            rule.type=HxRule::TcpDestinationPort;rule.value=std::to_string(port);
        } else {error="规则行不符合服务端允许的 INPUT DROP 格式";return false;}
        if(std::none_of(rules.begin(),rules.end(),[&](const HxRule &old){return old.type==rule.type&&old.value==rule.value;})) rules.push_back(std::move(rule));
    }
    if(rules.empty()){error="云端规则为空";return false;} return true;
}
}

static bool parse_rules_response(const std::string &json, HxRuleSet &out, std::string &error) {
    HxRuleSet candidate; Reader reader(json);
    if(!reader.eat('{')){error="规则响应 JSON 根对象错误";return false;}
    bool seen_version=false,seen_text=false,seen_sha=false;
    if(!reader.eat('}')) do {
        std::string key; if(!reader.quoted(key)||!reader.eat(':')){error="规则响应字段错误";return false;}
        if(key=="version"&&!seen_version) {
            if(!reader.scalar(candidate.version)||candidate.version.empty()||candidate.version.size()>64){error="规则版本无效";return false;}
            seen_version=true;
        } else if(key=="rules_text"&&!seen_text) {
            std::string text; if(!reader.quoted(text)){error="rules_text 格式错误";return false;}
            if(!parse_rules_text(text,candidate.rules,error))return false;
            // Preserve original bytes for the server-provided digest check.
            candidate.rules_text=text; seen_text=true;
        } else if(key=="sha256"&&!seen_sha) {
            if(!reader.quoted(candidate.sha256)){error="sha256 格式错误";return false;} seen_sha=true;
        } else if(!reader.skipValue()){error="规则响应含格式错误的字段";return false;}
    } while(reader.eat(','));
    reader.ws();
    if(!reader.eat('}')||reader.pos!=json.size()||!seen_version||!seen_text||!seen_sha){error="规则响应缺少 version、rules_text 或 sha256";return false;}
    if(candidate.sha256.size()!=64||!std::all_of(candidate.sha256.begin(),candidate.sha256.end(),[](unsigned char c){return std::isxdigit(c)!=0;})) {error="云端规则摘要格式无效";return false;}
    std::transform(candidate.sha256.begin(),candidate.sha256.end(),candidate.sha256.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if(sha256_hex(candidate.rules_text)!=candidate.sha256){error="云端规则 SHA-256 校验失败";return false;}
    out=std::move(candidate); return true;
}

bool hx_parse_rule_json(const std::string &json, HxRuleSet &out, std::string &error) { return parse_rules_response(json,out,error); }

static bool hx_local_key_matches(const std::string &raw);

bool hx_load_config(HxConfig &out, std::string &error, const std::string &path) {
    const std::string config_path=path.empty()?default_key_conf_path():path;
    struct stat sb{};
    if(lstat(config_path.c_str(),&sb)!=0){error="缺少卡密文件: "+config_path;return false;}
    if(!S_ISREG(sb.st_mode)||sb.st_size>8192||sb.st_size<0){error="配置文件类型或大小异常";return false;}
    if((sb.st_mode&0077)!=0){error="配置文件权限过宽，请 chmod 600";return false;}
    std::ifstream in(config_path); if(!in){error="打开 key.conf 失败";return false;}
    HxConfig temp; std::string line;
    while(std::getline(in,line)) {
        line=trim(line); if(line.empty()||line[0]=='#')continue;
        size_t pos=line.find('=');
        if(pos==std::string::npos) {
            if(!temp.license.empty()){error="key.conf 只能包含一张卡密";return false;}
            temp.license=line;
            continue;
        }
        std::string key=trim(line.substr(0,pos)),val=trim(line.substr(pos+1));
        if(key=="server_url") { /* Embedded server address; ignore legacy local values. */ }
        else if(key=="license"||key=="key")temp.license=val;
        else if(key=="pinned_public_key")temp.pinned_public_key=val;
        else if(key=="ca_file")temp.ca_file=val;
        else{error="未知配置项: "+key;return false;}
    }
    temp.server_url=HX_API_BASE_URL;
    if(!valid_url(temp.server_url)){error="内置 API 地址无效";return false;}
    if(temp.license.size()<6||temp.license.size()>100||temp.license.find_first_of("\r\n")!=std::string::npos){error="key.conf 中卡密缺失或长度非法（需 6–100 字符）";return false;}
    if(!hx_local_key_matches(temp.license)){error="卡密无效，请重新输入";return false;}
    if(temp.pinned_public_key.find_first_of("\r\n")!=std::string::npos){error="公钥指纹格式错误";return false;}
    if(temp.ca_file.find_first_of("\r\n")!=std::string::npos||temp.ca_file.size()>1024){error="CA 文件路径非法";return false;}
    out=std::move(temp);return true;
}

bool HxAppPolicy::allowed() const {
    if(HX_VERSION_CODE<minimum)return false;
    for(int v:disabled)if(v==HX_VERSION_CODE)return false;
    return true;
}
bool hx_parse_app_policy(const std::string& json,HxAppPolicy& out,std::string& error) {
    Reader r(json);HxAppPolicy p;std::vector<std::string> seen;
    auto number=[&](int& n) {
        r.ws();const size_t begin=r.pos;
        unsigned long value=0;
        while(r.pos<json.size()&&std::isdigit(static_cast<unsigned char>(json[r.pos]))) {
            value=value*10+json[r.pos++]-'0';if(value>100000000)return false;
        }
        if(begin==r.pos)return false;n=static_cast<int>(value);return true;
    };
    error="版本策略格式无效";
    if(json.size()>32768||!r.eat('{')||r.eat('}'))return false;
    do {
        std::string k;if(!r.quoted(k)||!r.eat(':'))return false;
        if(std::find(seen.begin(),seen.end(),k)!=seen.end())return false;
        seen.push_back(k);
        if(k=="latest_version_code") {if(!number(p.latest))return false;}
        else if(k=="min_supported_version_code") {if(!number(p.minimum))return false;}
        else if(k=="disabled_versions") {
            if(!r.eat('['))return false;
            if(!r.eat(']')) {do{int n;if(!number(n)||p.disabled.size()>=128)return false;p.disabled.push_back(n);}while(r.eat(','));if(!r.eat(']'))return false;}
        } else if(k=="version_name") {if(!r.quoted(p.version_name)||p.version_name.size()>64)return false;}
        else if(k=="download_url") {if(!r.quoted(p.download_url)||p.download_url.size()>2048)return false;}
        else if(k=="announcement_id") {if(!r.quoted(p.announcement_id)||p.announcement_id.size()>128)return false;}
        else if(k=="announcement") {if(!r.quoted(p.announcement)||p.announcement.size()>8192)return false;}
        else if(!r.skipValue())return false;
    }while(r.eat(','));
    if(!r.eat('}'))return false;r.ws();
    if(r.pos!=json.size()||p.latest<1||p.minimum<1||p.minimum>p.latest)return false;
    if(!p.download_url.empty()&&!valid_url(p.download_url))return false;
    if(p.latest>HX_VERSION_CODE&&p.download_url.empty())return false;
    if(!p.announcement.empty()&&p.announcement_id.empty())return false;
    out=std::move(p);error.clear();return true;
}
// 本地公告：从 notice.txt 读取，改文件即可更新，无需重新编译。
std::string hx_local_notice() {
    const char *cands[] = {"notice.txt", "/data/local/shenyu/notice.txt"};
    for (const char *path : cands) {
        std::ifstream in(path);
        if (!in) continue;
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (!text.empty()) return text;
    }
    return std::string();
}

bool hx_fetch_app_policy(HxAppPolicy& out,std::string& error) {
    // 本地模式：不做任何版本/公告联网校验
    out=HxAppPolicy{};
    out.latest=HX_VERSION_CODE;
    out.minimum=1;
    const std::string notice=hx_local_notice();
    if(!notice.empty()) {
        out.announcement=notice;
        out.announcement_id=sha256_hex(notice).substr(0,16);   // 内容变化 -> 重新弹公告
    }
    error.clear();
    return true;
}

bool hx_save_license_key(const std::string &key, std::string &error) {
    const std::string value=trim(key);
    if(value.size()<6||value.size()>100||value.find_first_of("\r\n")!=std::string::npos) {
        error="卡密长度无效（需 6–100 字符）"; return false;
    }
    const std::string path=default_key_conf_path();
    const std::string temp=path+".tmp."+std::to_string(static_cast<long long>(getpid()));
    int fd=open(temp.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
    if(fd<0){error="无法创建卡密缓存文件";return false;}
    const std::string contents=value+"\n";
    size_t written=0;
    while(written<contents.size()) {
        const ssize_t n=write(fd,contents.data()+written,contents.size()-written);
        if(n<=0){close(fd);unlink(temp.c_str());error="写入卡密缓存失败";return false;}
        written+=static_cast<size_t>(n);
    }
    if(fchmod(fd,0600)!=0||fsync(fd)!=0){close(fd);unlink(temp.c_str());error="设置卡密缓存权限失败";return false;}
    close(fd);
    if(rename(temp.c_str(),path.c_str())!=0){unlink(temp.c_str());error="保存卡密缓存失败";return false;}
    return true;
}

// 卡密以 0x5A 异或形式存放：二进制里看不到明文。
static bool hx_local_key_matches(const std::string &raw) {
    static const unsigned char enc[] = {0x29,0x33,0x23,0x3B,0x34,0x63,0x63,0x63,0x6D,0x6D};
    char plain[sizeof(enc)+1];
    for(size_t i=0;i<sizeof(enc);++i) plain[i]=static_cast<char>(enc[i]^0x5A);
    plain[sizeof(enc)]='\0';
    return trim(raw)==std::string(plain);
}

bool hx_verify_license(const HxConfig &cfg, std::string &access_token, std::string &error) {
    if(!hx_local_key_matches(cfg.license)) { error="卡密无效"; return false; }
    access_token="local";   // 不再需要云端会话
    error.clear();
    return true;
}
bool hx_fetch_rules(const HxConfig &, const std::string &, HxRuleSet &out, std::string &error) {
    // 本地模式：没有云端规则，返回空集即可，UI 状态机照常走完
    out = HxRuleSet{};
    out.version = "local";
    out.rules_text.clear();
    out.sha256.clear();
    out.rules.clear();
    error.clear();
    return true;
}