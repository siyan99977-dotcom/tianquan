#include "hx_http.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "hx_settings.h"
#include "hx_remote.h"

namespace {

constexpr int kIdleTimeoutSec = 15 * 60;

std::string html_page() {
    std::string h;
    h.reserve(9000);
    h += R"HTML(<!DOCTYPE html><html lang="zh"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>神羽 · 控制台</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{background:#0b0d12;color:#e8ecf5;font:15px/1.6 -apple-system,"Noto Sans SC",sans-serif;padding:20px 16px 60px}
.wrap{max-width:620px;margin:0 auto}
.card{background:#141821;border:1px solid #232a37;border-radius:16px;padding:18px 18px;margin-bottom:14px}
h1{font-size:22px;font-weight:600;letter-spacing:.5px}
.sub{color:#7f8aa3;font-size:13px;margin-top:6px}
.ver{display:inline-block;background:#1b2433;color:#6fb0ff;border-radius:8px;padding:2px 10px;font-size:12px;margin-top:10px}
h2{font-size:14px;color:#8fa0bd;font-weight:600;letter-spacing:1px;margin:22px 0 10px}
.row{display:flex;align-items:center;justify-content:space-between;padding:12px 0;border-bottom:1px solid #1d2430}
.row:last-child{border-bottom:none}
.name{font-size:15px}
.desc{font-size:12px;color:#6d7a92;margin-top:2px}
.sw{width:52px;height:30px;border-radius:15px;background:#2a3140;position:relative;cursor:pointer;transition:.18s;flex:0 0 auto}
.sw.on{background:#2f7bff}
.sw i{position:absolute;top:3px;left:3px;width:24px;height:24px;border-radius:50%;background:#fff;transition:.18s}
.sw.on i{left:25px}
ul{list-style:none}
li{padding:7px 0;color:#c3ccdd;font-size:14px;display:flex;gap:8px}
li b{color:#6fb0ff;font-weight:600;min-width:70px;display:inline-block}
.foot{color:#55617a;font-size:12px;text-align:center;margin-top:26px;line-height:1.9}
a{color:#6fb0ff;text-decoration:none}
</style></head><body><div class="wrap">

<div class="card">
  <h1>神羽</h1>
  <div class="sub">Android 轻量化灵动岛 by 肆厌</div>
  <div class="sub" style="margin-top:10px;color:#8b96ad">桂棹兮兰桨，击空明兮溯流光<br>渺渺兮予怀，望美人兮天一方</div>
  <div class="ver">)HTML";
    h += HX_VERSION_NAME;
    h += R"HTML(</div>
</div>

<h2>功能开关</h2>
<div class="card" id="switches">
  <div class="row"><div><div class="name">通知上岛</div><div class="desc">来消息时胶囊短暂展开显示发送者与内容</div></div>
    <div class="sw on" data-key="notify"><i></i></div></div>
  <div class="row"><div><div class="name">天气</div><div class="desc">展开面板显示气温与天气（Open-Meteo，免费）</div></div>
    <div class="sw on" data-key="weather"><i></i></div></div>
  <div class="row"><div><div class="name">隐私指示灯</div><div class="desc">摄像头占用亮红点，录音亮绿点</div></div>
    <div class="sw on" data-key="privacy"><i></i></div></div>
  <div class="row"><div><div class="name">解锁仪式</div><div class="desc">每次亮屏需长按灵动岛 3 秒解锁（流光全亮）</div></div>
    <div class="sw on" data-key="lock"><i></i></div></div>
  <div class="row"><div><div class="name">截图手势</div><div class="desc">音量下 + 电源，用本程序截图（包含灵动岛）</div></div>
    <div class="sw on" data-key="screenshot"><i></i></div></div>
  <div class="row"><div><div class="name">音乐模块</div><div class="desc">本地曲库、网易云在线、歌词、播放模式</div></div>
    <div class="sw on" data-key="music"><i></i></div></div>
</div>

<h2>功能一览</h2>
<div class="card"><ul>
  <li><b>胶囊</b>304×89 像素，苹果灵动岛 3.4:1 比例，可盖住状态栏</li>
  <li><b>手势</b>轻点展开 · 左右滑切歌 · 上滑播放暂停 · 下滑收起</li>
  <li><b>长按</b>锁定状态下长按 3 秒解锁 · 解锁后长按 5 秒退出菜单</li>
  <li><b>常驻</b>时间 · 网络延迟 · 网速 · 帧率</li>
  <li><b>音乐</b>本地 mp3/flac/m4a/wav/ogg · 网易云在线 · 剪贴板搜索</li>
  <li><b>歌词</b>本地同名 .lrc · 在线走网易云接口，面板显示三行</li>
  <li><b>天气</b>自动定位 · 30 分钟缓存 · 免费接口无需 Key</li>
  <li><b>快捷</b>手电筒 · 亮度± · 截屏 · 音量±</li>
  <li><b>截图</b>面板按钮或音量下+电源，图片含灵动岛</li>
  <li><b>卡密</b>本地校验，首次输入后自动缓存</li>
</ul></div>

<h2>配置文件</h2>
<div class="card"><ul>
  <li><b>音乐</b>/data/local/shenyu/music/</li>
  <li><b>歌单</b>/data/local/shenyu/playlist.txt</li>
  <li><b>公告</b>/data/local/shenyu/notice.txt</li>
  <li><b>开关</b>/data/local/shenyu/settings.conf</li>
  <li><b>日志</b>/data/local/shenyu/out.log</li>
</ul></div>

<div class="foot">
  本页面由模块自带的本地服务提供，仅在 127.0.0.1 监听<br>
  关闭浏览器后服务会在 15 分钟内自动退出
</div>

<script>
document.querySelectorAll('.sw').forEach(function(el){
  el.addEventListener('click',function(){
    var k=el.dataset.key;
    var v=el.classList.contains('on')?0:1;
    el.classList.toggle('on');
    fetch('/api/set?k='+k+'&v='+v).catch(function(){});
  });
});
fetch('/api/state').then(r=>r.json()).then(function(s){
  document.querySelectorAll('.sw').forEach(function(el){
    var k=el.dataset.key;
    if(k in s) el.classList.toggle('on', !!s[k]);
  });
}).catch(function(){});
</script>
</div></body></html>)HTML";
    return h;
}

void send_all(int fd, const std::string &data) {
    size_t off = 0;
    while (off < data.size()) {
        const ssize_t n = send(fd, data.data() + off, data.size() - off, MSG_NOSIGNAL);
        if (n <= 0) return;
        off += (size_t)n;
    }
}

void respond(int fd, int code, const char *type, const std::string &body) {
    char head[256];
    snprintf(head, sizeof(head),
             "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
             "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
             code, code == 200 ? "OK" : "Not Found", type, body.size());
    send_all(fd, std::string(head) + body);
}

std::string url_decode(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            char hex[3] = {s[i + 1], s[i + 2], 0};
            out.push_back((char)strtol(hex, nullptr, 16));
            i += 2;
        } else if (s[i] == '+') {
            out.push_back(' ');
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::string query_param(const std::string &path, const char *name) {
    const size_t q = path.find('?');
    if (q == std::string::npos) return std::string();
    std::string qs = path.substr(q + 1);
    const std::string key = std::string(name) + "=";
    size_t pos = 0;
    while (pos < qs.size()) {
        size_t end = qs.find('&', pos);
        if (end == std::string::npos) end = qs.size();
        const std::string kv = qs.substr(pos, end - pos);
        if (kv.compare(0, key.size(), key) == 0) return url_decode(kv.substr(key.size()));
        pos = end + 1;
    }
    return std::string();
}

} // namespace

int hx_http_run(int port) {
    int srv = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (srv < 0) return -1;

    const int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   // 只监听本机

    int used = -1;
    for (int p = port; p < port + 6; ++p) {
        addr.sin_port = htons((uint16_t)p);
        if (bind(srv, (sockaddr *)&addr, sizeof(addr)) == 0) { used = p; break; }
    }
    if (used < 0 || listen(srv, 8) != 0) {
        close(srv);
        return -1;
    }
    printf("[web] listening on http://127.0.0.1:%d/\n", used);
    fflush(stdout);

    int idle = 0;
    while (idle < kIdleTimeoutSec) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(srv, &rfds);
        timeval tv{};
        tv.tv_sec = 1;
        const int sel = select(srv + 1, &rfds, nullptr, nullptr, &tv);
        if (sel <= 0) { ++idle; continue; }

        const int cli = accept4(srv, nullptr, nullptr, SOCK_CLOEXEC);
        if (cli < 0) { ++idle; continue; }
        idle = 0;

        char buf[2048] = {};
        const ssize_t n = recv(cli, buf, sizeof(buf) - 1, 0);
        if (n <= 0) { close(cli); continue; }

        std::string req(buf);
        const size_t eol = req.find("\r\n");
        std::string line = (eol == std::string::npos) ? req : req.substr(0, eol);
        const size_t sp1 = line.find(' ');
        const size_t sp2 = (sp1 == std::string::npos) ? std::string::npos : line.find(' ', sp1 + 1);
        std::string path = (sp1 != std::string::npos && sp2 != std::string::npos)
                         ? line.substr(sp1 + 1, sp2 - sp1 - 1) : "/";

        if (path == "/" || path == "/index.html") {
            respond(cli, 200, "text/html; charset=utf-8", html_page());
        } else if (path.rfind("/api/state", 0) == 0) {
            std::string json = "{";
            const char *keys[] = {"notify", "weather", "privacy", "lock", "screenshot", "music"};
            for (int i = 0; i < 6; ++i) {
                if (i) json += ",";
                json += "\"" + std::string(keys[i]) + "\":" +
                        std::to_string(hx_settings_get(keys[i], 1));
            }
            json += ",\"version\":\"";
            json += HX_VERSION_NAME;
            json += "\"}";
            respond(cli, 200, "application/json; charset=utf-8", json);
        } else if (path.rfind("/api/set", 0) == 0) {
            const std::string k = query_param(path, "k");
            const std::string v = query_param(path, "v");
            int code = 400;
            if (!k.empty() && !v.empty()) {
                hx_settings_set(k.c_str(), atoi(v.c_str()));
                code = 200;
            }
            respond(cli, code, "application/json; charset=utf-8", "{\"ok\":1}");
        } else {
            respond(cli, 404, "text/plain; charset=utf-8", "not found");
        }
        close(cli);
    }

    close(srv);
    printf("[web] exited after idle\n");
    fflush(stdout);
    return 0;
}
