#!/usr/bin/env bash
set -euo pipefail

if ! grep -qi microsoft /proc/sys/kernel/osrelease; then
  echo "This installer is only for the FlyLab WSL development environment." >&2
  exit 2
fi

if [[ -x /usr/local/cuda-12.9/bin/nvcc ]]; then
  echo "CUDA Toolkit 12.9 is already installed."
  /usr/local/cuda-12.9/bin/nvcc --version
  exit 0
fi

temporary_directory=$(mktemp -d)
cleanup() {
  rm -rf -- "$temporary_directory"
}
trap cleanup EXIT

keyring_url="https://developer.download.nvidia.com/compute/cuda/repos/wsl-ubuntu/x86_64/cuda-keyring_1.1-1_all.deb"
keyring_package="$temporary_directory/cuda-keyring.deb"

echo "Downloading the official NVIDIA WSL repository keyring..."
wget --https-only --output-document="$keyring_package" "$keyring_url"

echo "Administrator access is required to install CUDA Toolkit 12.9."
sudo dpkg --install "$keyring_package"
sudo apt-get update

# Do not replace this with cuda, cuda-12-9 or cuda-drivers under WSL: those
# package families may attempt to install a Linux display driver. Windows owns
# the WSL GPU driver; FlyLab needs only the pinned development toolkit.
sudo apt-get install --yes cuda-toolkit-12-9

echo
echo "CUDA Toolkit installed. Verifying nvcc and the WSL GPU bridge..."
/usr/local/cuda-12.9/bin/nvcc --version
nvidia-smi --query-gpu=name,compute_cap,driver_version,memory.total --format=csv,noheader
echo
echo "Installation complete. Reopen the Ubuntu shell before configuring FlyLab CUDA."
