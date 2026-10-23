#!/usr/bin/env bash

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export PATH="$project_root/.tools/host/bin:$PATH"
export XDG_CACHE_HOME="$project_root/.tools/cache"

host_python_paths=("$project_root"/.tools/host/lib/python*/site-packages)
if [[ -d "${host_python_paths[0]}" ]]; then
  export PYTHONPATH="${host_python_paths[0]}${PYTHONPATH:+:$PYTHONPATH}"
fi

source "$project_root/.tools/esp-idf/export.sh"
