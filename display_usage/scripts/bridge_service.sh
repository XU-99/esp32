#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
state_dir="$project_root/bridge/state"
env_file="$state_dir/bridge.env"
pid_file="$state_dir/bridge.pid"
log_file="$state_dir/bridge.log"
config_file="$project_root/bridge/config.toml"
python_bin="$project_root/.venv/bin/python"
bridge_program="$project_root/bridge/usage_bridge.py"
codex_bin="$(command -v codex || true)"
codex_bin_dir="${codex_bin%/*}"
command_path="${codex_bin_dir:-$HOME/.local/bin}:/usr/local/bin:/usr/bin:/bin"
autostart_file="${XDG_CONFIG_HOME:-$HOME/.config}/autostart/display-usage-bridge.desktop"
systemd_dir="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
service_name="display-usage-bridge.service"
service_file="$systemd_dir/$service_name"

initialize() {
  mkdir -p "$state_dir"
  chmod 700 "$state_dir"
  if [[ ! -f "$config_file" ]]; then
    cp "$project_root/bridge/config.example.toml" "$config_file"
  fi
  if [[ ! -x "$python_bin" ]]; then
    "$project_root/scripts/install_bridge.sh"
  fi
  if [[ ! -f "$env_file" ]]; then
    umask 077
    printf 'DISPLAY_USAGE_TOKEN=%s\n' "$(openssl rand -hex 32)" >"$env_file"
  fi
  chmod 600 "$env_file"
}

running_pid() {
  [[ -f "$pid_file" ]] || return 1
  local pid
  pid="$(<"$pid_file")"
  [[ "$pid" =~ ^[0-9]+$ ]] || return 1
  kill -0 "$pid" 2>/dev/null || return 1
  tr '\0' ' ' <"/proc/$pid/cmdline" | grep -Fq "$bridge_program" || return 1
  printf '%s\n' "$pid"
}

start_bridge() {
  initialize
  local pid
  if pid="$(running_pid)"; then
    echo "Bridge already running (PID $pid)"
    return
  fi
  rm -f "$pid_file"
  set -a
  source "$env_file"
  set +a
  nohup "$python_bin" "$bridge_program" --config "$config_file" \
    >>"$log_file" 2>&1 </dev/null &
  pid=$!
  printf '%s\n' "$pid" >"$pid_file"
  sleep 1
  if ! kill -0 "$pid" 2>/dev/null; then
    echo "Bridge failed to start. Recent log:" >&2
    tail -n 40 "$log_file" >&2 || true
    exit 1
  fi
  echo "Bridge started in background (PID $pid)"
}

stop_bridge() {
  local pid
  if ! pid="$(running_pid)"; then
    rm -f "$pid_file"
    echo "Bridge is not running"
    return
  fi
  kill "$pid"
  for _ in {1..50}; do
    kill -0 "$pid" 2>/dev/null || break
    sleep 0.1
  done
  rm -f "$pid_file"
  echo "Bridge stopped"
}

install_service() {
  initialize
  if pid="$(running_pid 2>/dev/null)"; then
    kill "$pid" || true
    rm -f "$pid_file"
  fi
  mkdir -p "$systemd_dir"
  sed \
    -e "s|@PROJECT_ROOT@|$project_root|g" \
    -e "s|@ENV_FILE@|$env_file|g" \
    -e "s|@PYTHON_BIN@|$python_bin|g" \
    -e "s|@BRIDGE_PROGRAM@|$bridge_program|g" \
    -e "s|@CONFIG_FILE@|$config_file|g" \
    -e "s|@COMMAND_PATH@|$command_path|g" \
    "$project_root/scripts/display-usage-bridge.service.in" >"$service_file"
  chmod 644 "$service_file"
  systemctl --user daemon-reload
  systemctl --user enable "$service_name"
  systemctl --user restart "$service_name"
  echo "User service installed: $service_file"
  echo "Run '$0 show-token' when entering the token in ESP32 menuconfig."
}

has_systemd_service() {
  [[ -f "$service_file" ]] && systemctl --user show-environment >/dev/null 2>&1
}

case "${1:-}" in
  install)
    install_service
    ;;
  start)
    if has_systemd_service; then
      systemctl --user start "$service_name"
    else
      start_bridge
    fi
    ;;
  stop)
    if has_systemd_service; then
      systemctl --user stop "$service_name"
    else
      stop_bridge
    fi
    ;;
  restart)
    if has_systemd_service; then
      systemctl --user restart "$service_name"
    else
      stop_bridge
      start_bridge
    fi
    ;;
  status)
    if has_systemd_service; then
      systemctl --user status --no-pager "$service_name"
    elif pid="$(running_pid)"; then
      echo "Bridge is running (PID $pid)"
    else
      echo "Bridge is not running"
      exit 1
    fi
    ;;
  logs)
    initialize
    if has_systemd_service; then
      journalctl --user -u "$service_name" -n 100 -f
    else
      tail -n 100 -f "$log_file"
    fi
    ;;
  show-token)
    initialize
    sed -n 's/^DISPLAY_USAGE_TOKEN=//p' "$env_file"
    ;;
  *)
    echo "Usage: $0 {install|start|stop|restart|status|logs|show-token}" >&2
    exit 2
    ;;
esac
