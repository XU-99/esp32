#!/usr/bin/env python3
"""LAN bridge for Codex and Cursor plan usage."""

from __future__ import annotations

import argparse
import json
import os
import re
import select
import shutil
import socket
import subprocess
import threading
import time
import tomllib
import urllib.parse
import urllib.request
from dataclasses import asdict, dataclass, field
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any


SCHEMA_VERSION = 1


@dataclass
class UsageWindow:
    id: str
    label: str
    used_percent: float
    remaining_percent: float
    resets_at: int | None = None
    window_minutes: int | None = None


@dataclass
class ProviderUsage:
    name: str
    status: str
    plan: str | None = None
    windows: list[UsageWindow] = field(default_factory=list)
    message: str | None = None


@dataclass
class WeatherUsage:
    status: str
    location: str
    temperature_c: float | None = None
    apparent_temperature_c: float | None = None
    humidity_percent: int | None = None
    weather_code: int | None = None
    wind_speed_kmh: float | None = None
    observed_at: str | None = None
    message: str | None = None


def clamp_percent(value: Any) -> float:
    number = float(value)
    return round(max(0.0, min(100.0, number)), 1)


def make_window(window_id: str, label: str, raw: dict[str, Any]) -> UsageWindow:
    used = clamp_percent(raw.get("usedPercent", 0))
    return UsageWindow(
        id=window_id,
        label=label,
        used_percent=used,
        remaining_percent=round(100.0 - used, 1),
        resets_at=_optional_int(raw.get("resetsAt")),
        window_minutes=_optional_int(raw.get("windowDurationMins")),
    )


def _optional_int(value: Any) -> int | None:
    return int(value) if value is not None else None


def _codex_windows(buckets: dict[str, Any], primary_limit_id: str = "",
                   display_labels: dict[str, Any] | None = None) -> tuple[list[UsageWindow], str | None]:
    windows: list[UsageWindow] = []
    plan: str | None = None
    multiple_buckets = len(buckets) > 1
    items = list(buckets.items())
    if primary_limit_id:
        items.sort(key=lambda item: item[0] != primary_limit_id)
    labels = display_labels or {}
    for bucket_id, bucket in items:
        if not isinstance(bucket, dict):
            continue
        label = str(labels.get(bucket_id) or bucket.get("limitName") or bucket_id).upper()
        plan = plan or bucket.get("planType")
        for kind in ("primary", "secondary"):
            raw_window = bucket.get(kind)
            if isinstance(raw_window, dict):
                minutes = raw_window.get("windowDurationMins")
                if minutes == 300:
                    window_label = f"{label} 5H" if multiple_buckets else "5H WINDOW"
                elif minutes == 10080:
                    window_label = label if multiple_buckets else "WEEKLY"
                else:
                    window_label = f"{label} {kind.upper()}"
                windows.append(make_window(f"{bucket_id}:{kind}", window_label, raw_window))
    return windows, plan


def read_json_rpc_line(proc: subprocess.Popen[str], wanted_id: int, deadline: float) -> dict[str, Any]:
    assert proc.stdout is not None
    while time.monotonic() < deadline:
        remaining = max(0.0, deadline - time.monotonic())
        ready, _, _ = select.select([proc.stdout], [], [], remaining)
        if not ready:
            break
        line = proc.stdout.readline()
        if not line:
            break
        message = json.loads(line)
        if message.get("id") == wanted_id:
            if "error" in message:
                raise RuntimeError(message["error"].get("message", "Codex app-server error"))
            return message.get("result", {})
    raise TimeoutError(f"Codex app-server did not answer request {wanted_id}")


