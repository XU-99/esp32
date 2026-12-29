#!/usr/bin/env bash
# Shared board settings for both compile and upload.
matrix_project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
matrix_fqbn='esp32:esp32:esp32s3:FlashSize=4M,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc,PartitionScheme=huge_app'
