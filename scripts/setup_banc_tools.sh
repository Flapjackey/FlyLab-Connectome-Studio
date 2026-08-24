#!/usr/bin/env bash
set -euo pipefail

project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
venv_root=${FLYLAB_BANC_VENV:-"$project_root/out/tools/banc-venv"}

python3 -m venv "$venv_root"
"$venv_root/bin/python" -m pip install --disable-pip-version-check \
  --requirement "$project_root/banc_tools/requirements.txt"

echo "BANC adapter environment: $venv_root/bin/python"