def codex_usage(config: dict[str, Any]) -> ProviderUsage:
    command = str(config.get("command", "codex"))
    timeout = float(config.get("timeout_seconds", 15))
    proc = subprocess.Popen(
        [command, "app-server"],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
        bufsize=1,
    )
    try:
        assert proc.stdin is not None
        deadline = time.monotonic() + timeout

        def send(message: dict[str, Any]) -> None:
            proc.stdin.write(json.dumps(message, separators=(",", ":")) + "\n")
            proc.stdin.flush()

        send({
            "method": "initialize",
            "id": 1,
            "params": {
                "clientInfo": {
                    "name": "display_usage",
                    "title": "Coding Balance Display",
                    "version": "0.1.0",
                }
            },
        })
        read_json_rpc_line(proc, 1, deadline)
        send({"method": "initialized", "params": {}})
        send({"method": "account/rateLimits/read", "id": 2})
        result = read_json_rpc_line(proc, 2, deadline)
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=2)
        except subprocess.TimeoutExpired:
            proc.kill()

    buckets = result.get("rateLimitsByLimitId") or {}
    if not buckets and result.get("rateLimits"):
        bucket = result["rateLimits"]
        buckets = {str(bucket.get("limitId", "codex")): bucket}

    windows, plan = _codex_windows(
        buckets,
        str(config.get("primary_limit_id", "codex")).strip(),
        config.get("labels", {}),
    )

    if not windows:
        raise RuntimeError("Codex returned no rate-limit windows; sign in with ChatGPT in Codex first")
    return ProviderUsage(name="codex", status="ok", plan=plan, windows=windows)


def weather_usage(config: dict[str, Any]) -> WeatherUsage:
    location = str(config.get("location", "SHANGHAI")).strip().upper() or "WEATHER"
    endpoint = str(config.get("endpoint", "https://api.open-meteo.com/v1/forecast"))
    params = urllib.parse.urlencode({
        "latitude": float(config.get("latitude", 31.2304)),
        "longitude": float(config.get("longitude", 121.4737)),
        "current": "temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,wind_speed_10m",
        "timezone": str(config.get("timezone", "Asia/Shanghai")),
    })
    request = urllib.request.Request(
        f"{endpoint}?{params}",
        headers={"User-Agent": "coding-balance-display/1.0"},
    )
    with urllib.request.urlopen(request, timeout=float(config.get("timeout_seconds", 10))) as response:
        payload = json.load(response)
    current = payload.get("current") or {}
    required = ("temperature_2m", "relative_humidity_2m", "weather_code")
    if not all(current.get(key) is not None for key in required):
        raise RuntimeError("weather response did not contain current conditions")
    return WeatherUsage(
        status="ok",
        location=location,
        temperature_c=round(float(current["temperature_2m"]), 1),
        apparent_temperature_c=round(float(current.get("apparent_temperature", current["temperature_2m"])), 1),
        humidity_percent=int(round(float(current["relative_humidity_2m"]))),
        weather_code=int(current["weather_code"]),
        wind_speed_kmh=round(float(current.get("wind_speed_10m", 0)), 1),
        observed_at=str(current.get("time") or "") or None,
    )


def _cursor_path(config_dir: Path, value: Any, default: str) -> Path:
    path = Path(str(value or default)).expanduser()
    return path if path.is_absolute() else config_dir / path


def _extract_cursor_web_pools(text: str, config: dict[str, Any]) -> list[tuple[float, str]]:
    normalized = text.replace("\u00a0", " ")
    custom = str(config.get("usage_regex", "")).strip()
    patterns = [custom] if custom else [
        r"Included\s+Usage[\s\S]{0,600}?Total\s+(\d+(?:\.\d+)?)\s*%\s*(?:used)?",
        r"Total\s+(\d+(?:\.\d+)?)\s*%\s*(?:used)?",
    ]
    for pattern in patterns:
        match = re.search(pattern, normalized, re.IGNORECASE)
        if match:
            value = match.groupdict().get("used") or match.group(1)
            return [(clamp_percent(value), "TEAM WEB")]

    pools: list[tuple[float, str]] = []
    for label, name in (
        (r"Cursor\s+Models?", "CURSOR MODELS"),
        (r"Other\s+Models?", "OTHER MODELS"),
        (r"First[- ]party\s+models?", "FIRST PARTY"),
        (r"Third[- ]party\s+(?:API\s+)?models?", "THIRD PARTY"),
        (r"Auto\s*(?:and|\+)\s*Composer", "FIRST PARTY"),
    ):
        match = re.search(
            rf"{label}[\s\S]{{0,180}}?(\d+(?:\.\d+)?)\s*%\s*(?:used)?",
            normalized,
            re.IGNORECASE,
        )
        if match:
            pools.append((clamp_percent(match.group(1)), name))
    if pools:
        return pools
    raise RuntimeError("Cursor usage percentage was not found; rerun --cursor-login or set cursor.usage_regex")


