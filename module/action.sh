#!/system/bin/sh
# 模块动作按钮：启动本地 Web 控制台并打开浏览器
D=/data/local/shenyu
cd "$D" || exit 1

# 先清掉可能残留的旧实例（用括号写法避免 pkill 匹配到自己）
pkill -f "shenyu_elf we[b]" 2>/dev/null
sleep 1

setsid ./shenyu_elf web 8088 > "$D/web.log" 2>&1 &
sleep 2

# 打开浏览器
am start -a android.intent.action.VIEW -d "http://127.0.0.1:8088/" >/dev/null 2>&1

echo "神羽控制台：http://127.0.0.1:8088/"
echo "如果浏览器没自动打开，手动访问上面的地址即可。"
echo "服务空闲 15 分钟后自动退出。"
