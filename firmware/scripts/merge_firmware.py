Import("env")
import os
import shutil
import subprocess

FW_PREFIX = "grow-panel-gemini"

def merge_bin(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    firmware_bin = str(target[0])
    factory_bin = os.path.join(build_dir, "factory.bin")
    named_fw_bin = os.path.join(build_dir, f"{FW_PREFIX}-firmware.bin")
    named_factory_bin = os.path.join(build_dir, f"{FW_PREFIX}-factory.bin")

    esptool_dir = env.PioPlatform().get_package_dir("tool-esptoolpy")
    esptool_py = os.path.join(esptool_dir, "esptool.py")
    python_exe = env.subst("$PYTHONEXE")

    board = env.BoardConfig()
    mcu = board.get("build.mcu", "esp32s3")
    flash_size = board.get("upload.flash_size", "16MB")

    cmd = [
        python_exe,
        esptool_py,
        "--chip", mcu,
        "merge_bin",
        "-o", factory_bin,
        "--flash_mode", "keep",
        "--flash_freq", "keep",
        "--flash_size", flash_size,
    ]

    for offset, img_path in env.get("FLASH_EXTRA_IMAGES", []):
        cmd.extend([str(offset), env.subst(str(img_path))])

    app_offset = env.get("ESP32_APP_OFFSET", "0x10000")
    cmd.extend([str(app_offset), firmware_bin])

    print(f"[{FW_PREFIX}] Merging factory image: {factory_bin}")
    print(" ".join(cmd))
    subprocess.check_call(cmd)

    shutil.copy2(firmware_bin, named_fw_bin)
    shutil.copy2(factory_bin, named_factory_bin)
    size_kb = os.path.getsize(named_factory_bin) / 1024.0
    print(f"[{FW_PREFIX}] Created {os.path.basename(named_factory_bin)} ({size_kb:.1f} KB)")

env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_bin)