def _extract_cursor_web_percent(text: str, config: dict[str, Any]) -> tuple[float, str]:
    return max(_extract_cursor_web_pools(text, config), key=lambda item: item[0])


def _extract_cursor_reset(text: str) -> int | None:
    match = re.search(r"Resets?\s+in\s+(\d+)\s+days?", text, re.IGNORECASE)
    if not match:
        return None
    return int(time.time()) + int(match.group(1)) * 86400


def _cursor_profile(config: dict[str, Any], config_dir: Path) -> Path:
    profile = _cursor_path(config_dir, config.get("profile_dir"), "state/cursor-profile")
    profile.mkdir(parents=True, exist_ok=True)
    profile.chmod(0o700)
    return profile


def _chrome_executable(config: dict[str, Any]) -> str:
    configured = str(config.get("browser_executable", "")).strip()
    executable = configured or shutil.which("google-chrome") or shutil.which("google-chrome-stable")
    if not executable:
        raise RuntimeError("Google Chrome was not found; set cursor.browser_executable")
    return executable


def _free_local_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as listener:
        listener.bind(("127.0.0.1", 0))
        return int(listener.getsockname()[1])


def _stop_chrome(process: subprocess.Popen[Any]) -> None:
    if process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=2)


def _start_chrome(
    config: dict[str, Any], config_dir: Path, url: str, *, remote_debug: bool, headless: bool = False
) -> tuple[subprocess.Popen[Any], str | None]:
    command = [
        _chrome_executable(config),
        f"--user-data-dir={_cursor_profile(config, config_dir)}",
        "--no-first-run",
        "--no-default-browser-check",
    ]
    endpoint = None
    if remote_debug:
        port = _free_local_port()
        endpoint = f"http://127.0.0.1:{port}"
        command.extend([
            f"--remote-debugging-port={port}",
            "--remote-debugging-address=127.0.0.1",
            "--headless=new" if headless else "--start-minimized",
        ])
    command.extend(["--new-window", url])
    process = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if endpoint:
        deadline = time.monotonic() + float(config.get("timeout_seconds", 30))
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
        while time.monotonic() < deadline:
            if process.poll() is not None:
                raise RuntimeError("Chrome exited before its local debugging endpoint was ready")
            try:
                with opener.open(f"{endpoint}/json/version", timeout=1):
                    break
            except OSError:
                time.sleep(0.1)
        else:
            _stop_chrome(process)
            raise TimeoutError("Chrome local debugging endpoint did not become ready")
    return process, endpoint


def _load_playwright() -> Any:
    try:
        from playwright.sync_api import sync_playwright
    except ImportError as exc:
        raise RuntimeError("Playwright is missing; run ./scripts/install_bridge.sh") from exc
    return sync_playwright


