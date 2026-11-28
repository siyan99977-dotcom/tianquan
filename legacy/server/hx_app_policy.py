"""lh 现有 FastAPI 服务的版本与公告适配 不替代卡密验证"""
import re


def app_config(db, policy_reader):
    p = policy_reader(db)
    latest = int(p["latest_code"])
    minimum = int(p["min_code"])
    if not 1 <= minimum <= latest <= 100000000:
        raise ValueError("版本范围配置错误")
    if p.get("force_update"):
        minimum = latest
    notice = db.execute(
        "SELECT id,title,body FROM announcements WHERE active=1 ORDER BY id DESC LIMIT 1"
    ).fetchone()
    return {
        "latest_version_code": latest,
        "min_supported_version_code": minimum,
        "disabled_versions": [],
        "version_name": str(p.get("latest_version", "")),
        "download_url": str(p.get("download_url", "")),
        "announcement_id": str(notice["id"]) if notice else "",
        "announcement": "\n".join(filter(None, (notice["title"], notice["body"]))) if notice else "",
    }


def version_allowed(header, config):
    if not header or not re.fullmatch(r"[0-9]{1,9}", header):
        return False
    code = int(header)
    return (0 < code <= 100000000
            and code >= config["min_supported_version_code"]
            and code not in config["disabled_versions"])


def install(app, connect, policy_reader):
    from fastapi.responses import JSONResponse
    from starlette.concurrency import run_in_threadpool

    if getattr(app.state, "hx_policy_installed", False):
        return
    app.state.hx_policy_installed = True

    def read_config():
        with connect() as db:
            return app_config(db, policy_reader)

    def unavailable():
        return JSONResponse({"detail": "版本配置暂时不可用 请稍后重试"}, status_code=503,
                            headers={"Cache-Control": "no-store"})

    @app.get("/v1/client/app-config")
    def client_app_config():
        try:
            return JSONResponse(read_config(), headers={"Cache-Control": "no-store"})
        except Exception:
            return unavailable()

    @app.middleware("http")
    async def enforce_client_version(request, call_next):
        path = request.url.path.rstrip("/")
        if path in ("/v1/client/activate", "/v1/client/rules") and request.method != "OPTIONS":
            try:
                config = await run_in_threadpool(read_config)
            except Exception:
                return unavailable()
            if not version_allowed(request.headers.get("X-Client-Version-Code"), config):
                return JSONResponse({"detail": "当前版本已停用 请更新客户端",
                                     "code": "CLIENT_UPDATE_REQUIRED", **config},
                                    status_code=426, headers={"Cache-Control": "no-store"})
        return await call_next(request)
