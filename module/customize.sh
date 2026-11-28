#!/system/bin/sh
SKIPUNZIP=0
ui_print "- 神羽 v1.1.7"
ui_print "- 部署到 /data/local/shenyu"
mkdir -p /data/local/shenyu
cp -af "$MODPATH/files/." /data/local/shenyu/
rm -rf /data/local/shenyu/cache
chmod 755 "$MODPATH/action.sh"
chmod 755 /data/local/shenyu/shenyu_elf
chmod 644 /data/local/shenyu/torch.dex /data/local/shenyu/playlist.txt /data/local/shenyu/changelog.json
mkdir -p /data/local/shenyu/music /data/local/shenyu/cache
# 不预置卡密：首次启动会弹出卡密登录框，输入正确的卡密后自动缓存
chown root:root /data/local/shenyu/shenyu_elf /data/local/shenyu/torch.dex
ui_print "- 本地音乐：/data/local/shenyu/music"
ui_print "- 在线歌单：/data/local/shenyu/playlist.txt"
ui_print "- 更新日志：/data/local/shenyu/changelog.json"
ui_print "- 首次使用需输入卡密"
ui_print "- 完成，重启后自动启动"