def cursor_web_usage(config: dict[str, Any], config_dir: Path) -> ProviderUsage:
    sync_playwright = _load_playwright()
    timeout_ms = int(float(config.get("timeout_seconds", 30)) * 1000)
    url = str(config.get("dashboard_url", "https://cursor.com/dashboard/spending"))
    process, endpoint = _start_chrome(
        config, config_dir, url, remote_debug=True, headless=bool(config.get("headless", False))
    )
    try:
        with sync_playwright() as playwright:
            browser = playwright.chromium.connect_over_cdp(
                endpoint, timeout=timeout_ms, is_local=True, no_defaults=True
            )
            try:
                if not browser.contexts:
                    raise RuntimeError("Chrome did not expose its default browser context")
                context = browser.contexts[0]
                pages = context.pages
                page = next((item for item in pages if "/dashboard" in item.url), None)
                if page is None:
                    page = next((item for item in pages if item.url.startswith("https://cursor.com")), None)
                if page is None:
                    page = pages[0] if pages else context.new_page()
                    page.goto(url, wait_until="domcontentloaded", timeout=timeout_ms)
                else:
                    page.wait_for_load_state("domcontentloaded", timeout=timeout_ms)
                page.wait_for_timeout(int(float(config.get("settle_seconds", 15)) * 1000))
                deadline = time.monotonic() + float(config.get("timeout_seconds", 30))
                stable_seconds = float(config.get("stable_seconds", 3))
                text = ""
                pools = None
                candidate = None
                stable_since = 0.0
                while time.monotonic() < deadline:
                    text = page.locator("body").inner_text(timeout=timeout_ms)
                    login_page = re.search(r"\b(?:sign|log)\s*in\b", text[:3000], re.IGNORECASE)
                    if "/login" in page.url or "/signin" in page.url or login_page:
                        raise RuntimeError("Cursor browser session expired; run with --cursor-login")
                    try:
                        current = _extract_cursor_web_pools(text, config)
                        loading = re.search(r"CURRENT\s+PLAN\s*[—–-](?:\s|$)", text, re.IGNORECASE)
                        if loading:
                            candidate = None
                            stable_since = 0.0
                        elif current != candidate:
                            candidate = current
                            stable_since = time.monotonic()
                        elif time.monotonic() - stable_since >= stable_seconds:
                            pools = current
                            break
                    except RuntimeError:
                        candidate = None
                        stable_since = 0.0
                    page.wait_for_timeout(1000)
                debug_file = str(config.get("debug_text_file", "")).strip()
                if debug_file:
                    debug_path = _cursor_path(config_dir, debug_file, "state/cursor-debug.txt")
                    debug_path.parent.mkdir(parents=True, exist_ok=True)
                    debug_path.write_text(f"URL: {page.url}\nTITLE: {page.title()}\n\n{text}", encoding="utf-8")
                    debug_path.chmod(0o600)
                if pools is None:
                    raise RuntimeError("Cursor usage percentage was not found after waiting for the dashboard")
                resets_at = _extract_cursor_reset(text)
            finally:
                browser.close()
    finally:
        _stop_chrome(process)
    windows = [
        UsageWindow(
            id=f"cursor:web:{index}",
            label=label,
            used_percent=used,
            remaining_percent=round(100 - used, 1),
            resets_at=resets_at,
        )
        for index, (used, label) in enumerate(pools)
    ]
    return ProviderUsage(name="cursor", status="ok", plan="team-web", windows=windows)


def cursor_web_login(config: dict[str, Any], config_dir: Path) -> None:
    url = str(config.get("dashboard_url", "https://cursor.com/dashboard/spending"))
    process, _ = _start_chrome(config, config_dir, url, remote_debug=False)
    print("Complete Cursor login in this normal Chrome window and open the Usage/Spending page.")
    input("When usage is visible, close this Chrome window, then press Enter here: ")
    _stop_chrome(process)
    print("Cursor browser session saved. Run with --once to verify usage extraction.")


class UsageCollector:
    def __init__(self, config: dict[str, Any], config_path: Path):
        self.config = config
        self.config_dir = config_path.parent
        self.cache_seconds = int(config.get("server", {}).get("cache_seconds", 60))
        self.cache_path = self.config_dir / str(config.get("server", {}).get("cache_file", "state/cache.json"))
        self._cached: dict[str, Any] | None = None
        self._cached_at = 0.0
        self._lock = threading.Lock()

    def collect(self) -> dict[str, Any]:
        with self._lock:
            if self._cached and time.monotonic() - self._cached_at < self.cache_seconds:
                return self._cached
            providers = [self._safe("codex", lambda: codex_usage(self.config.get("codex", {})))]
            providers.append(self._safe("cursor", lambda: cursor_web_usage(self.config.get("cursor", {}), self.config_dir)))
            weather = self._safe_weather()
            payload = {
                "schema_version": SCHEMA_VERSION,
                "generated_at": int(time.time()),
                "stale": False,
                "providers": [self._serialize(provider) for provider in providers],
                "weather": asdict(weather),
            }
            self._cached = payload
            self._cached_at = time.monotonic()
            self._save(payload)
            return payload

    def _safe_weather(self) -> WeatherUsage:
        config = self.config.get("weather", {})
        location = str(config.get("location", "SHANGHAI")).strip().upper() or "WEATHER"
        try:
            return weather_usage(config)
        except Exception as exc:
            if self.cache_path.exists():
                try:
                    previous = json.loads(self.cache_path.read_text(encoding="utf-8")).get("weather")
                    if previous and previous.get("temperature_c") is not None:
                        previous["status"] = "stale"
                        previous["message"] = str(exc)
                        return WeatherUsage(**previous)
                except (OSError, TypeError, ValueError):
                    pass
            return WeatherUsage(status="error", location=location, message=str(exc))

    def _safe(self, name: str, fetch: Any) -> ProviderUsage:
        try:
            return fetch()
        except Exception as exc:  # Provider failures must not take down the LAN endpoint.
            previous = self._previous_provider(name)
            if previous:
                previous["status"] = "stale"
                previous["message"] = str(exc)
                return self._deserialize(previous)
            return ProviderUsage(name=name, status="error", message=str(exc))

    def _previous_provider(self, name: str) -> dict[str, Any] | None:
        if not self.cache_path.exists():
            return None
        try:
            payload = json.loads(self.cache_path.read_text(encoding="utf-8"))
            return next((item for item in payload.get("providers", []) if item.get("name") == name and item.get("windows")), None)
        except (OSError, ValueError):
            return None

    def _save(self, payload: dict[str, Any]) -> None:
        self.cache_path.parent.mkdir(parents=True, exist_ok=True)
        temporary = self.cache_path.with_suffix(".tmp")
        temporary.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        temporary.replace(self.cache_path)

    @staticmethod
    def _serialize(provider: ProviderUsage) -> dict[str, Any]:
        return asdict(provider)

    @staticmethod
    def _deserialize(payload: dict[str, Any]) -> ProviderUsage:
        return ProviderUsage(
            name=payload["name"],
            status=payload["status"],
            plan=payload.get("plan"),
            windows=[UsageWindow(**window) for window in payload.get("windows", [])],
            message=payload.get("message"),
        )


def build_handler(collector: UsageCollector, token: str) -> type[BaseHTTPRequestHandler]:
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            if self.path == "/healthz":
                self._reply(HTTPStatus.OK, {"status": "ok"})
                return
            if self.path != "/v1/usage":
                self._reply(HTTPStatus.NOT_FOUND, {"error": "not found"})
                return
            if token and self.headers.get("Authorization") != f"Bearer {token}":
                self._reply(HTTPStatus.UNAUTHORIZED, {"error": "unauthorized"})
                return
            self._reply(HTTPStatus.OK, collector.collect())

        def _reply(self, status: HTTPStatus, payload: dict[str, Any]) -> None:
            body = json.dumps(payload, ensure_ascii=False, separators=(",", ":")).encode()
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, fmt: str, *args: Any) -> None:
            print(f"{self.address_string()} - {fmt % args}")

    return Handler


def load_config(path: Path) -> dict[str, Any]:
    with path.open("rb") as stream:
        return tomllib.load(stream)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config", type=Path, default=Path(__file__).with_name("config.toml"))
    parser.add_argument("--once", action="store_true", help="print one snapshot and exit")
    parser.add_argument("--cursor-login", action="store_true", help="open Chrome and save a Cursor website session")
    args = parser.parse_args()

    config_path = args.config.resolve()
    config = load_config(config_path)
    if args.cursor_login:
        cursor_web_login(config.get("cursor", {}), config_path.parent)
        return
    collector = UsageCollector(config, config_path)
    if args.once:
        print(json.dumps(collector.collect(), ensure_ascii=False, indent=2))
        return

    server_config = config.get("server", {})
    token_env = str(server_config.get("token_env", "DISPLAY_USAGE_TOKEN"))
    token = os.environ.get(token_env, "")
    if not token:
        raise SystemExit(f"Set {token_env} before exposing the bridge on the LAN")
    address = (str(server_config.get("listen", "0.0.0.0")), int(server_config.get("port", 8765)))
    server = ThreadingHTTPServer(address, build_handler(collector, token))
    print(f"usage bridge listening on http://{address[0]}:{address[1]}/v1/usage")
    server.serve_forever()


if __name__ == "__main__":
    main()
